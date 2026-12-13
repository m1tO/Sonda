#include "sae.h"
#include "ggml-backend.h"
#include "ggml-alloc.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <omp.h>

// ------------------------------------------------------- cicli per processore
void  sae_axpy_avx512(float *, const float *, float, int);
void  sae_axpy_avx2(float *, const float *, float, int);
void  sae_axpy_base(float *, const float *, float, int);
float sae_dot_avx512(const float *, const float *, int);
float sae_dot_avx2(const float *, const float *, int);
float sae_dot_base(const float *, const float *, int);
static void  (*axpy)(float *, const float *, float, int);
static float (*dot)(const float *, const float *, int);
static void scegli_cicli(void) {
    if (axpy) return;
    __builtin_cpu_init();
    const char *forza = getenv("SONDA_CICLI");   // per le prove: "base" o "avx2"
    if (forza && !strcmp(forza, "base")) { axpy = sae_axpy_base; dot = sae_dot_base; return; }
    if (forza && !strcmp(forza, "avx2")) { axpy = sae_axpy_avx2; dot = sae_dot_avx2; return; }
    if (__builtin_cpu_supports("avx512f")) { axpy = sae_axpy_avx512; dot = sae_dot_avx512; }
    else if (__builtin_cpu_supports("avx2") && __builtin_cpu_supports("fma")) { axpy = sae_axpy_avx2; dot = sae_dot_avx2; }
    else { axpy = sae_axpy_base; dot = sae_dot_base; }
}
const char *sae_cicli(void) {
    scegli_cicli();
    return axpy == sae_axpy_avx512 ? "AVX-512" : axpy == sae_axpy_avx2 ? "AVX2" : "base";
}

// ------------------------------------------------------------------ zip
typedef struct { char nome[256]; uint64_t inizio, dim; } Voce;

static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint64_t u64(const uint8_t *p) { return (uint64_t)u32(p) | (uint64_t)u32(p + 4) << 32; }

// Legge l'indice dello zip (central directory, anche zip64). Restituisce il numero di voci.
static int zip_indice(const uint8_t *b, uint64_t n, Voce *v, int max) {
    if (n < 22) return -1;
    int64_t e = -1;
    for (int64_t i = (int64_t)n - 22; i >= 0 && i > (int64_t)n - 70000; i--)
        if (u32(b + i) == 0x06054b50) { e = i; break; }
    if (e < 0) return -1;
    uint64_t n_voci = u16(b + e + 10), cd = u32(b + e + 16);
    if (cd == 0xFFFFFFFFu || n_voci == 0xFFFF) {             // zip64
        int64_t loc = e - 20;
        if (loc < 0 || u32(b + loc) != 0x07064b50) return -1;
        uint64_t e64 = u64(b + loc + 8);
        n_voci = u64(b + e64 + 32); cd = u64(b + e64 + 48);
    }
    int k = 0;
    uint64_t p = cd;
    for (uint64_t i = 0; i < n_voci && k < max; i++) {
        if (p + 46 > n || u32(b + p) != 0x02014b50) return -1;
        uint64_t dim = u32(b + p + 24), off = u32(b + p + 42);
        uint16_t ln = u16(b + p + 28), lx = u16(b + p + 30), lc = u16(b + p + 32);
        const uint8_t *x = b + p + 46 + ln, *xf = x + lx;
        while (x + 4 <= xf) {                                 // campi extra zip64
            uint16_t id = u16(x), sz = u16(x + 2);
            if (id == 0x0001) {
                const uint8_t *q = x + 4;
                if (dim == 0xFFFFFFFFu) { dim = u64(q); q += 8; }
                if (u32(b + p + 20) == 0xFFFFFFFFu) q += 8;
                if (off == 0xFFFFFFFFu) { off = u64(q); }
            }
            x += 4 + sz;
        }
        int l = ln < 255 ? ln : 255;
        memcpy(v[k].nome, b + p + 46, l); v[k].nome[l] = 0;
        // inizio dei dati = dopo l'intestazione locale
        v[k].inizio = off + 30 + u16(b + off + 26) + u16(b + off + 28);
        v[k].dim = dim;
        k++;
        p += 46 + ln + lx + lc;
    }
    return k;
}

// --------------------------------------------------------------- pickle
// Non serve un interprete completo: il file e' un dizionario
// { nome: tensore(storage 'N', offset, forma, passi) }. Leggiamo gli opcode in ordine
// e annotiamo, per ogni nome, quale storage usa e che forma ha.
typedef struct { char nome[16]; char storage[16]; int forma[4]; int n_forma; int passi[4]; int n_passi; int float32; } Tensore;

static int pkl_leggi(const uint8_t *p, size_t n, Tensore *t, int max) {
    int k = -1, stato = 0;   // stato: 0 cerco nome, 1 cerco storage id, 2 dopo PERSID: offset, 3 forma, 4 passi
    char ultimo[64] = "";
    int8_t memo[256] = {0};  // per ogni posto della memoria del pickle: 1 = FloatStorage, 2 = altro tipo
    int8_t appena = 0;       // tipo dell'ultimo oggetto messo sulla pila
    size_t i = 2;            // salto PROTO
    while (i < n) {
        uint8_t op = p[i++];
        switch (op) {
        case 'X': {          // BINUNICODE
            uint32_t l = u32(p + i); i += 4;
            int c = l < 63 ? (int)l : 63;
            memcpy(ultimo, p + i, c); ultimo[c] = 0; i += l;
            appena = 0;
            if (stato == 0 && (!strcmp(ultimo, "W_enc") || !strcmp(ultimo, "W_dec") ||
                               !strcmp(ultimo, "b_enc") || !strcmp(ultimo, "b_dec"))) {
                if (++k >= max) return -1;
                memset(&t[k], 0, sizeof t[k]);
                strcpy(t[k].nome, ultimo);
                stato = 1;
            } else if (stato == 1 && ultimo[0] >= '0' && ultimo[0] <= '9') {
                snprintf(t[k].storage, sizeof t[k].storage, "%.15s", ultimo);
            }
            break;
        }
        case 'c': {          // GLOBAL "modulo\nnome\n"
            const char *g = (const char *)p + i;
            appena = 0;
            if (!strncmp(g, "torch\nFloatStorage\n", 19)) appena = 1;
            else if (!strncmp(g, "torch\n", 6) && strstr(g, "Storage\n") && strstr(g, "Storage\n") < g + 40) appena = 2;
            for (int nl = 0; nl < 2 && i < n; i++) if (p[i] == '\n') nl++;
            break;
        }
        case 'q': memo[p[i]] = appena; i += 1; break;            // BINPUT
        case 'r': i += 4; break;                                 // LONG_BINPUT
        case 'h': appena = memo[p[i]]; i += 1; break;            // BINGET
        case 'j': appena = 0; i += 4; break;                     // LONG_BINGET
        case 'Q': if (stato == 1) stato = 2; break;              // BINPERSID: fine descrizione storage
        case 'K': case 'M': case 'J': {                          // interi
            int v = op == 'K' ? p[i] : op == 'M' ? u16(p + i) : (int)u32(p + i);
            i += op == 'K' ? 1 : op == 'M' ? 2 : 4;
            appena = 0;
            if (stato == 2) stato = 3;                           // il primo e' l'offset
            else if (stato == 3 && t[k].n_forma < 4) t[k].forma[t[k].n_forma++] = v;
            else if (stato == 4 && t[k].n_passi < 4) t[k].passi[t[k].n_passi++] = v;
            break;
        }
        case 0x85: case 0x86: case 0x87: case 't':               // fine tupla
            if (stato == 3) stato = 4; else if (stato == 4) stato = 0;
            break;
        case '.': return k + 1;                                  // STOP
        default: break;                                          // opcode senza argomenti
        }
        if (stato == 1 && k >= 0 && appena) t[k].float32 = appena == 1;
    }
    return k + 1;
}

// ----------------------------------------------------------------- API
int sae_apri(Sae *s, const char *percorso) {
    memset(s, 0, sizeof *s);
    HANDLE f = CreateFileA(percorso, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) { snprintf(s->errore, 256, "non trovo %s", percorso); return -1; }
    LARGE_INTEGER dim; GetFileSizeEx(f, &dim);
    HANDLE m = CreateFileMappingA(f, NULL, PAGE_READONLY, 0, 0, NULL);
    const uint8_t *b = m ? MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0) : NULL;
    if (!b) { CloseHandle(f); snprintf(s->errore, 256, "non riesco a mappare il file"); return -1; }
    s->h_file_ = f; s->h_map_ = m; s->mappa_ = (void *)b;

    Voce v[64];
    int nv = zip_indice(b, (uint64_t)dim.QuadPart, v, 64);
    if (nv <= 0) { snprintf(s->errore, 256, "il file non e' uno zip di PyTorch"); sae_chiudi(s); return -1; }
    const Voce *pkl = NULL;
    for (int i = 0; i < nv; i++) {
        size_t l = strlen(v[i].nome);
        if (l >= 8 && !strcmp(v[i].nome + l - 8, "data.pkl")) pkl = &v[i];
    }
    if (!pkl) { snprintf(s->errore, 256, "manca data.pkl"); sae_chiudi(s); return -1; }

    Tensore t[8];
    int nt = pkl_leggi(b + pkl->inizio, (size_t)pkl->dim, t, 8);
    for (int j = 0; j < nt; j++) {
        if (!t[j].float32) { snprintf(s->errore, 256, "%s non e' float32", t[j].nome); sae_chiudi(s); return -1; }
        char cerco[32]; snprintf(cerco, sizeof cerco, "/data/%s", t[j].storage);
        const float *dati = NULL; uint64_t byte = 0;
        for (int i = 0; i < nv; i++) {
            size_t l = strlen(v[i].nome), lc = strlen(cerco);
            if (l >= lc && !strcmp(v[i].nome + l - lc, cerco)) { dati = (const float *)(b + v[i].inizio); byte = v[i].dim; }
        }
        if (!dati) { snprintf(s->errore, 256, "manca lo storage di %s", t[j].nome); sae_chiudi(s); return -1; }
        uint64_t attesi = 4;
        for (int d = 0; d < t[j].n_forma; d++) attesi *= (uint64_t)t[j].forma[d];
        if (attesi != byte) { snprintf(s->errore, 256, "%s: dimensioni incoerenti", t[j].nome); sae_chiudi(s); return -1; }
        if (!strcmp(t[j].nome, "W_enc")) {
            s->W_enc = dati; s->d_sae = t[j].forma[0]; s->d_model = t[j].forma[1];
            s->W_enc_girata = t[j].n_passi == 2 && t[j].passi[0] == 1;   // salvata come d_model x d_sae
        }
        if (!strcmp(t[j].nome, "W_dec") && !(t[j].n_passi == 2 && t[j].passi[1] == 1)) {
            snprintf(s->errore, 256, "W_dec salvata in un ordine inatteso"); sae_chiudi(s); return -1;
        }
        if (!strcmp(t[j].nome, "W_dec")) s->W_dec = dati;
        if (!strcmp(t[j].nome, "b_enc")) s->b_enc = dati;
        if (!strcmp(t[j].nome, "b_dec")) s->b_dec = dati;
    }
    if (!s->W_enc || !s->W_dec || !s->b_enc || !s->b_dec) { snprintf(s->errore, 256, "mancano dei pezzi dello SAE"); sae_chiudi(s); return -1; }
    return 0;
}

// I pesi rimangono sulla scheda fino al cambio di strato. Il grafo del lotto
// viene riusato finché non cambia la lunghezza (tipicamente 512 per gli indici).
typedef struct SaeGpu {
    ggml_backend_t backend;
    struct ggml_context *pesi, *lotto;
    ggml_backend_buffer_t memoria, lavoro;
    struct ggml_tensor *w, *bias, *h, *pre;
    struct ggml_cgraph *grafo;
} SaeGpu;

static void libera_gpu(Sae *s) {
    SaeGpu *g = s->gpu;
    if (!g) return;
    ggml_backend_buffer_free(g->lavoro); ggml_free(g->lotto);
    ggml_backend_buffer_free(g->memoria); ggml_free(g->pesi);
    ggml_backend_free(g->backend);
    free(g); s->gpu = NULL;
}

int sae_attiva_gpu(Sae *s, ggml_backend_dev_t dev) {
    libera_gpu(s);
    if (!dev) return 0;
    int D = s->d_model, F = s->d_sae;
    size_t libera, totale;
    ggml_backend_dev_memory(dev, &libera, &totale);
    // Lascia spazio al lotto da 512 e al motore del modello.
    if (libera < sizeof(float) * ((size_t)D*F + (size_t)512*(D+F)) + (256u << 20)) return 0;
    SaeGpu *g = s->gpu = calloc(1, sizeof *g);
    if (!g) return 0;
    g->backend = ggml_backend_dev_init(dev, NULL);
    if (!g->backend) goto errore;
    g->pesi = ggml_init((struct ggml_init_params){2 * ggml_tensor_overhead(), NULL, true});
    if (!g->pesi) goto errore;
    g->w = ggml_new_tensor_2d(g->pesi, GGML_TYPE_F32, D, F);
    g->bias = ggml_new_tensor_1d(g->pesi, GGML_TYPE_F32, F);
    g->memoria = ggml_backend_alloc_ctx_tensors(g->pesi, g->backend);
    if (!g->memoria) goto errore;
    ggml_backend_tensor_set(g->bias, s->b_enc, 0, ggml_nbytes(g->bias));
    if (!s->W_enc_girata) {
        ggml_backend_tensor_set(g->w, s->W_enc, 0, ggml_nbytes(g->w));
    } else {
        // Qwen-Scope salva W_enc trasposta. Si gira una sola volta, a pezzi,
        // evitando una seconda copia completa da 1 GiB in RAM.
        enum { BLOCCO = 512 };
        size_t riga = sizeof(float) * D;
        float *tmp = malloc(BLOCCO * riga);
        if (!tmp) goto errore;
        for (int base = 0; base < F; base += BLOCCO) {
            int n = F - base < BLOCCO ? F - base : BLOCCO;
            for (int a = 0; a < n; a += 32)
                for (int d = 0; d < D; d++)
                    for (int f = a; f < n && f < a + 32; f++)
                        tmp[(size_t)f*D + d] = s->W_enc[(size_t)d*F + base + f];
            ggml_backend_tensor_set(g->w, tmp, base*riga, n*riga);
        }
        free(tmp);
    }
    return 1;
errore:
    libera_gpu(s); return 0;
}

static int calcola_gpu(SaeGpu *g, const float *h, int n, float *pre) {
    if (!g->h || g->h->ne[1] != n) {
        ggml_backend_buffer_free(g->lavoro); g->lavoro = NULL;
        ggml_free(g->lotto);
        size_t spazio = 3 * ggml_tensor_overhead() + ggml_graph_overhead_custom(16, false);
        g->lotto = ggml_init((struct ggml_init_params){spazio, NULL, true});
        if (!g->lotto) return 0;
        g->h = ggml_new_tensor_2d(g->lotto, GGML_TYPE_F32, g->w->ne[0], n);
        struct ggml_tensor *prodotto = ggml_mul_mat(g->lotto, g->w, g->h);
        ggml_prec_set_acc(prodotto, GGML_PREC_F32);
        g->pre = ggml_add_inplace(g->lotto, prodotto, g->bias);
        if (!ggml_backend_supports_op(g->backend, prodotto) || !ggml_backend_supports_op(g->backend, g->pre)) return 0;
        g->grafo = ggml_new_graph_custom(g->lotto, 16, false);
        ggml_build_forward_expand(g->grafo, g->pre);
        g->lavoro = ggml_backend_alloc_ctx_tensors(g->lotto, g->backend);
        if (!g->lavoro) return 0;
    }
    ggml_backend_tensor_set(g->h, h, 0, ggml_nbytes(g->h));
    if (ggml_backend_graph_compute(g->backend, g->grafo) != GGML_STATUS_SUCCESS) return 0;
    ggml_backend_tensor_get(g->pre, pre, 0, ggml_nbytes(g->pre));
    return 1;
}

void sae_chiudi(Sae *s) {
    libera_gpu(s);
    if (s->mappa_) UnmapViewOfFile(s->mappa_);
    if (s->h_map_) CloseHandle(s->h_map_);
    if (s->h_file_) CloseHandle(s->h_file_);
    s->mappa_ = s->h_map_ = s->h_file_ = NULL;
}

int sae_codifica(const Sae *s, const float *h, int k, int *idx, float *val) {
    scegli_cicli();
    const int D = s->d_model, F = s->d_sae;
    float *pre = malloc(sizeof(float) * F);
    if (!s->W_enc_girata) {
        #pragma omp parallel for schedule(static)
        for (int f = 0; f < F; f++) {
            pre[f] = dot(s->W_enc + (size_t)f * D, h, D) + s->b_enc[f];
        }
    } else {
        // W_enc salvata "girata" (riga d = il numero d di ogni feature): si somma riga per riga.
        // Ogni thread si prende un blocco di feature e scorre tutte le righe.
        #pragma omp parallel
        {
            int nt = omp_get_num_threads(), id = omp_get_thread_num();
            int blocco = ((F + nt - 1) / nt + 15) & ~15;
            int f0 = id * blocco, f1 = f0 + blocco < F ? f0 + blocco : F;
            for (int f = f0; f < f1; f++) pre[f] = s->b_enc[f];
            for (int d = 0; d < D; d++) {
                if (f1 > f0) axpy(pre + f0, s->W_enc + (size_t)d * F + f0, h[d], f1 - f0);
            }
        }
    }
    // le k piu' alte: piccolo elenco ordinato (k e' 50 o 100, va benissimo)
    int n = 0;
    for (int f = 0; f < F; f++) {
        float x = pre[f];
        if (n == k && x <= val[k - 1]) continue;
        int j = n < k ? n++ : k - 1;
        while (j > 0 && val[j - 1] < x) { val[j] = val[j - 1]; idx[j] = idx[j - 1]; j--; }
        val[j] = x; idx[j] = f;
    }
    free(pre);
    int positivi = 0;
    for (int j = 0; j < n; j++) { if (val[j] < 0) val[j] = 0; else positivi++; }
    return positivi;
}

void sae_ricostruisci(const Sae *s, int k, const int *idx, const float *val, float *out) {
    const int D = s->d_model, F = s->d_sae;
    for (int d = 0; d < D; d++) {
        float a = s->b_dec[d];
        for (int j = 0; j < k; j++) a += val[j] * s->W_dec[(size_t)d * F + idx[j]];
        out[d] = a;
    }
}

void sae_direzione(const Sae *s, int f, float *out) {
    const int D = s->d_model, F = s->d_sae;
    double n = 0;
    for (int d = 0; d < D; d++) { out[d] = s->W_dec[(size_t)d * F + f]; n += (double)out[d] * out[d]; }
    float inv = (float)(1.0 / sqrt(n));
    for (int d = 0; d < D; d++) out[d] *= inv;
}

// Piu' token insieme: la matrice W_enc (fino a 1 GB) viene letta UNA volta sola per tutti.
// H: n x d_model. idx/val: n x k. accese: n (puo' essere NULL).
static void calcola_cpu(const Sae *s, const float *H, int n, float *pre) {
    scegli_cicli();
    const int D = s->d_model, F = s->d_sae;
    #pragma omp parallel
    {
        int nt = omp_get_num_threads(), id = omp_get_thread_num();
        int blocco = ((F + nt - 1) / nt + 15) & ~15;
        int f0 = id * blocco, f1 = f0 + blocco < F ? f0 + blocco : F;
        for (int t = 0; t < n; t++) for (int f = f0; f < f1; f++) pre[(size_t)t * F + f] = s->b_enc[f];
        if (s->W_enc_girata) {
            for (int d = 0; d < D; d++) {
                const float *w = s->W_enc + (size_t)d * F;
                if (f1 > f0) for (int t = 0; t < n; t++) axpy(pre + (size_t)t * F + f0, w + f0, H[(size_t)t * D + d], f1 - f0);
            }
        } else {
            for (int f = f0; f < f1; f++) {
                const float *w = s->W_enc + (size_t)f * D;
                for (int t = 0; t < n; t++) pre[(size_t)t * F + f] += dot(w, H + (size_t)t * D, D);
            }
        }
    }
}

void sae_codifica_molti(Sae *s, const float *H, int n, int k, int *idx, float *val, int *accese) {
    const int F = s->d_sae;
    float *pre = malloc(sizeof(float) * (size_t)n * F);
    if (s->gpu && !calcola_gpu(s->gpu, H, n, pre)) libera_gpu(s);
    if (!s->gpu) calcola_cpu(s, H, n, pre);
    // Stessa selezione delle feature (anche a parità di valore) sui due percorsi.
    #pragma omp parallel for schedule(dynamic)
    for (int t = 0; t < n; t++) {
        const float *p = pre + (size_t)t * F;
        int *ix = idx + (size_t)t * k; float *vl = val + (size_t)t * k;
        int m = 0;
        for (int f = 0; f < F; f++) {
            float x = p[f];
            if (m == k && x <= vl[k - 1]) continue;
            int j = m < k ? m++ : k - 1;
            while (j > 0 && vl[j - 1] < x) { vl[j] = vl[j - 1]; ix[j] = ix[j - 1]; j--; }
            vl[j] = x; ix[j] = f;
        }
        int pos = 0;
        for (int j = 0; j < m; j++) { if (vl[j] < 0) vl[j] = 0; else pos++; }
        if (accese) accese[t] = pos;
    }
    free(pre);
}
