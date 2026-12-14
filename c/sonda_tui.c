// Sonda da terminale: la stessa analisi della finestra di Windows, disegnata con caratteri e colori
// (in stile btop). Quattro schede come la finestra: Cosa si accende, Confronta, Steering, Esplora feature.
// Funziona in ogni terminale moderno e via SSH.
//
//   sonda [--modello N] [--strato S] [--testo "..."] [--scheda 1-4] [--modelli DIR] [--sae DIR] [--dati DIR] [--lingua it|en]
//
// Dati in $XDG_DATA_HOME/sonda (di solito ~/.local/share/sonda): modelli/, sae/, nomi/, indici/, corpus/, etichette.json.

#define TB_IMPL
#define TB_OPT_ATTR_W 64
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#include "termbox2.h"
#pragma GCC diagnostic pop

#include "motore.h"
#include "sae.h"
#include "dati.h"
#include "nomi.h"
#include "corpus.h"
#include "scarica.h"
#include "piattaforma.h"
#include "catalogo.h"

#include <dirent.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <math.h>

#define MAX_TOK 512
#define P 1024
#define MAX_STRATI 128
#define MAX_ZONE 1500
#define MAX_CORPORA 64
#define LIMITE_SUGG 40

// il piccolo modello "istruito" che propone i nomi delle feature (come nella finestra)
#define NOMI_FILE "Qwen3-4B-Instruct-2507-Q4_K_M.gguf"
#define NOMI_URL  "https://huggingface.co/unsloth/Qwen3-4B-Instruct-2507-GGUF/resolve/main/" NOMI_FILE
#define NOMI_BYTE 2497281120ull
#define NOMI_SHA  "3605803b982cb64aead44f6c1b2ae36e3acdb41d8e46c8a94c6533bc4c67e597"

// ------------------------------------------------------------------ colori (0xRRGGBB)
#define ROSA     0xff2e6e
#define BLU      0x4f8ff7
#define ARANCIO  0xf59e0b
#define VERDE    0x22c55e
#define TESTO    0xe4e4ef
#define TENUE    0x8a8aa0
#define BORDO    0x4b4b63
#define FONDO_T  0x262636   // fondo di un token spento, e delle caselle
#define NP_COL   0x7fa7d9   // i nomi di Neuronpedia, per distinguerli dalle etichette tue
static const uint32_t COL_SCHEDA[4] = {ROSA, BLU, ARANCIO, VERDE};

static uint32_t mescola(uint32_t a, uint32_t b, double t) {
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    int r = (int)(((a >> 16) & 255) * (1 - t) + ((b >> 16) & 255) * t);
    int g = (int)(((a >> 8) & 255) * (1 - t) + ((b >> 8) & 255) * t);
    int c = (int)((a & 255) * (1 - t) + (b & 255) * t);
    uint32_t x = (uint32_t)(r << 16 | g << 8 | c);
    return x ? x : TB_HI_BLACK;
}

// ------------------------------------------------------------------ stato
typedef struct { int f, pos, conta; float picco; } RigaF;
typedef struct {
    int n, k, strato, mod;
    int *idx; float *val;
    char **pezzi;
    double s_modello, s_sae, materia_oscura;
    RigaF *righe; int n_righe;
} Analisi;

typedef struct { int f; float diff, ma, mb; } RigaC;
typedef struct { RigaC *r[2]; int n[2], strato, mod, na, nb; } Confronto;

typedef struct { float v; int n, hit; char **pezzi; } RigaEs;

// casella di testo: una riga, o piu' righe (i gruppi di Confronta). num: 1 = solo cifre, 2 = numero con virgola
typedef struct { char t[4096]; int cur, multi, num, vs; } Campo;
typedef struct { int sel, scroll, vis; } Lista;
typedef struct { int x, y, w, h, fuoco, val; } Zona;   // dove si puo' cliccare (val = riga, token o voce)

enum { LAV_NIENTE, LAV_ANALIZZA, LAV_SCARICA_SAE, LAV_CARICA, LAV_CONFRONTA, LAV_GENERA, LAV_INDICE, LAV_WEB, LAV_NOME };
enum { MODO_FEATURE, MODO_AB, MODO_SPEGNI };
enum { SC_ACCENDE, SC_CONFRONTA, SC_STEERING, SC_ESPLORA };
static const int N_FUOCO[4] = {3, 5, 7, 6};

static struct {
    char dir_dati[P], dir_modelli[P], dir_sae[P], dir_nomi[P], dir_indici[P], dir_corpus[P];
    char file_corpus[P], file_etichette[P], file_conf[P];
    int mod, strato;                 // scelti
    // del lavoratore (thread a parte); m si apre e si chiude solo tenendo mx_m
    Motore *m; volatile int mod_caricato; pthread_mutex_t mx_m;
    Sae sae; int sae_aperto, sae_mod, sae_strato;
    float norma[MAX_STRATI];         // lunghezza tipica del residuo per strato (0 = da calcolare)
    Motore *nominatore;
    // risultati (passano dal lavoratore alla finestra sotto mx)
    Analisi *an, *nuova;
    Confronto *conf, *conf_nuovo;
    char *gen[2]; char gen_info[800]; int gen_spegni;
    Indice *ix, *ix_nuovo; int ix_mod, ix_strato, ix_gen; char ix_corpus[256];
    int ixn_mod, ixn_strato; char ixn_corpus[256];
    char *nome_nuovo; int nome_f;
    int web_pronto;
    Etichette et;
    Nomi nomi, nomi_nuovi; int nomi_mod, nomi_pronti, nomi_scaricando; char nomi_provato[64];
    // interfaccia
    int tab, fuoco[4];
    Campo frase, ga, gb, quante, prompt, feat3, forza, ntok, temp, seme, feat4, etich;
    int modo;
    int sel_tok, sel_riga, scroll, sel_f, righe_vis;   // scheda 1
    Lista lc[2];                                       // scheda 2: le due liste A e B
    int f4; Lista lsugg, lsalv; int es_scroll, es_vis; // scheda 4
    RigaEs *es; int n_es, es_gen, es_f, es_pronto;
    int sugg[LIMITE_SUGG], n_sugg, sugg_tot, sugg_min, sugg_max, sugg_vive, sugg_gen;
    char corpora[MAX_CORPORA][256]; int n_corpora, corpus_sel; char corpus[256];
    int conferma_nome, autocarica_mod;
    int menu, menu_sel;
    char stato[600]; uint32_t stato_col;
    // lavoro in corso
    pthread_t th; volatile int occupato, ferma; int lavoro; volatile double avanzamento; volatile int barra;
    struct { int mod, strato, modo, feature, ntok, quante, f; float forza, temp; uint32_t seme; char *testo, *a, *b; char corpus[256]; } L;
    pthread_mutex_t mx;
    Zona zone[MAX_ZONE]; int n_zone;
    int tab_x[5], tab_y;
} S;

static void stato(uint32_t col, const char *fmt, ...) {
    va_list a; va_start(a, fmt);
    pthread_mutex_lock(&S.mx);
    vsnprintf(S.stato, sizeof S.stato, fmt, a); S.stato_col = col;
    pthread_mutex_unlock(&S.mx);
    va_end(a);
}
static void virgola(char *s) { if (!pt_inglese) for (; *s; s++) if (*s == '.') *s = ','; }

// ------------------------------------------------------------------ percorsi
static void percorso_modello(int mod, char *out, int n, int *ok) {
    for (int i = 0; i < 4 && CAT[mod].gguf[i]; i++) {
        snprintf(out, n, "%s/%s", S.dir_modelli, CAT[mod].gguf[i]);
        if (pt_esiste(out)) { *ok = 1; return; }
    }
    snprintf(out, n, "%s/%s", S.dir_modelli, CAT[mod].gguf[0]); *ok = 0;
}
static void percorso_sae(int mod, int strato, char *out, int n) {
    snprintf(out, n, "%s/%s/layer%d.sae.pt", S.dir_sae, strrchr(CAT[mod].repo, '/') + 1, strato);
}
static void percorso_nomi(int mod, char *out, int n) {
    snprintf(out, n, "%s/%s_%s.tsv", S.dir_nomi, CAT[mod].np_modello, CAT[mod].np_sae);
}
// stessi nomi della finestra: <modello>[_<corpus>]_L<strato>.idx
static void percorso_indice(int mod, int strato, const char *corpus, char *out, int n) {
    snprintf(out, n, "%s/%s%s%s_L%d.idx", S.dir_indici, CAT[mod].nome, *corpus ? "_" : "", corpus, strato);
}
static void percorso_corpus(const char *nome, char *out, int n) {
    if (*nome) snprintf(out, n, "%s/%s.txt", S.dir_corpus, nome);
    else snprintf(out, n, "%s", S.file_corpus);
}
static void salva_conf(void) {
    FILE *f = pt_fopen(S.file_conf, "w");
    if (f) { fprintf(f, "modello=%d\nstrato=%d\ncorpus=%s\n", S.mod, S.strato, S.corpus); fclose(f); }
}

// ------------------------------------------------------------------ etichette e nomi
static void chiave_etichetta(int mod, int strato, int f, char *k, int n) { snprintf(k, n, "%sL%d/%d", CAT[mod].pref, strato, f); }
static const char *etichetta_utente(int mod, int strato, int f) {
    char k[128]; chiave_etichetta(mod, strato, f, k, sizeof k);
    return etichette_trova(&S.et, k);
}
// *np = 1 se e' un nome di Neuronpedia
static const char *etichetta(int mod, int strato, int f, int *np) {
    *np = 0;
    const char *e = etichetta_utente(mod, strato, f);
    if (e) return e;
    if (S.nomi_mod != mod || strato != CAT[mod].np_strato) return NULL;
    const char *n = nomi_trova(&S.nomi, f);
    if (n) *np = 1;
    return n;
}

static void *lav_nomi(void *p) {
    int mod = (int)(intptr_t)p;
    char dest[P], err[512] = "";
    pt_crea_cartella(S.dir_nomi);
    percorso_nomi(mod, dest, sizeof dest);
    if (!pt_esiste(dest)) {
        stato(TENUE, TR("Scarico i nomi delle feature da Neuronpedia…", "Downloading feature names from Neuronpedia…"));
        if (nomi_scarica_neuronpedia(CAT[mod].np_modello, CAT[mod].np_sae, 0, dest, S.dir_nomi, NULL, NULL, err, sizeof err)) {
            stato(ROSA, TR("Nomi di Neuronpedia non scaricati: %s", "Neuronpedia names not downloaded: %s"), err);
            S.nomi_scaricando = 0; return NULL;
        }
    }
    Nomi n;
    if (!nomi_carica(&n, dest, 131072)) {
        int k = 0; for (int i = 0; i < n.n; i++) k += n.nome[i] != NULL;
        pthread_mutex_lock(&S.mx); S.nomi_nuovi = n; S.nomi_pronti = mod + 1; pthread_mutex_unlock(&S.mx);
        stato(VERDE, TR("Nomi di Neuronpedia pronti: %d feature dello strato %d (segnate NP).", "Neuronpedia names ready: %d features of layer %d (marked NP)."), k, CAT[mod].np_strato);
    }
    S.nomi_scaricando = 0;
    return NULL;
}
// una volta per modello e per sessione: se il download non riesce non si riprova di continuo
static void prepara_nomi(int mod) {
    if (mod < 0 || !CAT[mod].np_modello || S.nomi_mod == mod || S.nomi_scaricando || S.nomi_provato[mod]) return;
    S.nomi_scaricando = 1; S.nomi_provato[mod] = 1;
    pthread_t t;
    if (pthread_create(&t, NULL, lav_nomi, (void *)(intptr_t)mod)) S.nomi_scaricando = 0;
    else pthread_detach(t);
}

// ------------------------------------------------------------------ testi
static char **righe_di(const char *testo, int *n) {
    char **r = NULL; *n = 0;
    const char *p = testo;
    while (*p) {
        const char *e = p; while (*e && *e != '\n') e++;
        const char *a = p, *b = e;
        while (a < b && (*a == ' ' || *a == '\t' || *a == '\r')) a++;
        while (b > a && (b[-1] == ' ' || b[-1] == '\t' || b[-1] == '\r')) b--;
        if (b > a) {
            r = realloc(r, sizeof(char *) * (*n + 1));
            r[*n] = malloc(b - a + 1); memcpy(r[*n], a, b - a); r[*n][b - a] = 0; (*n)++;
        }
        p = *e ? e + 1 : e;
    }
    return r;
}
static void libera_righe(char **r, int n) { for (int i = 0; i < n; i++) free(r[i]); free(r); }

static char *pezzo_pulito(Motore *m, int32_t t) {
    char b[256]; int l = motore_pezzo(m, t, b, sizeof b - 1); if (l < 0) l = 0; b[l] = 0;
    // UTF-8 rotto (mezzo carattere) -> carattere di sostituzione; a capo e tab visibili
    char *o = malloc(l * 3 + 8); int j = 0, vuoto = 1;
    for (int i = 0; i < l; ) {
        unsigned char c = (unsigned char)b[i]; int n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        int valido = n && i + n <= l;
        for (int q = 1; valido && q < n; q++) if (((unsigned char)b[i + q] >> 6) != 2) valido = 0;
        if (!valido) { memcpy(o + j, "\xEF\xBF\xBD", 3); j += 3; i++; vuoto = 0; continue; }
        if (c == '\n') { memcpy(o + j, "\xE2\x86\xB5", 3); j += 3; vuoto = 0; }        // ↵
        else if (c == '\t') { memcpy(o + j, "\xE2\x86\x92", 3); j += 3; vuoto = 0; }   // →
        else if (c == '\r') o[j++] = ' ';
        else { memcpy(o + j, b + i, n); j += n; if (c != ' ') vuoto = 0; }
        i += n;
    }
    o[j] = 0;
    if (vuoto) { free(o); o = strdup("\xE2\x90\xA3"); }   // ␣
    return o;
}

// ------------------------------------------------------------------ lavoro (thread a parte)
static int prog_barra(uint64_t fatto, uint64_t tot, void *ud) {
    (void)ud; S.avanzamento = tot ? (double)fatto / tot : 0; return S.ferma;
}
static void su_avanza(float x, void *ud) { (void)ud; S.avanzamento = x < 0 ? 1 : x; }

static int prepara_motore(int mod) {
    if (S.m && S.mod_caricato == mod) return 0;
    char p[P]; int ok;
    percorso_modello(mod, p, sizeof p, &ok);
    if (!ok) { stato(ROSA, TR("Manca il modello: %s", "Model missing: %s"), p); return -1; }
    pthread_mutex_lock(&S.mx_m);
    if (S.sae_aperto) { sae_chiudi(&S.sae); S.sae_aperto = 0; }
    if (S.m) motore_chiudi(S.m);
    S.m = NULL; S.mod_caricato = -1;
    pthread_mutex_unlock(&S.mx_m);
    stato(TENUE, TR("Carico %s (%.1f GB)…", "Loading %s (%.1f GB)…"), CAT[mod].nome, pt_dimensione(p) / 1e9);
    char err[512];
    double t0 = pt_adesso();
    S.avanzamento = 0; S.barra = 1;
    motore_avanzamento(su_avanza, NULL);
    Motore *m = motore_apri(p, err, sizeof err);
    motore_avanzamento(NULL, NULL);
    S.barra = 0;
    if (!m) { stato(ROSA, "%s", err); return -1; }
    pthread_mutex_lock(&S.mx_m); S.m = m; S.mod_caricato = mod; pthread_mutex_unlock(&S.mx_m);
    memset(S.norma, 0, sizeof S.norma);
    char t[32]; snprintf(t, sizeof t, "%.1f", pt_adesso() - t0); virgola(t);
    stato(TENUE, TR("%s pronto in %s s.", "%s ready in %s s."), CAT[mod].nome, t);
    return 0;
}
static int prepara_sae(int mod, int strato) {
    if (S.sae_aperto && S.sae_mod == mod && S.sae_strato == strato) return 0;
    if (S.sae_aperto) { sae_chiudi(&S.sae); S.sae_aperto = 0; }
    char p[P]; percorso_sae(mod, strato, p, sizeof p);
    if (!pt_esiste(p)) {
        stato(ARANCIO, TR("Manca lo SAE dello strato %d (%.2f GB): premi d per scaricarlo.", "The SAE of layer %d is missing (%.2f GB): press d to download it."), strato, CAT[mod].gb_strato);
        return -1;
    }
    if (sae_apri(&S.sae, p)) { stato(ROSA, "SAE: %s", S.sae.errore); return -1; }
    if (S.sae.d_model != motore_n_embd(S.m)) {
        stato(ROSA, TR("Questo SAE e' per vettori da %d numeri, il modello ne ha %d.", "This SAE is for vectors of %d numbers, the model has %d."), S.sae.d_model, motore_n_embd(S.m));
        sae_chiudi(&S.sae); return -1;
    }
    S.sae_aperto = 1; S.sae_mod = mod; S.sae_strato = strato;
    return 0;
}

// --- 1. cosa si accende
static void analizza(void) {
    int mod = S.L.mod, strato = S.L.strato;
    if (prepara_motore(mod) || prepara_sae(mod, strato)) return;
    int32_t tok[MAX_TOK];
    int n = motore_tokenizza(S.m, S.L.testo, tok, MAX_TOK);
    if (n <= 0) { stato(ARANCIO, TR("Scrivi un testo.", "Write some text.")); return; }
    stato(TENUE, TR("Leggo lo strato %d…", "Reading layer %d…"), strato);
    double t0 = pt_adesso();
    float *h = motore_leggi(S.m, tok, n, strato);
    if (!h) { stato(ROSA, TR("Lettura dello strato non riuscita.", "Could not read the layer.")); return; }
    double t1 = pt_adesso();
    int k = CAT[mod].k, D = S.sae.d_model;
    Analisi *an = calloc(1, sizeof *an);
    an->n = n; an->k = k; an->strato = strato; an->mod = mod;
    an->idx = malloc(sizeof(int) * n * k); an->val = malloc(sizeof(float) * n * k);
    int *acc = malloc(sizeof(int) * n);
    sae_codifica_molti(&S.sae, h, n, k, an->idx, an->val, acc); free(acc);
    an->s_modello = t1 - t0; an->s_sae = pt_adesso() - t1;
    if (n > 1) {   // materia oscura: come nella finestra, primo token escluso
        float *ric = malloc(sizeof(float) * D);
        double *media = calloc(D, sizeof(double)), err = 0, tot = 0;
        for (int i = 1; i < n; i++) for (int d = 0; d < D; d++) media[d] += h[(size_t)i * D + d] / (n - 1);
        for (int i = 1; i < n; i++) {
            sae_ricostruisci(&S.sae, k, an->idx + i * k, an->val + i * k, ric);
            for (int d = 0; d < D; d++) { double e = h[(size_t)i * D + d] - ric[d], q = h[(size_t)i * D + d] - media[d]; err += e * e; tot += q * q; }
        }
        an->materia_oscura = tot > 0 ? err / tot : 0;
        free(ric); free(media);
    }
    free(h);
    an->pezzi = malloc(sizeof(char *) * n);
    for (int i = 0; i < n; i++) an->pezzi[i] = pezzo_pulito(S.m, tok[i]);
    // riepilogo: ogni feature col suo picco (primo token escluso), ordinate per picco
    an->righe = malloc(sizeof(RigaF) * (n * k + 1));
    for (int t = n > 1 ? 1 : 0; t < n; t++)
        for (int j = 0; j < k; j++) {
            int f = an->idx[t * k + j]; float v = an->val[t * k + j];
            if (v <= 0) continue;
            int q = 0; while (q < an->n_righe && an->righe[q].f != f) q++;
            if (q == an->n_righe) an->righe[an->n_righe++] = (RigaF){f, t, 0, v};
            an->righe[q].conta++;
            if (v > an->righe[q].picco) { an->righe[q].picco = v; an->righe[q].pos = t; }
        }
    for (int i = 1; i < an->n_righe; i++) { RigaF x = an->righe[i]; int j = i; while (j > 0 && an->righe[j - 1].picco < x.picco) { an->righe[j] = an->righe[j - 1]; j--; } an->righe[j] = x; }
    pthread_mutex_lock(&S.mx); S.nuova = an; pthread_mutex_unlock(&S.mx);
    stato(TENUE, "");
}

static void scarica_sae(void) {
    int mod = S.L.mod, strato = S.L.strato;
    char dest[P], dir[P], url[512], err[256];
    snprintf(dir, sizeof dir, "%s/%s", S.dir_sae, strrchr(CAT[mod].repo, '/') + 1);
    pt_crea_cartella(S.dir_sae); pt_crea_cartella(dir);
    percorso_sae(mod, strato, dest, sizeof dest);
    snprintf(url, sizeof url, "https://huggingface.co/%s/resolve/main/layer%d.sae.pt", CAT[mod].repo, strato);
    stato(TENUE, TR("Scarico lo SAE dello strato %d…", "Downloading the SAE of layer %d…"), strato);
    S.avanzamento = 0; S.barra = 1;
    int r = scarica_file(url, dest, prog_barra, NULL, err, sizeof err);
    if (r == 1) stato(ARANCIO, TR("Download fermato. Premi d per riprenderlo da dove era.", "Download stopped. Press d to resume it."));
    else if (r) stato(ROSA, TR("Download non riuscito: %s", "Download failed: %s"), err);
    else stato(VERDE, TR("SAE dello strato %d scaricato.", "SAE of layer %d downloaded."), strato);
}

// --- 2. confronta: media di ogni feature sui token di A e di B (primo token escluso)
static float *medie_sae(char **frasi, int n, int strato, int k) {
    int F = S.sae.d_sae;
    float *m = calloc(F, sizeof(float)); long tot = 0;
    for (int s = 0; s < n && !S.ferma; s++) {
        int32_t tok[MAX_TOK]; int nt = motore_tokenizza(S.m, frasi[s], tok, MAX_TOK);
        if (nt < 2) continue;
        float *h = motore_leggi(S.m, tok, nt, strato);
        if (!h) continue;
        int *I = malloc(sizeof(int) * nt * k); float *V = malloc(sizeof(float) * nt * k);
        sae_codifica_molti(&S.sae, h, nt, k, I, V, NULL);
        for (int t = 1; t < nt; t++) for (int j = 0; j < k; j++) m[I[t * k + j]] += V[t * k + j];
        tot += nt - 1;
        free(I); free(V); free(h);
    }
    for (int f = 0; f < F; f++) m[f] /= tot ? tot : 1;
    return m;
}
static void confronta(void) {
    int mod = S.L.mod, strato = S.L.strato, quante = S.L.quante;
    if (prepara_motore(mod) || prepara_sae(mod, strato)) return;
    int na, nb; char **a = righe_di(S.L.a, &na), **b = righe_di(S.L.b, &nb);
    stato(TENUE, TR("Confronto %d frasi contro %d allo strato %d…", "Comparing %d sentences against %d at layer %d…"), na, nb, strato);
    int k = CAT[mod].k, F = S.sae.d_sae;
    float *ma = medie_sae(a, na, strato, k), *mb = medie_sae(b, nb, strato, k);
    if (!S.ferma) {
        Confronto *c = calloc(1, sizeof *c);
        c->strato = strato; c->mod = mod; c->na = na; c->nb = nb;
        for (int lato = 0; lato < 2; lato++) {
            c->r[lato] = malloc(sizeof(RigaC) * quante);
            char *preso = calloc(F, 1);
            for (int q = 0; q < quante; q++) {
                int best = -1; float bv = 0;
                for (int f = 0; f < F; f++) {
                    if (preso[f]) continue;
                    float d = lato == 0 ? ma[f] - mb[f] : mb[f] - ma[f];
                    if (best < 0 || d > bv) { best = f; bv = d; }
                }
                preso[best] = 1;
                c->r[lato][c->n[lato]++] = (RigaC){best, bv, ma[best], mb[best]};
            }
            free(preso);
        }
        pthread_mutex_lock(&S.mx); S.conf_nuovo = c; pthread_mutex_unlock(&S.mx);
        stato(TENUE, TR("Fatto: a sinistra le feature piu' accese in A che in B, a destra il contrario.", "Done: on the left the features that fire more in A than in B, on the right the opposite."));
    } else stato(ARANCIO, TR("Confronto fermato.", "Comparison stopped."));
    free(ma); free(mb); libera_righe(a, na); libera_righe(b, nb);
}

// --- 3. steering
static int per_float(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }
// lunghezza tipica del residuo (come lab.py: mediana, primo token escluso)
static float norma_tipica(int strato) {
    if (strato < MAX_STRATI && S.norma[strato] > 0) return S.norma[strato];
    const char *t = "Il pescatore torna al porto all'alba. The weather today is mild and the "
                    "market opens at eight. def somma(a, b): return a + b";
    int32_t tok[256]; int n = motore_tokenizza(S.m, t, tok, 256);
    float *h = motore_leggi(S.m, tok, n, strato);
    if (!h) return 1;
    int D = motore_n_embd(S.m);
    float *nn = malloc(sizeof(float) * n);
    for (int i = 1; i < n; i++) { double s = 0; for (int d = 0; d < D; d++) s += (double)h[(size_t)i * D + d] * h[(size_t)i * D + d]; nn[i - 1] = (float)sqrt(s); }
    qsort(nn, n - 1, sizeof(float), per_float);
    int m = n - 1;
    float r = m % 2 ? nn[m / 2] : nn[m / 2 - 1];   // torch.median: il valore piu' basso dei due centrali
    if (strato < MAX_STRATI) S.norma[strato] = r;
    free(nn); free(h);
    return r;
}
static float *media_residuo(char **frasi, int n, int strato) {
    int D = motore_n_embd(S.m);
    double *s = calloc(D, sizeof(double)); long tot = 0;
    for (int i = 0; i < n; i++) {
        int32_t tok[MAX_TOK]; int nt = motore_tokenizza(S.m, frasi[i], tok, MAX_TOK);
        if (nt < 2) continue;
        float *h = motore_leggi(S.m, tok, nt, strato);
        if (!h) continue;
        for (int t = 1; t < nt; t++) for (int d = 0; d < D; d++) s[d] += h[(size_t)t * D + d];
        tot += nt - 1; free(h);
    }
    float *m = malloc(sizeof(float) * D);
    for (int d = 0; d < D; d++) m[d] = (float)(s[d] / (tot ? tot : 1));
    free(s);
    return m;
}
static void su_pezzo(const char *t, void *ud) {
    int q = (int)(intptr_t)ud;
    pthread_mutex_lock(&S.mx);
    size_t a = S.gen[q] ? strlen(S.gen[q]) : 0, b = strlen(t);
    char *n = realloc(S.gen[q], a + b + 1);
    if (n) { memcpy(n + a, t, b + 1); S.gen[q] = n; }
    pthread_mutex_unlock(&S.mx);
}
// "Spegni": dove la feature e' accesa si toglie esattamente il suo contributo (valore x freccia di
// scrittura), dove e' spenta non si tocca nulla. Il primo token (pozzo dell'attenzione) resta com'e'.
typedef struct { int f, k, blocchi, prompt_tok, prompt_on, gen_tok, gen_on; const float *dir; } Spegni;
static void spegni_feature(float *h, int n, int d, int pos0, void *ud) {
    Spegni *sp = ud;
    int K = sp->k;
    int *I = malloc(sizeof(int) * n * K), *acc = malloc(sizeof(int) * n); float *V = malloc(sizeof(float) * n * K);
    sae_codifica_molti(&S.sae, h, n, K, I, V, acc);
    int primo = sp->blocchi++ == 0;
    for (int t = 0; t < n; t++) {
        if (pos0 + t == 0) continue;
        if (primo) sp->prompt_tok++; else sp->gen_tok++;
        for (int j = 0; j < K; j++) if (I[t * K + j] == sp->f && V[t * K + j] > 0) {
            float v = V[t * K + j]; float *r = h + (size_t)t * d;
            for (int i = 0; i < d; i++) r[i] -= v * sp->dir[i];
            if (primo) sp->prompt_on++; else sp->gen_on++;
            break;
        }
    }
    free(I); free(V); free(acc);
}
static void genera(void) {
    int mod = S.L.mod, strato = S.L.strato, modo = S.L.modo;
    float *v = NULL, *dir = NULL;
    if (prepara_motore(mod)) return;
    if (strato < 1) { stato(ARANCIO, TR("Lo steering si puo' fare dallo strato 1 in su.", "Steering works from layer 1 up.")); return; }
    int D = motore_n_embd(S.m);
    stato(TENUE, TR("Preparo il vettore…", "Preparing the vector…"));
    float nt = norma_tipica(strato);
    v = malloc(sizeof(float) * D);
    char cosa[600];
    if (modo != MODO_AB) {
        if (prepara_sae(mod, strato)) goto fine;
        if (S.L.feature < 0 || S.L.feature >= S.sae.d_sae) { stato(ARANCIO, TR("La feature va da 0 a %d.", "Features go from 0 to %d."), S.sae.d_sae - 1); goto fine; }
        sae_direzione(&S.sae, S.L.feature, v);
        int np; const char *e = etichetta(mod, strato, S.L.feature, &np);
        snprintf(cosa, sizeof cosa, "feature %d%s%.200s%s", S.L.feature, e ? " (" : "", e ? e : "", e ? ")" : "");
    } else {
        int na, nb; char **a = righe_di(S.L.a, &na), **b = righe_di(S.L.b, &nb);
        if (!na || !nb) { stato(ARANCIO, TR("Per la differenza A-B servono frasi in tutti e due i gruppi (scheda 2 Confronta).", "The A-B difference needs sentences in both groups (tab 2 Compare).")); libera_righe(a, na); libera_righe(b, nb); goto fine; }
        float *ma = media_residuo(a, na, strato), *mb = media_residuo(b, nb, strato);
        double n2 = 0;
        for (int d = 0; d < D; d++) { v[d] = ma[d] - mb[d]; n2 += (double)v[d] * v[d]; }
        for (int d = 0; d < D; d++) v[d] /= (float)sqrt(n2 > 0 ? n2 : 1);
        free(ma); free(mb);
        snprintf(cosa, sizeof cosa, TR("direzione A-B (%d contro %d frasi)", "A-B direction (%d vs %d sentences)"), na, nb);
        libera_righe(a, na); libera_righe(b, nb);
    }
    Spegni sp = {S.L.feature, CAT[mod].k, 0, 0, 0, 0, 0, NULL};
    if (modo == MODO_SPEGNI) { dir = malloc(sizeof(float) * D); memcpy(dir, v, sizeof(float) * D); sp.dir = dir; }
    for (int d = 0; d < D; d++) v[d] *= S.L.forza * nt;
    stato(TENUE, TR("Genero l'originale…", "Generating the original…"));
    double t0 = pt_adesso();
    int n0 = motore_genera(S.m, S.L.testo, strato, NULL, S.L.ntok, S.L.temp, S.L.seme, 1.15f, su_pezzo, (void *)(intptr_t)0, &S.ferma);
    double t1 = pt_adesso();
    if (!S.ferma) {
        if (modo == MODO_SPEGNI) {
            stato(TENUE, TR("Genero con la feature spenta…", "Generating with the feature switched off…"));
            motore_modifica(S.m, strato, spegni_feature, &sp);
            motore_genera(S.m, S.L.testo, strato, NULL, S.L.ntok, S.L.temp, S.L.seme, 1.15f, su_pezzo, (void *)(intptr_t)1, &S.ferma);
            motore_modifica(S.m, strato, NULL, NULL);
        } else {
            stato(TENUE, TR("Genero con lo steering…", "Generating with steering…"));
            motore_genera(S.m, S.L.testo, strato, v, S.L.ntok, S.L.temp, S.L.seme, 1.15f, su_pezzo, (void *)(intptr_t)1, &S.ferma);
        }
    }
    char info[800], f1[32], f2[32];
    snprintf(f1, sizeof f1, "%+.2f", S.L.forza); virgola(f1);
    snprintf(f2, sizeof f2, "%.1f", n0 > 0 ? n0 / (t1 - t0) : 0.0); virgola(f2);
    if (modo == MODO_SPEGNI)
        snprintf(info, sizeof info, TR("strato %d \xC2\xB7 %s spenta \xC2\xB7 era accesa su %d di %d token del prompt e su %d di %d token scritti%s \xC2\xB7 %s token al secondo",
                                       "layer %d \xC2\xB7 %s switched off \xC2\xB7 it fired on %d of %d prompt tokens and %d of %d written tokens%s \xC2\xB7 %s tokens per second"),
                 strato, cosa, sp.prompt_on, sp.prompt_tok, sp.gen_on, sp.gen_tok,
                 sp.prompt_on + sp.gen_on ? "" : TR(" (mai accesa: il testo non puo' cambiare)", " (never fired: the text cannot change)"), f2);
    else snprintf(info, sizeof info, TR("strato %d \xC2\xB7 %s \xC2\xB7 forza %s (= %.0f su una lunghezza tipica di %.0f) \xC2\xB7 %s token al secondo",
                                       "layer %d \xC2\xB7 %s \xC2\xB7 strength %s (= %.0f on a typical length of %.0f) \xC2\xB7 %s tokens per second"),
                  strato, cosa, f1, fabsf(S.L.forza) * nt, nt, f2);
    pthread_mutex_lock(&S.mx); snprintf(S.gen_info, sizeof S.gen_info, "%s", info); pthread_mutex_unlock(&S.mx);
    if (S.ferma) stato(ARANCIO, TR("Generazione fermata.", "Generation stopped."));
    else stato(VERDE, modo == MODO_SPEGNI ? TR("Fatto: a sinistra il modello com'e', a destra con la feature spenta.", "Done: on the left the model as it is, on the right with the feature switched off.")
                                          : TR("Fatto: a sinistra il modello com'e', a destra con lo steering.", "Done: on the left the model as it is, on the right with steering."));
fine:
    free(v); free(dir);
}

// --- 4. indice degli esempi
static int prog_web(int fatti, int totale, const char *fonte, void *ud) {
    (void)ud;
    S.avanzamento = totale ? (double)fatti / totale : 0;
    stato(TENUE, TR("Scarico il testo dal web \xC2\xB7 %s \xC2\xB7 %d/%d", "Downloading the text from the web \xC2\xB7 %s \xC2\xB7 %d/%d"), fonte, fatti, totale);
    return S.ferma;
}
static int prepara_web(void) {
    char file[P], fonti[P], err[512] = "";
    percorso_corpus("web", file, sizeof file); percorso_corpus("web.fonti", fonti, sizeof fonti);
    if (pt_esiste(file) && pt_esiste(fonti)) return 0;
    pt_crea_cartella(S.dir_corpus);
    S.avanzamento = 0; S.barra = 1;
    int r = corpus_scarica_web(file, fonti, prog_web, NULL, err, sizeof err);
    S.barra = 0;
    if (r == 1) { stato(ARANCIO, TR("Download del testo annullato.", "Text download cancelled.")); return -1; }
    if (r) { stato(ROSA, TR("Download del testo non riuscito: %s", "Text download failed: %s"), err); return -1; }
    return 0;
}
static void scarica_web(void) {
    if (prepara_web()) return;
    pthread_mutex_lock(&S.mx); S.web_pronto = 1; pthread_mutex_unlock(&S.mx);
    stato(VERDE, TR("Testo dal web pronto. Premi i per costruire l'indice.", "Text from the web ready. Press i to build the index."));
}
static void costruisci_indice(void) {
    int mod = S.L.mod, strato = S.L.strato;
    const char *corpus = S.L.corpus;
    if (prepara_motore(mod) || prepara_sae(mod, strato)) return;
    if (!strcmp(corpus, "web") && prepara_web()) return;
    char file[P]; percorso_corpus(corpus, file, sizeof file);
    char *c = leggi_file(file, NULL);
    if (!c) { stato(ROSA, TR("Manca il corpus: %s", "Corpus missing: %s"), file); return; }
    int n; char **frasi = *corpus ? corpus_pezzi(c, &n) : righe_di(c, &n);
    free(c);
    if (!n) { stato(ROSA, TR("Il corpus e' vuoto.", "The corpus is empty.")); free(frasi); return; }
    Indice *ix = indice_nuovo(S.sae.d_sae, n, frasi);
    int k = CAT[mod].k, d = S.sae.d_model;
    // ogni testo passa da solo nel modello; lo SAE lavora a lotti di MAX_TOK token di testi diversi
    float *H = malloc(sizeof(float) * MAX_TOK * d), *V = malloc(sizeof(float) * MAX_TOK * k);
    int *I = malloc(sizeof(int) * MAX_TOK * k), fr[MAX_TOK], po[MAX_TOK], nl = 0;
    if (!H || !V || !I) { stato(ROSA, TR("Memoria insufficiente per l'indice.", "Not enough memory for the index.")); goto fine; }
    double t0 = pt_adesso();
    S.avanzamento = 0; S.barra = 1;
    for (int s = 0; s < n && !S.ferma; s++) {
        int32_t tok[MAX_TOK]; int nt = motore_tokenizza(S.m, frasi[s], tok, MAX_TOK);
        if (nt < 2) continue;
        float *h = motore_leggi(S.m, tok, nt, strato);
        if (!h) { stato(ROSA, TR("Errore del modello sul testo %d. Indice non salvato.", "Model error on text %d. Index not saved."), s + 1); goto fine; }
        for (int t = 1; t < nt; t++) {
            memcpy(H + (size_t)nl * d, h + (size_t)t * d, sizeof(float) * d);
            fr[nl] = s; po[nl++] = t;
            if (nl == MAX_TOK) {
                sae_codifica_molti(&S.sae, H, nl, k, I, V, NULL);
                for (int i = 0; i < nl; i++) indice_aggiungi(ix, fr[i], po[i], k, I + i * k, V + i * k);
                ix->n_token += nl; nl = 0;
            }
        }
        free(h);
        double e = pt_adesso() - t0;
        S.avanzamento = (double)(s + 1) / n;
        stato(TENUE, TR("Indice dello strato %d \xC2\xB7 testo %d di %d \xC2\xB7 mancano circa %.0f s", "Index for layer %d \xC2\xB7 text %d of %d \xC2\xB7 about %.0f s left"), strato, s + 1, n, e / (s + 1) * (n - s - 1));
    }
    if (nl && !S.ferma) {
        sae_codifica_molti(&S.sae, H, nl, k, I, V, NULL);
        for (int i = 0; i < nl; i++) indice_aggiungi(ix, fr[i], po[i], k, I + i * k, V + i * k);
        ix->n_token += nl;
    }
    if (S.ferma) { stato(ARANCIO, TR("Indice fermato: non salvato.", "Index stopped: not saved.")); goto fine; }
    if (!ix->n_token) { stato(ROSA, TR("Servono testi con almeno due token.", "Texts need at least two tokens.")); goto fine; }
    pt_crea_cartella(S.dir_indici);
    char pi[P]; percorso_indice(mod, strato, corpus, pi, sizeof pi);
    if (indice_salva(ix, pi)) { stato(ROSA, TR("Impossibile salvare l'indice in %s", "Could not save the index in %s"), pi); goto fine; }
    char t[32]; snprintf(t, sizeof t, "%.0f", pt_adesso() - t0);
    stato(VERDE, TR("Indice pronto in %s s: %d testi, %lld token.", "Index ready in %s s: %d texts, %lld tokens."), t, ix->n_frasi, (long long)ix->n_token);
    pthread_mutex_lock(&S.mx);
    S.ix_nuovo = ix; S.ixn_mod = mod; S.ixn_strato = strato; snprintf(S.ixn_corpus, sizeof S.ixn_corpus, "%s", corpus);
    pthread_mutex_unlock(&S.mx);
    ix = NULL;
fine:
    free(H); free(V); free(I); indice_libera(ix);
}

// --- nome proposto da un piccolo modello che sa conversare (gli esempi li prepara la finestra in S.L.testo)
static int prog_impronta(uint64_t fatto, uint64_t tot, void *ud) {
    (void)ud; S.avanzamento = tot ? (double)fatto / tot : 0;
    stato(TENUE, TR("Controllo che il file sia integro (impronta SHA-256)…", "Checking the file is intact (SHA-256 hash)…"));
    return S.ferma;
}
static void proponi_nome(void) {
    char p[P], err[512];
    snprintf(p, sizeof p, "%s/%s", S.dir_modelli, NOMI_FILE);
    if (!S.nominatore && !pt_esiste(p)) {
        stato(TENUE, TR("Scarico il modello che propone i nomi (Qwen3-4B-Instruct)…", "Downloading the model that suggests names (Qwen3-4B-Instruct)…"));
        S.avanzamento = 0; S.barra = 1;
        int r = scarica_file(NOMI_URL, p, prog_barra, NULL, err, sizeof err);
        if (r == 1) { stato(ARANCIO, TR("Download fermato. Premi n per riprenderlo da dove era.", "Download stopped. Press n to resume it.")); return; }
        if (r) { stato(ROSA, TR("Download del modello non riuscito: %s", "Model download failed: %s"), err); return; }
        char h[65];
        if (impronta_sha256(p, h, prog_impronta, NULL) || strcmp(h, NOMI_SHA)) {
            if (!S.ferma) { pt_cancella(p); stato(ROSA, TR("Il file scaricato non e' identico a quello pubblicato (impronta diversa): l'ho cancellato. Riprova.", "The downloaded file is not identical to the published one (different hash): I deleted it. Try again.")); }
            return;
        }
        S.barra = 0;
    }
    if (!S.nominatore) {
        stato(TENUE, TR("Carico il modello che propone i nomi (Qwen3-4B-Instruct)…", "Loading the model that suggests names (Qwen3-4B-Instruct)…"));
        S.avanzamento = 0; S.barra = 1;
        motore_avanzamento(su_avanza, NULL);
        S.nominatore = motore_apri(p, err, sizeof err);
        motore_avanzamento(NULL, NULL);
        S.barra = 0;
        if (!S.nominatore) { stato(ROSA, "%s", err); return; }
    }
    const char *istr = TR(
        "Studio l'interno di un modello linguistico. Una sua 'feature' (un concetto che il modello usa) "
        "si accende sulle parole indicate qui sotto. Per ogni esempio c'è la parola (o il pezzo di parola) dove si accende "
        "e il contesto, dove la stessa parola è tra ⟦ e ⟧ (questi segni NON fanno parte del testo). "
        "Capisci cosa hanno in comune le parole accese, tenendo conto del contesto: un significato, un ruolo nella frase, "
        "o un fatto di forma (punteggiatura, codice, pezzi di parola). Ragiona in due o tre frasi, poi scrivi "
        "l'ultima riga così: NOME: <nome breve in italiano, da 3 a 10 parole>\n\n",
        "I study the inside of a language model. One of its 'features' (a concept the model uses) "
        "fires on the words shown below. For each example there is the word (or piece of word) where it fires "
        "and its context, where the same word is between ⟦ and ⟧ (these marks are NOT part of the text). "
        "Work out what the active words have in common, taking the context into account: a meaning, a role in the sentence, "
        "or a matter of form (punctuation, code, pieces of words). Reason in two or three sentences, then write "
        "the last line like this: NAME: <short name in English, 3 to 10 words>\n\n");
    char *domanda = malloc(strlen(istr) + strlen(S.L.testo) + 1); strcpy(domanda, istr); strcat(domanda, S.L.testo);
    stato(TENUE, TR("Il modello sta leggendo gli esempi della feature %d…", "The model is reading the examples of feature %d…"), S.L.f);
    char risposta[4096];
    int r = motore_chat(S.nominatore, domanda, 400, risposta, sizeof risposta, &S.ferma);
    free(domanda);
    if (S.ferma) { stato(ARANCIO, TR("Fermato.", "Stopped.")); return; }
    if (r < 0) { stato(ROSA, TR("Il modello che propone i nomi non ha risposto.", "The model that suggests names did not answer.")); return; }
    // l'ultima riga "NOME:" (o NAME:), altrimenti l'ultima riga non vuota
    char *nome = NULL;
    for (char *c = risposta; (c = strstr(c, TR("NOME:", "NAME:"))); c += 5) nome = c + 5;
    if (!nome) { nome = risposta; for (char *c = risposta; *c; c++) if (*c == '\n' && c[1] && c[1] != '\n') nome = c + 1; }
    while (*nome == ' ' || *nome == '*' || *nome == '"') nome++;
    char *fine = strchr(nome, '\n'); if (fine) *fine = 0;
    for (int l = (int)strlen(nome); l > 0 && strchr(" *\".", nome[l - 1]); l--) nome[l - 1] = 0;
    pthread_mutex_lock(&S.mx); free(S.nome_nuovo); S.nome_nuovo = strdup(nome); S.nome_f = S.L.f; pthread_mutex_unlock(&S.mx);
    stato(VERDE, TR("Nome proposto: controllalo, correggilo se serve, Invio lo salva.", "Suggested name: check it, fix it if needed, Enter saves it."));
}

static void *lavoratore(void *p) {
    (void)p;
    switch (S.lavoro) {
    case LAV_ANALIZZA: analizza(); break;
    case LAV_SCARICA_SAE: scarica_sae(); break;
    case LAV_CARICA: prepara_motore(S.L.mod); break;
    case LAV_CONFRONTA: confronta(); break;
    case LAV_GENERA: genera(); break;
    case LAV_INDICE: costruisci_indice(); break;
    case LAV_WEB: scarica_web(); break;
    case LAV_NOME: proponi_nome(); break;
    }
    free(S.L.testo); free(S.L.a); free(S.L.b); S.L.testo = S.L.a = S.L.b = NULL;
    S.barra = 0;
    S.occupato = 0;
    return NULL;
}
static int libero(void) {
    if (S.occupato) { stato(ARANCIO, TR("Aspetta: sto ancora lavorando (Ctrl+X ferma).", "Wait: still working (Ctrl+X stops).")); return 0; }
    return 1;
}
// chi chiama ha gia' controllato libero() e riempito S.L
static void avvia(int lavoro) {
    S.lavoro = lavoro; S.L.mod = S.mod; S.L.strato = S.strato; S.ferma = 0;
    S.occupato = 1;
    if (pthread_create(&S.th, NULL, lavoratore, NULL)) {
        S.occupato = 0;
        free(S.L.testo); free(S.L.a); free(S.L.b); S.L.testo = S.L.a = S.L.b = NULL;
        return;
    }
    pthread_detach(S.th);
}

// ------------------------------------------------------------------ caselle di testo
static int utf8_prec(const char *s, int i) { while (i > 0) { i--; if (((unsigned char)s[i] >> 6) != 2) break; } return i; }
static int utf8_succ(const char *s, int i) { if (!s[i]) return i; i++; while (s[i] && ((unsigned char)s[i] >> 6) == 2) i++; return i; }
static int inizio_riga(const char *s, int i) { while (i > 0 && s[i - 1] != '\n') i--; return i; }
static int fine_riga(const char *s, int i) { while (s[i] && s[i] != '\n') i++; return i; }
static int colonna(const char *s, int a, int b) { int c = 0; while (a < b) { a = utf8_succ(s, a); c++; } return c; }
static int avanza_col(const char *s, int a, int col) { int e = fine_riga(s, a); while (col-- > 0 && a < e) a = utf8_succ(s, a); return a; }

static void campo_metti(Campo *c, const char *t) { snprintf(c->t, sizeof c->t, "%s", t); c->cur = (int)strlen(c->t); c->vs = 0; }
static void campo_ins(Campo *c, const char *u, int n) {
    int l = (int)strlen(c->t);
    if (l + n >= (int)sizeof c->t - 1) return;
    memmove(c->t + c->cur + n, c->t + c->cur, l - c->cur + 1);
    memcpy(c->t + c->cur, u, n); c->cur += n;
}
static void campo_canc(Campo *c) {
    if (!c->cur) return;
    int i = utf8_prec(c->t, c->cur);
    memmove(c->t + i, c->t + c->cur, strlen(c->t) - c->cur + 1); c->cur = i;
}
static double campo_num(const Campo *c, double def) {
    char b[64]; snprintf(b, sizeof b, "%s", c->t);
    for (char *p = b; *p; p++) if (*p == ',') *p = '.';
    char *e; double v = strtod(b, &e);
    return e == b ? def : v;
}
// 1 = tasto usato dalla casella
static int campo_tasto(Campo *c, struct tb_event *e) {
    if (e->key == TB_KEY_BACKSPACE || e->key == TB_KEY_BACKSPACE2) { campo_canc(c); return 1; }
    if (e->key == TB_KEY_DELETE) { if (c->t[c->cur]) { c->cur = utf8_succ(c->t, c->cur); campo_canc(c); } return 1; }
    if (e->key == TB_KEY_ARROW_LEFT) { c->cur = utf8_prec(c->t, c->cur); return 1; }
    if (e->key == TB_KEY_ARROW_RIGHT) { c->cur = utf8_succ(c->t, c->cur); return 1; }
    if (e->key == TB_KEY_HOME || e->key == TB_KEY_CTRL_A) { c->cur = c->multi ? inizio_riga(c->t, c->cur) : 0; return 1; }
    if (e->key == TB_KEY_END || e->key == TB_KEY_CTRL_E) { c->cur = c->multi ? fine_riga(c->t, c->cur) : (int)strlen(c->t); return 1; }
    if (e->key == TB_KEY_CTRL_U) { c->t[0] = 0; c->cur = 0; c->vs = 0; return 1; }
    if (c->multi && (e->key == TB_KEY_ARROW_UP || e->key == TB_KEY_ARROW_DOWN)) {
        int a = inizio_riga(c->t, c->cur), col = colonna(c->t, a, c->cur);
        if (e->key == TB_KEY_ARROW_UP) { if (a > 0) c->cur = avanza_col(c->t, inizio_riga(c->t, a - 1), col); }
        else { int f = fine_riga(c->t, c->cur); if (c->t[f]) c->cur = avanza_col(c->t, f + 1, col); }
        return 1;
    }
    if (c->multi && (e->key == TB_KEY_ENTER || e->key == TB_KEY_CTRL_J)) { campo_ins(c, "\n", 1); return 1; }
    uint32_t ch = e->ch ? e->ch : e->key == TB_KEY_SPACE ? ' ' : 0;
    if (ch && !(e->mod & TB_MOD_ALT)) {
        // nelle caselle dei numeri le lettere restano comandi (i, n, s, q…)
        if (c->num == 1 && !(ch >= '0' && ch <= '9')) return 0;
        if (c->num == 2 && !((ch >= '0' && ch <= '9') || ch == '-' || ch == ',' || ch == '.')) return 0;
        char u[8]; int n = tb_utf8_unicode_to_char(u, ch);
        campo_ins(c, u, n); return 1;
    }
    return 0;
}

// ------------------------------------------------------------------ disegno: utilita'
static int larghezza(const char *s) {
    int w = 0; uint32_t c;
    while (*s) { int n = tb_utf8_char_to_unicode(&c, s); if (n <= 0) break; int x = tb_wcwidth(c); w += x > 0 ? x : 0; s += n; }
    return w;
}
// scrive fino a maxw colonne; restituisce le colonne usate
static int scrivi(int x, int y, int maxw, uintattr_t fg, uintattr_t bg, const char *s) {
    int w = 0; uint32_t c;
    while (*s && w < maxw) {
        int n = tb_utf8_char_to_unicode(&c, s); if (n <= 0) break;
        int cw = tb_wcwidth(c); if (cw < 0 || c == '\n' || c == '\t') { c = c == '\n' ? 0x21B5 : '?'; cw = 1; }
        if (w + cw > maxw) break;
        if (cw > 0) { tb_set_cell(x + w, y, c, fg, bg); if (cw == 2) tb_set_cell(x + w + 1, y, 0, fg, bg); }
        w += cw; s += n;
    }
    return w;
}
static int scrivif(int x, int y, int maxw, uintattr_t fg, uintattr_t bg, const char *fmt, ...) {
    char b[1024]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    return scrivi(x, y, maxw, fg, bg, b);
}
static void riempi(int x, int y, int w, uintattr_t bg) { for (int i = 0; i < w; i++) tb_set_cell(x + i, y, ' ', 0, bg); }
static void zona(int x, int y, int w, int h, int fuoco, int val) {
    if (S.n_zone < MAX_ZONE) S.zone[S.n_zone++] = (Zona){x, y, w, h, fuoco, val};
}

// riquadro con gli angoli arrotondati e il titolo nel bordo, come btop
static void riquadro(int x, int y, int w, int h, uint32_t col, const char *titolo, const char *destra) {
    if (w < 4 || h < 2) return;
    tb_set_cell(x, y, 0x256D, col, 0); tb_set_cell(x + w - 1, y, 0x256E, col, 0);
    tb_set_cell(x, y + h - 1, 0x2570, col, 0); tb_set_cell(x + w - 1, y + h - 1, 0x256F, col, 0);
    for (int i = 1; i < w - 1; i++) { tb_set_cell(x + i, y, 0x2500, col, 0); tb_set_cell(x + i, y + h - 1, 0x2500, col, 0); }
    for (int j = 1; j < h - 1; j++) { tb_set_cell(x, y + j, 0x2502, col, 0); tb_set_cell(x + w - 1, y + j, 0x2502, col, 0); }
    int lt = 0;
    if (titolo && *titolo) {
        tb_set_cell(x + 2, y, 0x2524, col, 0);
        lt = scrivi(x + 3, y, w - 8, col | TB_BOLD, 0, titolo);
        tb_set_cell(x + 3 + lt, y, 0x251C, col, 0);
        lt += 3;
    }
    if (destra && *destra) {
        int l = larghezza(destra), spazio = w - 6 - lt;
        if (l > spazio) l = spazio;
        if (l < 4) return;
        int xd = x + w - 3 - l;
        tb_set_cell(xd - 1, y, 0x2524, col, 0);
        scrivi(xd, y, l, TENUE, 0, destra);
        tb_set_cell(xd + l, y, 0x251C, col, 0);
    }
}
// barra come i misuratori di btop: quadratini, dal colore scuro a quello pieno
static void barra(int x, int y, int w, double t, uint32_t col, uintattr_t bg) {
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    int pieni = (int)(t * w + 0.5);
    if (t > 0 && pieni == 0) pieni = 1;
    for (int i = 0; i < w; i++)
        tb_set_cell(x + i, y, 0x25A0, i < pieni ? mescola(mescola(col, 0x18101a, 0.55), col, w > 1 ? i / (double)(w - 1) : 1) : 0x34344a, bg);
}
// casella di una riga: il testo scorre e il cursore resta visibile
static void disegna_campo(int x, int y, int w, Campo *c, int foc, uintattr_t bg, const char *vuoto) {
    if (w < 3) return;
    riempi(x, y, w, bg);
    int spazio = w - 2;
    int cw; { char k = c->t[c->cur]; c->t[c->cur] = 0; cw = larghezza(c->t); c->t[c->cur] = k; }
    int salta = foc && cw > spazio - 1 ? cw - spazio + 1 : 0;   // scorre solo mentre si scrive
    const char *s = c->t; int sk = 0; uint32_t ch;
    while (*s && sk < salta) { int n = tb_utf8_char_to_unicode(&ch, s); if (n <= 0) break; sk += tb_wcwidth(ch); s += n; }
    if (!c->t[0] && vuoto) scrivi(x + 1, y, spazio, TENUE, bg, vuoto);
    else scrivi(x + 1, y, spazio, TESTO, bg, s);
    if (foc) tb_set_cursor(x + 1 + cw - sk, y);
}
// casella "etichetta [valore]" in una riga; restituisce dove finisce
static int campo_in_riga(int x, int y, const char *nome, int w, Campo *c, int foc, int fuoco, uint32_t col) {
    int l = scrivi(x, y, 40, foc ? col | TB_BOLD : TENUE, 0, nome);
    disegna_campo(x + l + 1, y, w, c, foc, foc ? 0x3a2a40 : FONDO_T, NULL);
    zona(x, y, l + 1 + w, 1, fuoco, -1);
    return x + l + 1 + w + 3;
}
// casella di piu' righe (i gruppi di Confronta)
static void disegna_campo_multi(int x, int y, int w, int h, Campo *c, int foc, const char *vuoto) {
    int cl = 0; for (int i = 0; i < c->cur; i++) if (c->t[i] == '\n') cl++;
    if (cl < c->vs) c->vs = cl;
    if (cl >= c->vs + h) c->vs = cl - h + 1;
    if (!c->t[0] && vuoto) scrivi(x, y, w, TENUE, 0, vuoto);
    const char *s = c->t; int li = 0;
    for (;;) {
        const char *e = strchr(s, '\n'); int len = e ? (int)(e - s) : (int)strlen(s);
        if (li >= c->vs && li < c->vs + h) {
            char riga[4096]; memcpy(riga, s, len); riga[len] = 0;
            int yy = y + li - c->vs;
            if (li == cl && foc) {
                int curb = c->cur - (int)(s - c->t);
                char k = riga[curb]; riga[curb] = 0; int cw = larghezza(riga); riga[curb] = k;
                int salta = cw > w - 1 ? cw - w + 1 : 0, sk = 0; const char *q = riga; uint32_t ch;
                while (*q && sk < salta) { int n = tb_utf8_char_to_unicode(&ch, q); if (n <= 0) break; sk += tb_wcwidth(ch); q += n; }
                scrivi(x, yy, w, TESTO, 0, q);
                tb_set_cursor(x + cw - sk, yy);
            } else scrivi(x, yy, w, TESTO, 0, riga);
        }
        if (!e) break;
        s = e + 1; li++;
    }
}
// testo che va a capo tra le parole; se non ci sta si vede la fine (la generazione scorre)
static void testo_a_capo(int x, int y, int w, int h, const char *t, uint32_t col, int primi_byte, uint32_t col_primi) {
    if (w < 2 || h < 1 || !t) return;
    int righe = 0;
    for (int pass = 0; pass < 2; pass++) {
        int salta = pass ? (righe > h ? righe - h : 0) : 0, r = 0;
        const char *s = t;
        while (*s) {
            // una riga: fino a w colonne, a capo all'ultimo spazio
            const char *q = s, *spazio = NULL; int cw = 0; uint32_t ch;
            while (*q && *q != '\n') {
                int n = tb_utf8_char_to_unicode(&ch, q); if (n <= 0) n = 1;
                int c = tb_wcwidth(ch); if (c < 0) c = 1;
                if (cw + c > w) break;
                if (*q == ' ') spazio = q;
                cw += c; q += n;
            }
            const char *fine = q;
            if (*q && *q != '\n' && spazio && spazio > s) fine = spazio + 1;
            if (fine == s && *s && *s != '\n') fine = s + 1;   // sempre avanti di almeno un byte
            if (pass && r >= salta && r - salta < h) {
                int xx = x;
                for (const char *p = s; p < fine; ) {
                    int n = tb_utf8_char_to_unicode(&ch, p); if (n <= 0) { n = 1; ch = '?'; }
                    int c = tb_wcwidth(ch); if (c < 0) { ch = '?'; c = 1; }
                    if (c > 0 && xx + c <= x + w) tb_set_cell(xx, y + r - salta, ch, (p - t) < primi_byte ? col_primi : col, 0);
                    xx += c; p += n;
                }
            }
            r++;
            s = fine;
            if (*s == '\n') { s++; if (!*s) r++; }
        }
        righe = r;
    }
}

// ------------------------------------------------------------------ scheda 1: cosa si accende
static float valore(const Analisi *an, int t, int f) {
    for (int j = 0; j < an->k; j++) if (an->idx[t * an->k + j] == f) return an->val[t * an->k + j];
    return 0;
}
static void disegna_testata(int W) {
    riempi(0, 0, W, 0x1b1b29);
    scrivi(1, 0, 8, ROSA | TB_BOLD, 0x1b1b29, "\xE2\x97\x89 Sonda");
    char b[300];
    snprintf(b, sizeof b, "%s \xC2\xB7 %s %d%s \xC2\xB7 CPU %s", CAT[S.mod].nome, TR("strato", "layer"), S.strato,
             CAT[S.mod].np_modello && S.strato == CAT[S.mod].np_strato ? TR(" (con i nomi)", " (with names)") : "", sae_cicli());
    int l = 11 + scrivi(11, 0, W - 12, TESTO, 0x1b1b29, b);
    int caricato = S.m && S.mod_caricato == S.mod;
    if (W - l > 20) {
        l += 1 + scrivi(l + 1, 0, 2, TENUE, 0x1b1b29, "\xC2\xB7");
        scrivi(l + 1, 0, W - l - 2, caricato ? VERDE : TENUE, 0x1b1b29, caricato ? TR("in memoria", "in memory") : TR("non caricato", "not loaded"));
    }
    static const char *it[4] = {"Cosa si accende", "Confronta", "Steering", "Esplora feature"};
    static const char *en[4] = {"What lights up", "Compare", "Steering", "Explore features"};
    int x = 1; S.tab_y = 1;
    for (int i = 0; i < 4; i++) {
        char t[64]; snprintf(t, sizeof t, " %d %s ", i + 1, pt_inglese ? en[i] : it[i]);
        int lt = larghezza(t);
        S.tab_x[i] = x;
        if (i == S.tab) scrivi(x, 1, lt, 0x10101a | TB_BOLD, COL_SCHEDA[i], t);
        else scrivi(x, 1, lt, mescola(COL_SCHEDA[i], 0x1b1b29, 0.35), 0, t);
        x += lt + 1;
    }
    S.tab_x[4] = x;
    for (int i = 0; i < W; i++) tb_set_cell(i, 2, 0x2594, COL_SCHEDA[S.tab], 0);   // ▔ del colore della scheda aperta
}

// quante righe servono ai token con questa larghezza (stessa regola di disegna_token)
static int righe_token(int w) {
    const Analisi *an = S.an;
    if (!an) return 1;
    int cx = 2, r = 1;
    for (int t = 0; t < an->n; t++) {
        const char *p = an->pezzi[t]; if (p[0] == ' ' && p[1]) p++;
        int tw = larghezza(p) + 2; if (tw > w - 4) tw = w - 4;
        if (cx + tw > w - 2) { cx = 2; r++; }
        cx += tw + 1;
    }
    return r;
}

// la mappa: ogni token col fondo rosa tanto piu' acceso quanto piu' vale la feature scelta
static void disegna_token(int x, int y, int w, int h) {
    const Analisi *an = S.an;
    int foc = S.fuoco[0] == 1;
    char destra[200] = "";
    if (an) {
        snprintf(destra, sizeof destra, TR("%d token \xC2\xB7 modello %.2f s \xC2\xB7 SAE %.2f s", "%d tokens \xC2\xB7 model %.2f s \xC2\xB7 SAE %.2f s"), an->n, an->s_modello, an->s_sae);
        virgola(destra);
    }
    riquadro(x, y, w, h, foc ? ROSA : BORDO, TR("token", "tokens"), destra);
    if (!an) {
        scrivi(x + 2, y + 2, w - 4, TENUE, 0, TR("Qui compaiono i token della frase, colorati secondo la feature.", "The sentence's tokens show up here, tinted by the feature."));
        return;
    }
    float mx = 0;
    for (int t = 1; t < an->n; t++) { float v = valore(an, t, S.sel_f); if (v > mx) mx = v; }
    int np; const char *e = etichetta(an->mod, an->strato, S.sel_f, &np);
    char riga[600];
    snprintf(riga, sizeof riga, TR("rosa = feature %d", "pink = feature %d"), S.sel_f);
    int l = scrivi(x + 2, y + 1, w - 4, TENUE, 0, riga);
    if (e) { l += scrivi(x + 2 + l, y + 1, w - 4 - l, TENUE, 0, " \xC2\xB7 "); if (np) l += scrivi(x + 2 + l, y + 1, w - 4 - l, 0x10101a, NP_COL, "NP"), l += scrivi(x + 2 + l, y + 1, w - 4 - l, 0, 0, " ");
             scrivi(x + 2 + l, y + 1, w - 4 - l - 24, np ? NP_COL : TESTO, 0, e); }
    char mo[80]; snprintf(mo, sizeof mo, TR("materia oscura %.1f%%", "dark matter %.1f%%"), an->materia_oscura * 100); virgola(mo);
    int lm = larghezza(mo); scrivi(x + w - 3 - lm, y + 1, lm, ARANCIO, 0, mo);
    int cx = x + 2, cy = y + 3, maxx = x + w - 2;
    for (int t = 0; t < an->n && cy < y + h - 1; t++) {
        const char *p = an->pezzi[t];
        if (p[0] == ' ' && p[1]) p++;               // lo spazio iniziale lo fa lo stacco tra i token
        int tw = larghezza(p) + 2;
        if (tw > maxx - x - 2) tw = maxx - x - 2;
        if (cx + tw > maxx) { cx = x + 2; cy += 2; if (cy >= y + h - 1) break; }
        float v = t == 0 ? 0 : valore(an, t, S.sel_f);
        double q = mx > 0 ? v / mx : 0;
        uint32_t bg = t == 0 ? 0x1f1f2c : v > 0 ? mescola(0x4a2236, ROSA, 0.25 + 0.75 * q) : FONDO_T;
        uint32_t fg = t == 0 ? 0x55556a : q > 0.55 ? 0xffffff | TB_BOLD : v > 0 ? 0xf3dce5 : 0xb9b9cc;
        int sel = t == S.sel_tok;
        riempi(cx, cy, tw, bg);
        scrivi(cx + 1, cy, tw - 2, fg | (sel ? TB_UNDERLINE : 0), bg, p);
        if (sel) for (int i = 0; i < tw; i++) tb_set_cell(cx + i, cy + 1, 0x2580, foc ? 0xffffff : TENUE, 0);   // ▀ sotto il token scelto
        zona(cx, cy, tw, 1, 1, t);
        cx += tw + 1;
    }
}

static void disegna_feature(int x, int y, int w, int h) {
    const Analisi *an = S.an;
    int foc = S.fuoco[0] == 2;
    char destra[80] = "";
    if (an) snprintf(destra, sizeof destra, TR("%d attive", "%d active"), an->n_righe);
    riquadro(x, y, w, h, foc ? ROSA : BORDO, TR("feature della frase", "features of the sentence"), destra);
    if (!an) return;
    int bw = w >= 90 ? 16 : 10;
    int cf = x + 2, cb = cf + 8, cv = cb + bw + 1, ct = cv + 8, ca = ct + 13, ce = ca + 7;
    scrivi(cf, y + 1, 7, TENUE, 0, "feature"); scrivi(cb, y + 1, bw, TENUE, 0, TR("picco", "peak"));
    scrivi(ct, y + 1, 12, TENUE, 0, TR("sul token", "on token")); scrivi(ca, y + 1, 6, TENUE, 0, TR("accesi", "lit"));
    scrivi(ce, y + 1, x + w - 2 - ce, TENUE, 0, TR("etichetta", "label"));
    S.righe_vis = h - 3;
    if (S.sel_riga < S.scroll) S.scroll = S.sel_riga;
    if (S.sel_riga >= S.scroll + S.righe_vis) S.scroll = S.sel_riga - S.righe_vis + 1;
    float mx = an->n_righe ? an->righe[0].picco : 1;
    for (int i = 0; i < S.righe_vis && S.scroll + i < an->n_righe; i++) {
        const RigaF *r = &an->righe[S.scroll + i];
        int yy = y + 2 + i, sel = S.scroll + i == S.sel_riga;
        uint32_t bg = sel ? (foc ? 0x3a2030 : 0x2a2a3a) : 0;
        if (sel) riempi(x + 1, yy, w - 2, bg);
        scrivif(cf, yy, 6, sel ? 0xffffff | TB_BOLD : TESTO, bg, "%d", r->f);
        barra(cb, yy, bw, r->picco / mx, ROSA, bg);
        char v[16]; snprintf(v, sizeof v, "%6.2f", r->picco); virgola(v);
        scrivi(cv, yy, 6, TESTO, bg, v);
        const char *p = an->pezzi[r->pos]; if (p[0] == ' ' && p[1]) p++;
        scrivi(ct, yy, 12, 0xf3a5c0, bg, p);
        scrivif(ca, yy, 6, TENUE, bg, "%4d", r->conta);
        int np; const char *e = etichetta(an->mod, an->strato, r->f, &np);
        if (e) {
            int l = 0;
            if (np) { l = scrivi(ce, yy, 2, 0x10101a, NP_COL, "NP"); l += scrivi(ce + l, yy, 1, 0, bg, " "); }
            scrivi(ce + l, yy, x + w - 2 - ce - l, np ? NP_COL : 0xffffff, bg, e);
        }
        zona(x + 1, yy, w - 2, 1, 2, S.scroll + i);
    }
    if (an->n_righe > S.righe_vis && S.righe_vis > 2) {
        int pos = (int)((double)S.scroll / (an->n_righe - S.righe_vis) * (S.righe_vis - 1));
        for (int i = 0; i < S.righe_vis; i++) tb_set_cell(x + w - 1, y + 2 + i, i == pos ? 0x2588 : 0x2502, i == pos ? ROSA : BORDO, 0);
    }
}

// a destra: tutte le feature del token scelto, e sotto l'andamento della feature scelta su tutti i token
static void disegna_dettaglio(int x, int y, int w, int h) {
    const Analisi *an = S.an;
    char titolo[160] = "";
    if (an && S.sel_tok >= 0) {
        const char *p = an->pezzi[S.sel_tok]; if (p[0] == ' ' && p[1]) p++;
        snprintf(titolo, sizeof titolo, "token \xC2\xAB%s\xC2\xBB", p);
    } else snprintf(titolo, sizeof titolo, "token");
    int hg = h >= 18 ? 8 : 6;
    riquadro(x, y, w, h - hg, BORDO, titolo, TR("feature accese", "features lit"));
    if (an && S.sel_tok >= 0) {
        int t = S.sel_tok, k = an->k, n = 0;
        float mx = an->val[t * k] > 0 ? an->val[t * k] : 1;
        for (int j = 0; j < k && n < h - hg - 2; j++) {
            int f = an->idx[t * k + j]; float v = an->val[t * k + j];
            if (v <= 0) break;
            int yy = y + 1 + n++;
            int sel = f == S.sel_f;
            scrivif(x + 2, yy, 6, sel ? ROSA | TB_BOLD : TESTO, 0, "%d", f);
            barra(x + 9, yy, 8, v / mx, sel ? ROSA : 0xc0507a, 0);
            char vs[16]; snprintf(vs, sizeof vs, "%5.1f", v); virgola(vs);
            scrivi(x + 18, yy, 5, TENUE, 0, vs);
            int np; const char *e = etichetta(an->mod, an->strato, f, &np);
            if (e) scrivi(x + 24, yy, w - 26, np ? NP_COL : 0xffffff, 0, e);
        }
        if (t == 0) scrivi(x + 2, y + h - hg - 2, w - 4, TENUE, 0, TR("il primo token fa da \xC2\xABpozzo\xC2\xBB: escluso dai conti", "the first token is an \xE2\x80\x9C" "attention sink\xE2\x80\x9D: left out"));
    }
    int gy = y + h - hg;
    char tg[80]; snprintf(tg, sizeof tg, TR("feature %d sui token", "feature %d over the tokens"), S.sel_f);
    riquadro(x, gy, w, hg, BORDO, an ? tg : TR("andamento", "trend"), NULL);
    if (!an || an->n < 2) return;
    int gw = w - 4, gh = hg - 2, n = an->n - 1;
    int cw = gw / n; if (cw < 1) cw = 1;
    if (cw > 3) cw = 3;
    float mx = 0;
    for (int t = 1; t < an->n; t++) { float v = valore(an, t, S.sel_f); if (v > mx) mx = v; }
    static const uint32_t pezzi[8] = {0x2581, 0x2582, 0x2583, 0x2584, 0x2585, 0x2586, 0x2587, 0x2588};
    for (int t = 1; t < an->n && (t - 1) * cw < gw; t++) {
        float v = valore(an, t, S.sel_f);
        int u = mx > 0 ? (int)(v / mx * gh * 8 + 0.5) : 0;
        uint32_t col = t == S.sel_tok ? 0xffffff : mescola(0x7a2a4a, ROSA, mx > 0 ? v / mx : 0);
        for (int r = 0; r < gh; r++) {
            int q = u - r * 8;
            if (q <= 0) continue;
            for (int c = 0; c < cw - (cw > 1 ? 1 : 0); c++)
                tb_set_cell(x + 2 + (t - 1) * cw + c, gy + hg - 2 - r, q >= 8 ? 0x2588 : pezzi[q - 1], col, 0);
        }
    }
}

static void disegna_accende(int W, int H) {
    int foc = S.fuoco[0] == 0;
    riquadro(0, 3, W, 3, foc ? ROSA : BORDO, TR("frase", "sentence"), TR("Invio = analizza", "Enter = analyze"));
    disegna_campo(1, 4, W - 2, &S.frase, foc, 0, TR("Scrivi qui la frase da analizzare, poi premi Invio.", "Type the sentence to analyze here, then press Enter."));
    zona(0, 3, W, 3, 0, -1);
    int ht = 4 + 2 * righe_token(W), hmax = (H - 9) / 2;
    if (ht > hmax) ht = hmax;
    if (ht < 6) ht = 6;
    disegna_token(0, 6, W, ht);
    int yb = 6 + ht, hb = H - 1 - yb;
    int wl = W * 3 / 5;
    disegna_feature(0, yb, wl, hb);
    disegna_dettaglio(wl, yb, W - wl, hb);
}

// ------------------------------------------------------------------ scheda 2: confronta
static void disegna_lista_c(int x, int y, int w, int h, int lato) {
    const Confronto *c = S.conf;
    int foc = S.fuoco[1] == 3 + lato;
    char destra[80] = "";
    if (c) snprintf(destra, sizeof destra, TR("strato %d \xC2\xB7 %d contro %d frasi", "layer %d \xC2\xB7 %d vs %d sentences"), c->strato, lato ? c->nb : c->na, lato ? c->na : c->nb);
    riquadro(x, y, w, h, foc ? BLU : BORDO, lato ? TR("piu' accese in B", "fire more in B") : TR("piu' accese in A", "fire more in A"), destra);
    if (!c) {
        if (!lato) scrivi(x + 2, y + 2, w - 4, TENUE, 0, TR("Scrivi i due gruppi e premi F5: qui le feature che li separano.", "Write the two groups and press F5: the features that tell them apart show up here."));
        return;
    }
    Lista *L = &S.lc[lato];
    int n = c->n[lato], larga = w >= 64;
    int bw = 8, cf = x + 2, cb = cf + 8, cd = cb + bw + 1, cm = cd + 7, ce = larga ? cm + 14 : cm;
    scrivi(cf, y + 1, 7, TENUE, 0, "feature"); scrivi(cb, y + 1, bw + 7, TENUE, 0, TR("differenza", "difference"));
    if (larga) scrivi(cm, y + 1, 13, TENUE, 0, TR("media A  B", "mean A  B"));
    scrivi(ce, y + 1, x + w - 2 - ce, TENUE, 0, TR("etichetta", "label"));
    L->vis = h - 3;
    if (L->sel >= n) L->sel = n - 1;
    if (L->sel < 0) L->sel = 0;
    if (L->sel < L->scroll) L->scroll = L->sel;
    if (L->sel >= L->scroll + L->vis) L->scroll = L->sel - L->vis + 1;
    float mx = n ? c->r[lato][0].diff : 1;
    for (int i = 0; i < L->vis && L->scroll + i < n; i++) {
        const RigaC *r = &c->r[lato][L->scroll + i];
        int yy = y + 2 + i, sel = L->scroll + i == L->sel;
        uint32_t bg = sel ? (foc ? 0x1e2a44 : 0x2a2a3a) : 0;
        if (sel) riempi(x + 1, yy, w - 2, bg);
        scrivif(cf, yy, 6, sel ? 0xffffff | TB_BOLD : TESTO, bg, "%d", r->f);
        barra(cb, yy, bw, mx > 0 ? r->diff / mx : 0, BLU, bg);
        char v[48]; snprintf(v, sizeof v, "%6.2f", r->diff); virgola(v); scrivi(cd, yy, 6, TESTO, bg, v);
        if (larga) { snprintf(v, sizeof v, "%5.2f %5.2f", r->ma, r->mb); virgola(v); scrivi(cm, yy, 12, TENUE, bg, v); }
        int np; const char *e = etichetta(c->mod, c->strato, r->f, &np);
        if (e) {
            int l = 0;
            if (np) { l = scrivi(ce, yy, 2, 0x10101a, NP_COL, "NP"); l += scrivi(ce + l, yy, 1, 0, bg, " "); }
            scrivi(ce + l, yy, x + w - 2 - ce - l, np ? NP_COL : 0xffffff, bg, e);
        }
        zona(x + 1, yy, w - 2, 1, 3 + lato, L->scroll + i);
    }
}
static void disegna_confronta(int W, int H) {
    int y = 3, disp = H - 1 - y;
    int hg = disp * 2 / 5; if (hg < 5) hg = 5;
    if (hg > 12) hg = 12;
    int wa = W / 2;
    for (int g = 0; g < 2; g++) {
        Campo *c = g ? &S.gb : &S.ga;
        int foc = S.fuoco[1] == g, x = g ? wa : 0, w = g ? W - wa : wa;
        int n; char **r = righe_di(c->t, &n); libera_righe(r, n);
        char d[64]; snprintf(d, sizeof d, TR("%d frasi", "%d sentences"), n);
        riquadro(x, y, w, hg, foc ? BLU : BORDO, g ? TR("gruppo B", "group B") : TR("gruppo A \xC2\xB7 una frase per riga", "group A \xC2\xB7 one sentence per line"), d);
        disegna_campo_multi(x + 2, y + 1, w - 4, hg - 2, c, foc, TR("Scrivi le frasi, una per riga.", "Write the sentences, one per line."));
        zona(x, y, w, hg, g, -1);
    }
    y += hg;
    int x = campo_in_riga(2, y, TR("quante per lato", "how many per side"), 5, &S.quante, S.fuoco[1] == 2, 2, BLU);
    scrivi(x, y, W - x - 1, TENUE, 0, TR("F5 = confronta allo strato scelto \xC2\xB7 s porta la feature in Steering \xC2\xB7 v ne mostra gli esempi",
                                         "F5 = compare at the chosen layer \xC2\xB7 s takes the feature to Steering \xC2\xB7 v shows its examples"));
    y += 1;
    int hr = H - 1 - y;
    disegna_lista_c(0, y, wa, hr, 0);
    disegna_lista_c(wa, y, W - wa, hr, 1);
}

// ------------------------------------------------------------------ scheda 3: steering
static void disegna_steering(int W, int H) {
    int foc0 = S.fuoco[2] == 0;
    riquadro(0, 3, W, 3, foc0 ? ARANCIO : BORDO, "prompt", TR("F5 / Invio = genera \xC2\xB7 Ctrl+X ferma", "F5 / Enter = generate \xC2\xB7 Ctrl+X stops"));
    disegna_campo(1, 4, W - 2, &S.prompt, foc0, 0, TR("Scrivi l'inizio del testo da far continuare al modello.", "Type the start of the text for the model to continue."));
    zona(0, 3, W, 3, 0, -1);
    // impostazioni
    riquadro(0, 6, W, 4, S.fuoco[2] >= 1 ? ARANCIO : BORDO, TR("come", "how"), TR("Tab passa da una casella all'altra \xC2\xB7 \xE2\x86\x90\xE2\x86\x92 sceglie il modo", "Tab moves between boxes \xC2\xB7 \xE2\x86\x90\xE2\x86\x92 picks the mode"));
    static const char *modi_it[3] = {"feature dello SAE", "differenza A-B (scheda 2)", "spegni la feature (solo dove si accende)"};
    static const char *modi_en[3] = {"SAE feature", "A-B difference (tab 2)", "switch the feature off (only where it fires)"};
    int x = 2, focm = S.fuoco[2] == 1;
    for (int i = 0; i < 3; i++) {
        int sel = S.modo == i;
        char t[120]; snprintf(t, sizeof t, "%s %s", sel ? "\xE2\x97\x89" : "\xE2\x97\x8B", pt_inglese ? modi_en[i] : modi_it[i]);
        int l = scrivi(x, 7, W - x - 2, sel ? (focm ? ARANCIO | TB_BOLD : TESTO | TB_BOLD) : TENUE, focm && sel ? 0x3a2a20 : 0, t);
        zona(x, 7, l, 1, 1, i);
        x += l + 3;
    }
    x = 2;
    x = campo_in_riga(x, 8, "feature", 8, &S.feat3, S.fuoco[2] == 2, 2, ARANCIO);
    if (S.modo != MODO_SPEGNI) x = campo_in_riga(x, 8, TR("forza", "strength"), 6, &S.forza, S.fuoco[2] == 3, 3, ARANCIO);
    x = campo_in_riga(x, 8, "token", 5, &S.ntok, S.fuoco[2] == 4, 4, ARANCIO);
    x = campo_in_riga(x, 8, TR("temperatura", "temperature"), 5, &S.temp, S.fuoco[2] == 5, 5, ARANCIO);
    x = campo_in_riga(x, 8, TR("seme", "seed"), 6, &S.seme, S.fuoco[2] == 6, 6, ARANCIO);
    if (S.modo != MODO_AB) {
        int np; const char *e = etichetta(S.mod, S.strato, (int)campo_num(&S.feat3, -1), &np);
        if (e) scrivi(x, 8, W - x - 2, np ? NP_COL : 0xffffff, 0, e);
    }
    // cosa e' stato fatto
    char info[800]; pthread_mutex_lock(&S.mx); snprintf(info, sizeof info, "%s", S.gen_info); pthread_mutex_unlock(&S.mx);
    if (!*info) snprintf(info, sizeof info, "%s", S.modo == MODO_SPEGNI
        ? TR("Spegni: dove la feature si accende si toglie il suo contributo; il resto non si tocca.", "Switch off: where the feature fires its contribution is removed; nothing else is touched.")
        : TR("La forza moltiplica la lunghezza tipica del vettore dello strato: 0,3 e' un buon inizio, oltre 1 il testo si rompe.", "Strength multiplies the typical length of the layer's vector: 0.3 is a good start, above 1 the text breaks."));
    scrivi(1, 10, W - 2, TENUE, 0, info);
    // le due uscite
    int y = 11, h = H - 1 - y, wa = W / 2;
    riquadro(0, y, wa, h, BORDO, TR("originale", "original"), NULL);
    riquadro(wa, y, W - wa, h, ARANCIO, S.gen_spegni ? TR("con la feature spenta", "with the feature off") : TR("con lo steering", "with steering"), NULL);
    pthread_mutex_lock(&S.mx);
    int lp = (int)strlen(S.prompt.t);
    if (S.gen[0]) testo_a_capo(2, y + 1, wa - 4, h - 2, S.gen[0], TESTO, lp, TENUE);
    else scrivi(2, y + 1, wa - 4, TENUE, 0, TR("F5 genera: qui il testo del modello com'e'.", "F5 generates: the text of the model as it is shows up here."));
    if (S.gen[1]) testo_a_capo(wa + 2, y + 1, W - wa - 4, h - 2, S.gen[1], 0xffe0b0, lp, TENUE);
    pthread_mutex_unlock(&S.mx);
}

// ------------------------------------------------------------------ scheda 4: esplora
static void corpora_aggiorna(void) {
    S.n_corpora = 0;
    snprintf(S.corpora[S.n_corpora++], 256, "%s", "");
    snprintf(S.corpora[S.n_corpora++], 256, "%s", "web");
    DIR *d = opendir(S.dir_corpus);
    if (d) {
        struct dirent *e;
        while ((e = readdir(d)) && S.n_corpora < MAX_CORPORA) {
            int l = (int)strlen(e->d_name);
            if (l < 5 || strcasecmp(e->d_name + l - 4, ".txt") || l - 4 >= 256) continue;
            char nome[256]; memcpy(nome, e->d_name, l - 4); nome[l - 4] = 0;
            if (!strcasecmp(nome, "web") || !strcasecmp(nome, "web.fonti")) continue;
            snprintf(S.corpora[S.n_corpora++], 256, "%s", nome);
        }
        closedir(d);
    }
    S.corpus_sel = 0;
    for (int i = 0; i < S.n_corpora; i++) if (!strcmp(S.corpora[i], S.corpus)) S.corpus_sel = i;
}
static int corpus_presente(const char *nome) {
    char p[P]; percorso_corpus(nome, p, sizeof p);
    if (!pt_esiste(p)) return 0;
    if (!strcmp(nome, "web")) { percorso_corpus("web.fonti", p, sizeof p); return pt_esiste(p); }
    return 1;
}
static const char *nome_corpus(const char *id) {
    if (!*id) return TR("Frasi di esempio", "Sample sentences");
    if (!strcmp(id, "web")) return TR("Testo dal web", "Text from the web");
    return id;
}
// l'indice di (modello, strato, corpus) scelti: si cerca su disco una volta per combinazione
static void indice_aggiorna(void) {
    if (S.ix_mod == S.mod && S.ix_strato == S.strato && !strcmp(S.ix_corpus, S.corpus)) return;
    indice_libera(S.ix); S.ix = NULL;
    char p[P]; percorso_indice(S.mod, S.strato, S.corpus, p, sizeof p);
    if (pt_esiste(p)) S.ix = indice_carica(p);
    S.ix_mod = S.mod; S.ix_strato = S.strato; snprintf(S.ix_corpus, sizeof S.ix_corpus, "%s", S.corpus);
    S.ix_gen++;
}
static void esempi_libera(void) {
    for (int i = 0; i < S.n_es; i++) { for (int j = 0; j < S.es[i].n; j++) free(S.es[i].pezzi[j]); free(S.es[i].pezzi); }
    free(S.es); S.es = NULL; S.n_es = 0;
}
// gli esempi piu' forti della feature: servono i token, quindi il modello caricato
static void esempi_aggiorna(void) {
    int pronto = S.m && S.mod_caricato == S.mod;
    if (S.es_gen == S.ix_gen && S.es_f == S.f4 && S.es_pronto == pronto) return;
    esempi_libera(); S.es_gen = S.ix_gen; S.es_f = S.f4; S.es_pronto = pronto; S.es_scroll = 0;
    if (!S.ix || S.f4 < 0 || S.f4 >= S.ix->d_sae || !pronto) return;
    pthread_mutex_lock(&S.mx_m);
    if (S.m && S.mod_caricato == S.mod) {
        Occorrenza *o = S.ix->occ + (size_t)S.f4 * INDICE_TOP;
        S.es = calloc(INDICE_TOP, sizeof(RigaEs));
        for (int i = 0; i < INDICE_TOP && o[i].v > 0; i++) {
            int32_t tok[MAX_TOK]; int nt = motore_tokenizza(S.m, S.ix->frasi[o[i].frase], tok, MAX_TOK);
            int p = o[i].pos; if (p >= nt) continue;
            int lo = p - 24 < 1 ? 1 : p - 24, hi = p + 24 < nt ? p + 24 : nt;
            RigaEs *r = &S.es[S.n_es++];
            r->v = o[i].v; r->n = hi - lo; r->hit = p - lo;
            r->pezzi = malloc(sizeof(char *) * r->n);
            for (int j = lo; j < hi; j++) r->pezzi[j - lo] = pezzo_pulito(S.m, tok[j]);
        }
    }
    pthread_mutex_unlock(&S.mx_m);
}
// feature "selettive": accese su pochi token (5-30 ogni ~7.700, in proporzione), ordinate per picco
static void suggerimenti_aggiorna(void) {
    if (S.sugg_gen == S.ix_gen) return;
    S.sugg_gen = S.ix_gen; S.n_sugg = S.sugg_tot = S.sugg_vive = 0;
    if (!S.ix) return;
    double scala = S.ix->n_token ? S.ix->n_token / 7701.0 : 1;
    S.sugg_min = (int)lround(5 * scala); S.sugg_max = (int)lround(30 * scala);
    if (S.sugg_min < 1) S.sugg_min = 1;
    if (S.sugg_max < 1) S.sugg_max = 1;
    for (int f = 0; f < S.ix->d_sae; f++) {
        int conta = S.ix->conteggi[f];
        S.sugg_vive += conta > 0;
        if (conta < S.sugg_min || conta > S.sugg_max) continue;
        int j = S.n_sugg < LIMITE_SUGG ? S.n_sugg : LIMITE_SUGG;
        float picco = S.ix->occ[(size_t)f * INDICE_TOP].v;
        while (j && S.ix->occ[(size_t)S.sugg[j - 1] * INDICE_TOP].v < picco) { if (j < LIMITE_SUGG) S.sugg[j] = S.sugg[j - 1]; j--; }
        if (j < LIMITE_SUGG) S.sugg[j] = f;
        if (S.n_sugg < LIMITE_SUGG) S.n_sugg++;
        S.sugg_tot++;
    }
}
typedef struct { int s, f; const char *v; } Salvata;
static int etichette_salvate(Salvata **out) {
    static Salvata *v; static int cap;
    if (cap < S.et.n) { cap = S.et.n + 16; v = realloc(v, sizeof(Salvata) * cap); }
    const char *pref = CAT[S.mod].pref; int n = 0;
    for (int i = 0; i < S.et.n; i++) {
        const char *k = S.et.chiavi[i];
        if (*pref) { if (strncmp(k, pref, strlen(pref))) continue; k += strlen(pref); }
        else if (k[0] != 'L') continue;
        int s, f; if (sscanf(k, "L%d/%d", &s, &f) != 2) continue;
        v[n++] = (Salvata){s, f, S.et.valori[i]};
    }
    *out = v; return n;
}
static void scegli_f4(int f) {
    S.f4 = f; S.conferma_nome = 0;
    char b[16]; snprintf(b, sizeof b, "%d", f); campo_metti(&S.feat4, b);
    const char *e = etichetta_utente(S.mod, S.strato, f);
    campo_metti(&S.etich, e ? e : "");
}
static void lista_tieni(Lista *l, int n) {
    if (l->sel >= n) l->sel = n - 1;
    if (l->sel < 0) l->sel = 0;
    if (l->vis < 1) l->vis = 1;
    if (l->sel < l->scroll) l->scroll = l->sel;
    if (l->sel >= l->scroll + l->vis) l->scroll = l->sel - l->vis + 1;
    if (l->scroll < 0) l->scroll = 0;
}

static void disegna_esempi(int x, int y, int w, int h) {
    int foc = S.fuoco[3] == 5;
    int np; const char *e = etichetta(S.mod, S.strato, S.f4, &np);
    char tit[300], destra[120] = "";
    if (S.f4 < 0) snprintf(tit, sizeof tit, "%s", TR("esempi", "examples"));
    else snprintf(tit, sizeof tit, "feature %d%s%.200s", S.f4, e ? " \xC2\xB7 " : "", e ? e : "");
    if (S.ix && S.f4 >= 0 && S.f4 < S.ix->d_sae) snprintf(destra, sizeof destra, TR("accesa su %d token", "fires on %d tokens"), S.ix->conteggi[S.f4]);
    riquadro(x, y, w, h, foc ? VERDE : BORDO, tit, destra);
    zona(x, y, w, h, 5, -1);
    int xi = x + 2, wi = w - 4, yi = y + 1;
    if (!S.ix) {
        char b[400];
        snprintf(b, sizeof b, TR("Non c'e' ancora l'indice di \xC2\xAB%s\xC2\xBB allo strato %d.", "There is no index of \xE2\x80\x9C%s\xE2\x80\x9D at layer %d yet."), nome_corpus(S.corpus), S.strato);
        scrivi(xi, yi + 1, wi, TESTO, 0, b);
        scrivi(xi, yi + 3, wi, TENUE, 0, TR("Premi i (o F5) per costruirlo: il modello legge tutti i testi del corpus", "Press i (or F5) to build it: the model reads every text in the corpus"));
        scrivi(xi, yi + 4, wi, TENUE, 0, TR("e per ogni feature tiene i 12 token dove si accende di piu'.", "and for each feature keeps the 12 tokens where it fires the most."));
        return;
    }
    if (S.f4 < 0 || S.f4 >= S.ix->d_sae) { scrivif(xi, yi + 1, wi, ARANCIO, 0, TR("La feature va da 0 a %d.", "Features go from 0 to %d."), S.ix->d_sae - 1); return; }
    if (!S.es_pronto) {
        scrivi(xi, yi + 1, wi, TENUE, 0, S.occupato ? TR("Carico il modello per mostrare gli esempi…", "Loading the model to show the examples…")
                                                    : TR("Per mostrare gli esempi serve il modello: premi c per caricarlo.", "The examples need the model: press c to load it."));
        return;
    }
    if (!S.n_es) { scrivi(xi, yi + 1, wi, TENUE, 0, TR("Questa feature non si accende mai in questo corpus. Prova un altro corpus o strato.", "This feature never fires in this corpus. Try another corpus or layer.")); return; }
    S.es_vis = h - 2;
    if (S.es_scroll > S.n_es - S.es_vis) S.es_scroll = S.n_es - S.es_vis;
    if (S.es_scroll < 0) S.es_scroll = 0;
    float mx = S.es[0].v > 0 ? S.es[0].v : 1;
    for (int i = 0; i < S.es_vis && S.es_scroll + i < S.n_es; i++) {
        RigaEs *r = &S.es[S.es_scroll + i];
        int yy = yi + i;
        char v[16]; snprintf(v, sizeof v, "%6.1f", r->v); virgola(v);
        scrivi(xi, yy, 6, mescola(0x3f7a52, VERDE, r->v / mx) | TB_BOLD, 0, v);
        // il token acceso verso il 40% della riga: prima quanto contesto ci sta a sinistra
        int cx = xi + 7, spazio = wi - 7, sin = spazio * 2 / 5, primo = r->hit;
        while (primo > 0) { int l = larghezza(r->pezzi[primo - 1]); if (sin - l < 0) break; sin -= l; primo--; }
        int xx = cx + sin;
        for (int j = primo; j < r->n && xx < cx + spazio; j++) {
            const char *p = r->pezzi[j];
            if (j == r->hit) xx += scrivi(xx, yy, cx + spazio - xx, 0x0c1a10 | TB_BOLD, VERDE, p);
            else xx += scrivi(xx, yy, cx + spazio - xx, j < r->hit ? 0xa8a8bc : 0xd0d0dc, 0, p);
        }
    }
}
static void disegna_esplora(int W, int H) {
    indice_aggiorna(); suggerimenti_aggiorna();
    if (S.f4 < 0) { if (S.n_sugg) scegli_f4(S.sugg[0]); else if (S.ix) scegli_f4(0); }
    esempi_aggiorna();
    // riga del corpus e della feature
    int focc = S.fuoco[3] == 0;
    char destra[200] = "";
    if (S.ix) { snprintf(destra, sizeof destra, TR("indice: %d testi \xC2\xB7 %lld token \xC2\xB7 %d feature attive su %d", "index: %d texts \xC2\xB7 %lld tokens \xC2\xB7 %d of %d features active"), S.ix->n_frasi, (long long)S.ix->n_token, S.sugg_vive, S.ix->d_sae); }
    else snprintf(destra, sizeof destra, "%s", TR("indice da costruire: i", "index to build: i"));
    riquadro(0, 3, W, 3, S.fuoco[3] <= 1 ? VERDE : BORDO, "corpus", destra);
    const char *id = S.corpora[S.corpus_sel];
    char c[400]; snprintf(c, sizeof c, " \xE2\x97\x82 %s%s \xE2\x96\xB8 ", nome_corpus(id),
                          corpus_presente(id) ? "" : !strcmp(id, "web") ? TR(" \xC2\xB7 Invio lo scarica (400 KB)", " \xC2\xB7 Enter downloads it (400 KB)") : TR(" \xC2\xB7 manca il file", " \xC2\xB7 file missing"));
    int l = scrivi(2, 4, W / 2, focc ? 0x0c1a10 | TB_BOLD : TESTO, focc ? VERDE : FONDO_T, c);
    zona(2, 4, l, 1, 0, -1);
    int x = 2 + l + 3;
    x = campo_in_riga(x, 4, "feature", 8, &S.feat4, S.fuoco[3] == 1, 1, VERDE);
    if (x < W - 30) scrivi(x, 4, W - x - 2, TENUE, 0, TR("Invio mostra \xC2\xB7 n propone un nome \xC2\xB7 s la porta in Steering", "Enter shows \xC2\xB7 n suggests a name \xC2\xB7 s takes it to Steering"));
    // a sinistra gli esempi e l'etichetta, a destra le feature selettive e le etichette salvate
    int y = 6, h = H - 1 - y, wl = W * 3 / 5, he = h - 3;
    disegna_esempi(0, y, wl, he);
    int foce = S.fuoco[3] == 2;
    riquadro(0, y + he, wl, 3, foce ? VERDE : BORDO, TR("la tua etichetta", "your label"), TR("Invio salva \xC2\xB7 n propone un nome", "Enter saves \xC2\xB7 n suggests a name"));
    disegna_campo(1, y + he + 1, wl - 2, &S.etich, foce, 0, TR("Scrivi cosa ti sembra che la feature riconosca.", "Write what you think the feature recognizes."));
    zona(0, y + he, wl, 3, 2, -1);
    // feature selettive
    int wr = W - wl, hs = h / 2, focs = S.fuoco[3] == 3;
    char ts[120] = "";
    if (S.ix) {
        if (S.sugg_min == S.sugg_max) snprintf(ts, sizeof ts, TR("su %d token \xC2\xB7 %d", "on %d tokens \xC2\xB7 %d"), S.sugg_min, S.sugg_tot);
        else snprintf(ts, sizeof ts, TR("da %d a %d token \xC2\xB7 %d", "%d to %d tokens \xC2\xB7 %d"), S.sugg_min, S.sugg_max, S.sugg_tot);
    }
    riquadro(wl, y, wr, hs, focs ? VERDE : BORDO, TR("feature selettive", "selective features"), ts);
    S.lsugg.vis = hs - 3; lista_tieni(&S.lsugg, S.n_sugg);
    if (S.ix) {
        scrivi(wl + 2, y + 1, 7, TENUE, 0, "feature"); scrivi(wl + 10, y + 1, 6, TENUE, 0, TR("accesi", "lit")); scrivi(wl + 18, y + 1, 6, TENUE, 0, TR("picco", "peak"));
        scrivi(wl + 25, y + 1, wr - 25, TENUE, 0, TR("etichetta", "label"));
    } else scrivi(wl + 2, y + 1, wr - 4, TENUE, 0, TR("Compaiono quando c'e' l'indice.", "They show up once there is an index."));
    for (int i = 0; S.ix && i < S.lsugg.vis && S.lsugg.scroll + i < S.n_sugg; i++) {
        int r = S.lsugg.scroll + i, f = S.sugg[r], yy = y + 2 + i, sel = r == S.lsugg.sel && focs;
        uint32_t bg = sel ? 0x1a3524 : f == S.f4 ? 0x23232f : 0;
        if (bg) riempi(wl + 1, yy, wr - 2, bg);
        scrivif(wl + 2, yy, 6, f == S.f4 ? VERDE | TB_BOLD : TESTO, bg, "%d", f);
        scrivif(wl + 10, yy, 6, TENUE, bg, "%6d", S.ix->conteggi[f]);
        char v[16]; snprintf(v, sizeof v, "%5.1f", S.ix->occ[(size_t)f * INDICE_TOP].v); virgola(v); scrivi(wl + 18, yy, 6, TESTO, bg, v);
        int np; const char *e = etichetta(S.mod, S.strato, f, &np);
        if (e) scrivi(wl + 25, yy, wr - 27, np ? NP_COL : 0xffffff, bg, e);
        zona(wl + 1, yy, wr - 2, 1, 3, r);
    }
    // etichette salvate per questo modello (tutti gli strati)
    Salvata *sv; int ns = etichette_salvate(&sv), focl = S.fuoco[3] == 4;
    char tl[64]; snprintf(tl, sizeof tl, "%d", ns);
    riquadro(wl, y + hs, wr, h - hs, focl ? VERDE : BORDO, TR("etichette salvate", "saved labels"), tl);
    S.lsalv.vis = h - hs - 2; lista_tieni(&S.lsalv, ns);
    if (!ns) scrivi(wl + 2, y + hs + 1, wr - 4, TENUE, 0, TR("Nessuna etichetta per questo modello.", "No labels for this model."));
    for (int i = 0; i < S.lsalv.vis && S.lsalv.scroll + i < ns; i++) {
        int r = S.lsalv.scroll + i, yy = y + hs + 1 + i, sel = r == S.lsalv.sel && focl;
        uint32_t bg = sel ? 0x1a3524 : 0;
        if (bg) riempi(wl + 1, yy, wr - 2, bg);
        scrivif(wl + 2, yy, 12, sv[r].s == S.strato ? TESTO : TENUE, bg, "L%-3d %d", sv[r].s, sv[r].f);
        scrivi(wl + 14, yy, wr - 16, sv[r].s == S.strato ? 0xffffff : TENUE, bg, sv[r].v);
        zona(wl + 1, yy, wr - 2, 1, 4, r);
    }
}

// ------------------------------------------------------------------ menu, piede, tutto
static void disegna_menu(int W, int H) {
    int w = 72, h = N_CAT + 4, x = (W - w) / 2, y = (H - h) / 2;
    for (int j = 0; j < h; j++) riempi(x, y + j, w, 0x16161f);
    riquadro(x, y, w, h, ROSA, TR("modello", "model"), TR("Invio sceglie \xC2\xB7 Esc chiude", "Enter picks \xC2\xB7 Esc closes"));
    for (int i = 0; i < N_CAT; i++) {
        char p[P]; int ok; percorso_modello(i, p, sizeof p, &ok);
        int sel = i == S.menu_sel;
        uint32_t bg = sel ? 0x3a2030 : 0x16161f;
        riempi(x + 1, y + 2 + i, w - 2, bg);
        scrivi(x + 3, y + 2 + i, 26, sel ? 0xffffff | TB_BOLD : TESTO, bg, CAT[i].nome);
        char d[80];
        if (ok) snprintf(d, sizeof d, TR("pronto \xC2\xB7 %.1f GB", "ready \xC2\xB7 %.1f GB"), pt_dimensione(p) / 1e9);
        else snprintf(d, sizeof d, TR("manca il file (%.1f GB)", "file missing (%.1f GB)"), CAT[i].dl_byte / 1e9);
        virgola(d);
        scrivi(x + 31, y + 2 + i, 28, ok ? VERDE : TENUE, bg, d);
        if (CAT[i].np_modello) scrivi(x + w - 9, y + 2 + i, 7, NP_COL, bg, TR("+ nomi", "+ names"));
    }
}

static void disegna_piede(int W, int H) {
    int y = H - 1;
    riempi(0, y, W, 0x1b1b29);
    static const char *rotella[10] = {"\xE2\xA0\x8B", "\xE2\xA0\x99", "\xE2\xA0\xB9", "\xE2\xA0\xB8", "\xE2\xA0\xBC", "\xE2\xA0\xB4", "\xE2\xA0\xA6", "\xE2\xA0\xA7", "\xE2\xA0\x87", "\xE2\xA0\x8F"};
    static int giro; giro++;
    int x = 1;
    char st[600]; uint32_t col;
    pthread_mutex_lock(&S.mx); snprintf(st, sizeof st, "%s", S.stato); col = S.stato_col; pthread_mutex_unlock(&S.mx);
    if (S.occupato) { x += scrivi(x, y, 2, COL_SCHEDA[S.tab], 0x1b1b29, rotella[giro % 10]) + 1; }
    if (S.occupato && S.barra) {
        barra(x, y, 16, S.avanzamento, VERDE, 0x1b1b29); x += 17;
        char pc[16]; snprintf(pc, sizeof pc, "%3.0f%% ", S.avanzamento * 100); x += scrivi(x, y, 5, TESTO, 0x1b1b29, pc);
    }
    static const char *tasti_it[4] = {
        "F1-4 schede  \xE2\x86\x90\xE2\x86\x92 token  \xE2\x86\x91\xE2\x86\x93 feature  v esempi  s steering  m modello  [ ] strato  q esci",
        "F1-4 schede  F5 confronta  Tab sposta  v esempi  s steering  m modello  [ ] strato",
        "F1-4 schede  F5 genera  Ctrl+X ferma  Tab sposta  m modello  [ ] strato",
        "F1-4 schede  i indice  n nome  c carica  Tab sposta  m modello  [ ] strato"};
    static const char *tasti_en[4] = {
        "F1-4 tabs  \xE2\x86\x90\xE2\x86\x92 token  \xE2\x86\x91\xE2\x86\x93 feature  v examples  s steering  m model  [ ] layer  q quit",
        "F1-4 tabs  F5 compare  Tab move  v examples  s steering  m model  [ ] layer",
        "F1-4 tabs  F5 generate  Ctrl+X stop  Tab move  m model  [ ] layer",
        "F1-4 tabs  i index  n name  c load  Tab move  m model  [ ] layer"};
    const char *tasti = pt_inglese ? tasti_en[S.tab] : tasti_it[S.tab];
    int lt = larghezza(tasti);
    if (lt > W / 2) lt = 0;
    scrivi(x, y, W - x - lt - 3, col ? col : TENUE, 0x1b1b29, st);
    if (lt && W - lt - 1 > x) scrivi(W - lt - 1, y, lt, TENUE, 0x1b1b29, tasti);
}

static void disegna(void) {
    tb_clear();
    tb_hide_cursor();
    S.n_zone = 0;
    int W = tb_width(), H = tb_height();
    if (W < 80 || H < 20) { scrivi(1, 1, W - 2, ROSA, 0, TR("Allarga il terminale (almeno 80 x 20).", "Make the terminal bigger (at least 80 x 20).")); tb_present(); return; }
    disegna_testata(W);
    if (S.tab == SC_ACCENDE) disegna_accende(W, H);
    else if (S.tab == SC_CONFRONTA) disegna_confronta(W, H);
    else if (S.tab == SC_STEERING) disegna_steering(W, H);
    else disegna_esplora(W, H);
    if (S.menu) { tb_hide_cursor(); disegna_menu(W, H); }
    disegna_piede(W, H);
    tb_present();
}

// ------------------------------------------------------------------ azioni
static void scegli_riga(int r) {
    const Analisi *an = S.an;
    if (!an || !an->n_righe) return;
    if (r < 0) r = 0;
    if (r >= an->n_righe) r = an->n_righe - 1;
    S.sel_riga = r; S.sel_f = an->righe[r].f;
}
static void scegli_token(int t) {
    const Analisi *an = S.an;
    if (!an) return;
    if (t < 0) t = 0;
    if (t >= an->n) t = an->n - 1;
    S.sel_tok = t;
}
static void cambia_strato_a(int s) {
    if (s < 0 || s >= CAT[S.mod].strati || s == S.strato) return;
    S.strato = s; salva_conf();
    if (S.tab == SC_ESPLORA) scegli_f4(S.f4);   // l'etichetta e' per strato
    char p[P]; percorso_sae(S.mod, s, p, sizeof p);
    if (pt_esiste(p)) stato(TENUE, TR("Strato %d.", "Layer %d."), s);
    else stato(ARANCIO, TR("Strato %d: manca il suo SAE (%.2f GB), premi d per scaricarlo.", "Layer %d: its SAE is missing (%.2f GB), press d to download it."), s, CAT[S.mod].gb_strato);
}
// la feature scelta nella scheda aperta (-1 = nessuna)
static int feature_scelta(void) {
    if (S.tab == SC_ACCENDE) return S.an ? S.sel_f : -1;
    if (S.tab == SC_CONFRONTA) { int l = S.fuoco[1] == 4; if (S.conf && S.conf->n[l]) return S.conf->r[l][S.lc[l].sel].f; return -1; }
    if (S.tab == SC_STEERING) return (int)campo_num(&S.feat3, -1);
    return S.f4;
}
static void a_steering(int f) {
    if (f < 0) return;
    char b[16]; snprintf(b, sizeof b, "%d", f); campo_metti(&S.feat3, b);
    if (S.modo == MODO_AB) S.modo = MODO_FEATURE;
    S.tab = SC_STEERING; S.fuoco[2] = 0;
    stato(TENUE, TR("Feature %d pronta per lo steering: F5 genera.", "Feature %d ready for steering: F5 generates."), f);
}
static void a_esplora(int f) {
    if (f < 0) return;
    S.tab = SC_ESPLORA; S.fuoco[3] = 5; scegli_f4(f);
}
static void azione_analizza(void) {
    if (!S.frase.t[0]) { stato(ARANCIO, TR("Scrivi una frase da analizzare.", "Write a sentence to analyze.")); S.fuoco[0] = 0; return; }
    if (!libero()) return;
    S.L.testo = strdup(S.frase.t);
    avvia(LAV_ANALIZZA);
}
static void azione_confronta(void) {
    int na, nb; char **a = righe_di(S.ga.t, &na), **b = righe_di(S.gb.t, &nb); libera_righe(a, na); libera_righe(b, nb);
    if (!na || !nb) { stato(ARANCIO, TR("Servono frasi in tutti e due i gruppi (una per riga).", "Both groups need sentences (one per line).")); return; }
    if (!libero()) return;
    int q = (int)campo_num(&S.quante, 10); if (q < 1) q = 1;
    if (q > 50) q = 50;
    S.L.quante = q; S.L.a = strdup(S.ga.t); S.L.b = strdup(S.gb.t);
    avvia(LAV_CONFRONTA);
}
static void azione_genera(void) {
    if (!S.prompt.t[0]) { stato(ARANCIO, TR("Scrivi un prompt.", "Write a prompt.")); S.fuoco[2] = 0; return; }
    if (!libero()) return;
    S.L.modo = S.modo; S.L.feature = (int)campo_num(&S.feat3, 0);
    S.L.forza = (float)campo_num(&S.forza, 0.3); S.L.temp = (float)campo_num(&S.temp, 0);
    S.L.ntok = (int)campo_num(&S.ntok, 40); if (S.L.ntok < 1) S.L.ntok = 1;
    if (S.L.ntok > 500) S.L.ntok = 500;
    S.L.seme = (uint32_t)campo_num(&S.seme, 0);
    S.L.testo = strdup(S.prompt.t);
    if (S.modo == MODO_AB) { S.L.a = strdup(S.ga.t); S.L.b = strdup(S.gb.t); }
    pthread_mutex_lock(&S.mx);
    free(S.gen[0]); free(S.gen[1]); S.gen[0] = strdup(S.prompt.t); S.gen[1] = strdup(S.prompt.t); S.gen_info[0] = 0;
    pthread_mutex_unlock(&S.mx);
    S.gen_spegni = S.modo == MODO_SPEGNI;
    avvia(LAV_GENERA);
}
static void azione_indice(void) {
    if (!corpus_presente(S.corpus) && strcmp(S.corpus, "web")) { stato(ROSA, TR("Manca il file del corpus.", "The corpus file is missing.")); return; }
    if (!libero()) return;
    snprintf(S.L.corpus, sizeof S.L.corpus, "%s", S.corpus);
    avvia(LAV_INDICE);
}
static void azione_carica(void) {
    if (S.m && S.mod_caricato == S.mod) { stato(TENUE, TR("%s e' gia' caricato.", "%s is already loaded."), CAT[S.mod].nome); return; }
    if (!libero()) return;
    avvia(LAV_CARICA);
}
static void azione_salva(void) {
    if (S.f4 < 0) return;
    char k[128]; chiave_etichetta(S.mod, S.strato, S.f4, k, sizeof k);
    etichette_metti(&S.et, k, S.etich.t);
    if (etichette_salva(&S.et, S.file_etichette)) stato(ROSA, TR("Non riesco a salvare le etichette in %s", "Could not save the labels in %s"), S.file_etichette);
    else if (S.etich.t[0]) stato(VERDE, TR("Etichetta della feature %d salvata.", "Label of feature %d saved."), S.f4);
    else stato(TENUE, TR("Etichetta della feature %d tolta.", "Label of feature %d removed."), S.f4);
}
// gli esempi per il modello che propone il nome: la parola accesa e il contesto, con la parola tra ⟦ ⟧
static void azione_nome(void) {
    if (!S.ix) { stato(ARANCIO, TR("Prima costruisci l'indice (i): il nome si deduce dagli esempi.", "Build the index first (i): the name comes from the examples.")); return; }
    if (!S.es_pronto) { stato(ARANCIO, TR("Prima carica il modello (c).", "Load the model first (c).")); return; }
    if (!S.n_es) { stato(ARANCIO, TR("Questa feature non ha esempi nel corpus: niente da cui dedurre un nome.", "This feature has no examples in the corpus: nothing to infer a name from.")); return; }
    char p[P]; snprintf(p, sizeof p, "%s/%s", S.dir_modelli, NOMI_FILE);
    if (!S.nominatore && !pt_esiste(p) && !S.conferma_nome) {
        char b[32]; snprintf(b, sizeof b, "%.1f", NOMI_BYTE / 1e9); virgola(b);
        stato(ARANCIO, TR("Per proporre i nomi serve Qwen3-4B-Instruct (%s GB, una volta sola). Premi n di nuovo per scaricarlo.", "Suggesting names needs Qwen3-4B-Instruct (%s GB, only once). Press n again to download it."), b);
        S.conferma_nome = 1; return;
    }
    if (!libero()) return;
    size_t cap = 16384, k = 0; char *es = malloc(cap); es[0] = 0;
    int n = 0;
    pthread_mutex_lock(&S.mx_m);
    if (S.m && S.mod_caricato == S.mod) {
        Occorrenza *o = S.ix->occ + (size_t)S.f4 * INDICE_TOP;
        for (int i = 0; i < INDICE_TOP && o[i].v > 0; i++) {
            int32_t tok[MAX_TOK]; int nt = motore_tokenizza(S.m, S.ix->frasi[o[i].frase], tok, MAX_TOK);
            int q = o[i].pos; if (q >= nt) continue;
            int lo = q - 16 < 1 ? 1 : q - 16, hi = q + 6 < nt ? q + 6 : nt;
            char parola[256]; int l = motore_pezzo(S.m, tok[q], parola, sizeof parola - 1); parola[l > 0 ? l : 0] = 0;
            k += snprintf(es + k, cap - k, TR("%d. parola accesa: «%s» (intensità %.0f)\n   contesto: ", "%d. active word: «%s» (strength %.0f)\n   context: "), ++n, parola, o[i].v);
            for (int j = lo; j < hi && k < cap - 600; j++) {
                char b[256]; int lb = motore_pezzo(S.m, tok[j], b, sizeof b - 1); b[lb > 0 ? lb : 0] = 0;
                for (char *c = b; *c; c++) if (*c == '\n' || *c == '\r' || *c == '\t') *c = ' ';
                k += snprintf(es + k, cap - k, j == q ? "⟦%s⟧" : "%s", b);
            }
            k += snprintf(es + k, cap - k, "\n");
        }
    }
    pthread_mutex_unlock(&S.mx_m);
    if (!n) { free(es); return; }
    S.L.testo = es; S.L.f = S.f4; S.conferma_nome = 0;
    avvia(LAV_NOME);
}
static void corpus_scegli(int d) {
    if (!S.n_corpora) corpora_aggiorna();
    S.corpus_sel = (S.corpus_sel + d + S.n_corpora) % S.n_corpora;
    const char *id = S.corpora[S.corpus_sel];
    if (corpus_presente(id)) { snprintf(S.corpus, sizeof S.corpus, "%s", id); salva_conf(); stato(TENUE, "%s", nome_corpus(id)); }
    else if (!strcmp(id, "web")) stato(TENUE, TR("Il testo dal web (Wikipedia, FineWeb, codice) non e' ancora qui: Invio lo scarica.", "The text from the web (Wikipedia, FineWeb, code) is not here yet: Enter downloads it."));
}
static void invio(void) {
    switch (S.tab) {
    case SC_ACCENDE: azione_analizza(); break;
    case SC_CONFRONTA: azione_confronta(); break;
    case SC_STEERING: azione_genera(); break;
    case SC_ESPLORA:
        if (S.fuoco[3] == 0) {
            const char *id = S.corpora[S.corpus_sel];
            if (!corpus_presente(id) && !strcmp(id, "web")) { if (libero()) avvia(LAV_WEB); }
            else S.fuoco[3] = 1;
        } else if (S.fuoco[3] == 1) { scegli_f4((int)campo_num(&S.feat4, S.f4)); S.fuoco[3] = 5; }
        else if (S.fuoco[3] == 2) azione_salva();
        break;
    }
}
static void esegui(void) {   // F5
    if (S.tab == SC_ESPLORA) azione_indice();
    else invio();
}
static void cambia_scheda(int t) {
    if (t < 0 || t > 3) return;
    S.tab = t;
    if (t == SC_ESPLORA) { corpora_aggiorna(); if (S.f4 < 0 && S.an) scegli_f4(S.sel_f); }
}

static Campo *campo_attivo(void) {
    int f = S.fuoco[S.tab];
    switch (S.tab) {
    case SC_ACCENDE: return f == 0 ? &S.frase : NULL;
    case SC_CONFRONTA: return f == 0 ? &S.ga : f == 1 ? &S.gb : f == 2 ? &S.quante : NULL;
    case SC_STEERING: return f == 0 ? &S.prompt : f == 2 ? &S.feat3 : f == 3 ? &S.forza : f == 4 ? &S.ntok : f == 5 ? &S.temp : f == 6 ? &S.seme : NULL;
    case SC_ESPLORA: return f == 1 ? &S.feat4 : f == 2 ? &S.etich : NULL;
    }
    return NULL;
}
static const int FUOCO_LISTA[4] = {2, 3, 1, 5};   // dove va Esc da una casella

static void scegli_in_lista(int fuoco, int r) {
    if (S.tab == SC_ACCENDE) { if (fuoco == 1) scegli_token(r); else if (fuoco == 2) scegli_riga(r); }
    else if (S.tab == SC_CONFRONTA && (fuoco == 3 || fuoco == 4)) { S.lc[fuoco - 3].sel = r; }
    else if (S.tab == SC_STEERING && fuoco == 1) S.modo = r;
    else if (S.tab == SC_ESPLORA) {
        if (fuoco == 3 && r >= 0 && r < S.n_sugg) { S.lsugg.sel = r; scegli_f4(S.sugg[r]); }
        if (fuoco == 4) {
            Salvata *sv; int n = etichette_salvate(&sv);
            if (r >= 0 && r < n) { S.lsalv.sel = r; if (sv[r].s != S.strato) cambia_strato_a(sv[r].s); scegli_f4(sv[r].f); }
        }
    }
}
// su e giu' nella lista che ha il fuoco
static void muovi(int d) {
    int f = S.fuoco[S.tab];
    if (S.tab == SC_ACCENDE) scegli_riga(S.sel_riga + d);
    else if (S.tab == SC_CONFRONTA && f >= 3) { Lista *l = &S.lc[f - 3]; l->sel += d; if (S.conf) lista_tieni(l, S.conf->n[f - 3]); }
    else if (S.tab == SC_ESPLORA && f == 3) { int r = S.lsugg.sel + d; if (r < 0) r = 0; if (r >= S.n_sugg) r = S.n_sugg - 1; scegli_in_lista(3, r); }
    else if (S.tab == SC_ESPLORA && f == 4) { Salvata *sv; int n = etichette_salvate(&sv); int r = S.lsalv.sel + d; if (r < 0) r = 0; if (r >= n) r = n - 1; scegli_in_lista(4, r); }
    else if (S.tab == SC_ESPLORA && f == 5) S.es_scroll += d;
}

// 0 = continua, 1 = esci
static int evento(struct tb_event *e) {
    if (e->type == TB_EVENT_MOUSE) {
        if (e->key == TB_KEY_MOUSE_LEFT) {
            if (S.menu) { S.menu = 0; return 0; }
            if (e->y == S.tab_y) {
                for (int i = 0; i < 4; i++) if (e->x >= S.tab_x[i] && e->x < S.tab_x[i + 1]) cambia_scheda(i);
                return 0;
            }
            for (int i = S.n_zone - 1; i >= 0; i--) {
                Zona *z = &S.zone[i];
                if (e->x < z->x || e->x >= z->x + z->w || e->y < z->y || e->y >= z->y + z->h) continue;
                S.fuoco[S.tab] = z->fuoco;
                if (z->val >= 0) scegli_in_lista(z->fuoco, z->val);
                if (S.tab == SC_ESPLORA && z->fuoco == 0) corpus_scegli(e->x >= z->x + z->w / 2 ? 1 : -1);
                return 0;
            }
            return 0;
        }
        if (e->key == TB_KEY_MOUSE_WHEEL_UP || e->key == TB_KEY_MOUSE_WHEEL_DOWN) {
            int d = e->key == TB_KEY_MOUSE_WHEEL_UP ? -3 : 3;
            for (int i = S.n_zone - 1; i >= 0; i--) {
                Zona *z = &S.zone[i];
                if (e->x < z->x || e->x >= z->x + z->w || e->y < z->y || e->y >= z->y + z->h) continue;
                if (z->val >= 0 || (S.tab == SC_ESPLORA && z->fuoco == 5)) { if (!(S.tab == SC_ACCENDE && z->fuoco == 1)) S.fuoco[S.tab] = z->fuoco; }
                break;
            }
            muovi(d);
        }
        return 0;
    }
    if (e->type != TB_EVENT_KEY) return 0;
    if (e->key == TB_KEY_CTRL_C || e->key == TB_KEY_CTRL_Q) return 1;
    if (S.menu) {
        if (e->key == TB_KEY_ESC) S.menu = 0;
        else if (e->key == TB_KEY_ARROW_UP && S.menu_sel > 0) S.menu_sel--;
        else if (e->key == TB_KEY_ARROW_DOWN && S.menu_sel < N_CAT - 1) S.menu_sel++;
        else if (e->key == TB_KEY_ENTER) {
            S.menu = 0;
            if (S.menu_sel != S.mod) {
                S.mod = S.menu_sel; S.strato = CAT[S.mod].np_modello ? CAT[S.mod].np_strato : CAT[S.mod].strato_base; salva_conf();
                if (S.tab == SC_ESPLORA) scegli_f4(S.f4);
            }
            if (S.tab == SC_ACCENDE) azione_analizza(); else azione_carica();
        }
        return 0;
    }
    if (e->key >= TB_KEY_F4 && e->key <= TB_KEY_F1) { cambia_scheda(TB_KEY_F1 - e->key); return 0; }
    if (e->key == TB_KEY_CTRL_X) { if (S.occupato) { S.ferma = 1; stato(ARANCIO, TR("Fermo…", "Stopping…")); } return 0; }
    if (e->key == TB_KEY_F5 || e->key == TB_KEY_CTRL_R) { esegui(); return 0; }
    if (e->key == TB_KEY_TAB) { S.fuoco[S.tab] = (S.fuoco[S.tab] + 1) % N_FUOCO[S.tab]; return 0; }
    if (e->key == TB_KEY_BACK_TAB) { S.fuoco[S.tab] = (S.fuoco[S.tab] + N_FUOCO[S.tab] - 1) % N_FUOCO[S.tab]; return 0; }
    Campo *c = campo_attivo();
    if (c) {
        if (e->key == TB_KEY_ESC) { S.fuoco[S.tab] = FUOCO_LISTA[S.tab]; return 0; }
        if (campo_tasto(c, e)) { if (c == &S.etich || c == &S.feat4) S.conferma_nome = 0; return 0; }
        if (e->key == TB_KEY_ENTER) { invio(); return 0; }
        if (!c->num) return 0;
    }
    // fuori dalle caselle le lettere sono comandi
    if (e->key == TB_KEY_ENTER) { invio(); return 0; }
    if (e->key == TB_KEY_ESC) { if (S.occupato) { S.ferma = 1; stato(ARANCIO, TR("Fermo…", "Stopping…")); } return 0; }
    if (e->ch >= '1' && e->ch <= '4') { cambia_scheda(e->ch - '1'); return 0; }
    if (e->ch == 'q') return 1;
    if (e->ch == 'm') { S.menu = 1; S.menu_sel = S.mod; return 0; }
    if (e->ch == '[') { cambia_strato_a(S.strato - 1); return 0; }
    if (e->ch == ']') { cambia_strato_a(S.strato + 1); return 0; }
    if (e->ch == 'd') {
        char p[P]; percorso_sae(S.mod, S.strato, p, sizeof p);
        if (pt_esiste(p)) stato(TENUE, TR("Lo SAE dello strato %d c'e' gia'.", "The SAE of layer %d is already here."), S.strato);
        else if (libero()) avvia(LAV_SCARICA_SAE);
        return 0;
    }
    if (e->ch == 'c') { azione_carica(); return 0; }
    if (e->ch == 's' && S.tab != SC_STEERING) { a_steering(feature_scelta()); return 0; }
    if (e->ch == 'v' && S.tab != SC_ESPLORA) { a_esplora(feature_scelta()); return 0; }
    if (e->ch == '/' || e->ch == 'e') { S.fuoco[S.tab] = 0; if (S.tab == SC_ESPLORA) S.fuoco[3] = 1; return 0; }
    if (e->key == TB_KEY_PGUP) { muovi(S.tab == SC_ACCENDE ? -S.righe_vis : -10); return 0; }
    if (e->key == TB_KEY_PGDN) { muovi(S.tab == SC_ACCENDE ? S.righe_vis : 10); return 0; }
    if (e->key == TB_KEY_ARROW_UP) { if (S.tab == SC_ACCENDE) S.fuoco[0] = 2; muovi(-1); return 0; }
    if (e->key == TB_KEY_ARROW_DOWN) { if (S.tab == SC_ACCENDE) S.fuoco[0] = 2; muovi(1); return 0; }
    switch (S.tab) {
    case SC_ACCENDE:
        if (e->key == TB_KEY_ARROW_LEFT) { S.fuoco[0] = 1; scegli_token(S.sel_tok - 1); }
        else if (e->key == TB_KEY_ARROW_RIGHT) { S.fuoco[0] = 1; scegli_token(S.sel_tok + 1); }
        else if (e->key == TB_KEY_HOME) scegli_riga(0);
        else if (e->key == TB_KEY_END && S.an) scegli_riga(S.an->n_righe - 1);
        // sul token scelto: Spazio/f prende la sua feature piu' forte
        else if ((e->ch == 'f' || e->key == TB_KEY_SPACE) && S.an && S.sel_tok >= 0) {
            int f = S.an->idx[S.sel_tok * S.an->k];
            for (int r = 0; r < S.an->n_righe; r++) if (S.an->righe[r].f == f) { scegli_riga(r); break; }
        }
        break;
    case SC_CONFRONTA:
        if (e->key == TB_KEY_ARROW_LEFT) S.fuoco[1] = 3;
        else if (e->key == TB_KEY_ARROW_RIGHT) S.fuoco[1] = 4;
        break;
    case SC_STEERING:
        if (S.fuoco[2] == 1 && (e->key == TB_KEY_ARROW_LEFT || e->key == TB_KEY_ARROW_RIGHT || e->key == TB_KEY_SPACE || e->ch == ' '))
            S.modo = (S.modo + (e->key == TB_KEY_ARROW_LEFT ? 2 : 1)) % 3;
        break;
    case SC_ESPLORA:
        if (S.fuoco[3] == 0 && (e->key == TB_KEY_ARROW_LEFT || e->key == TB_KEY_ARROW_RIGHT)) corpus_scegli(e->key == TB_KEY_ARROW_LEFT ? -1 : 1);
        else if (e->ch == 'i') azione_indice();
        else if (e->ch == 'n') azione_nome();
        break;
    }
    return 0;
}

// ------------------------------------------------------------------ avvio
static void cartelle(const char *dati) {
    if (dati) snprintf(S.dir_dati, P, "%s", dati);
    else {
        const char *x = getenv("XDG_DATA_HOME"), *h = getenv("HOME");
        if (x && *x) snprintf(S.dir_dati, P, "%s/sonda", x);
        else snprintf(S.dir_dati, P, "%s/.local/share/sonda", h ? h : ".");
    }
    pt_crea_cartella(S.dir_dati);
    if (!*S.dir_modelli) snprintf(S.dir_modelli, P, "%s/modelli", S.dir_dati);
    if (!*S.dir_sae) snprintf(S.dir_sae, P, "%s/sae", S.dir_dati);
    snprintf(S.dir_nomi, P, "%s/nomi", S.dir_dati);
    snprintf(S.dir_indici, P, "%s/indici", S.dir_dati);
    snprintf(S.dir_corpus, P, "%s/corpus", S.dir_dati);
    snprintf(S.file_etichette, P, "%s/etichette.json", S.dir_dati);
    snprintf(S.file_conf, P, "%s/sonda-terminale.conf", S.dir_dati);
    // le frasi di esempio stanno accanto al programma (o nella cartella dei dati)
    char exe[P];
    if (pt_cartella_exe(exe, sizeof exe)) snprintf(S.file_corpus, P, "%s/corpus.txt", exe);
    if (!pt_esiste(S.file_corpus)) snprintf(S.file_corpus, P, "%s/corpus.txt", S.dir_dati);
}

#define ESEMPIO_A TR("Sono frustrato, non funziona niente.\nHo provato mille volte e continua a darmi errore, basta!\nChe nervi, ancora questa stampante bloccata.\nI'm so frustrated, nothing works and I've tried everything.\nUgh, it crashed again for the third time today.", \
                     "I'm so frustrated, nothing works and I've tried everything.\nI tried a thousand times and it keeps failing, enough!\nUgh, the printer is jammed again.\nThis is driving me crazy, it never works.\nUgh, it crashed again for the third time today.")
#define ESEMPIO_B TR("Sono tranquillo, funziona tutto.\nHo provato una volta ed e' andato subito, perfetto.\nChe bello, la stampante ha stampato al primo colpo.\nI'm calm, everything works and I'm happy with it.\nIt ran smoothly again for the third time today.", \
                     "I'm calm, everything works and I'm happy with it.\nI tried once and it worked right away, perfect.\nGreat, the printer printed on the first try.\nThis is so relaxing, it always works.\nIt ran smoothly again for the third time today.")

int main(int argc, char **argv) {
    const char *dati = NULL, *testo = NULL; int lingua = -1, mod = -1, strato = -1, subito = 0, scheda = 1;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(a, "--modelli") && v) { snprintf(S.dir_modelli, P, "%s", v); i++; }
        else if (!strcmp(a, "--sae") && v) { snprintf(S.dir_sae, P, "%s", v); i++; }
        else if (!strcmp(a, "--dati") && v) { dati = v; i++; }
        else if (!strcmp(a, "--modello") && v) { mod = atoi(v); i++; }
        else if (!strcmp(a, "--strato") && v) { strato = atoi(v); i++; }
        else if (!strcmp(a, "--testo") && v) { testo = v; i++; }
        else if (!strcmp(a, "--scheda") && v) { scheda = atoi(v); i++; }
        else if (!strcmp(a, "--lingua") && v) { lingua = !strcmp(v, "en"); i++; }
        else if (!strcmp(a, "--analizza")) subito = 1;
        else if (!strcmp(a, "-h") || !strcmp(a, "--help")) {
            printf("sonda [--modello N] [--strato S] [--testo \"...\"] [--analizza] [--scheda 1-4] [--modelli DIR] [--sae DIR] [--dati DIR] [--lingua it|en]\n");
            for (int k = 0; k < N_CAT; k++) printf("  %d  %s\n", k, CAT[k].nome);
            return 0;
        }
    }
    pt_inglese = lingua >= 0 ? lingua : !pt_sistema_italiano();
    cartelle(dati);
    pthread_mutex_init(&S.mx, NULL); pthread_mutex_init(&S.mx_m, NULL);
    S.mod_caricato = -1; S.nomi_mod = -1; S.sel_tok = -1; S.sel_f = -1; S.f4 = -1; S.ix_mod = -1; S.es_f = -2; S.sugg_gen = -1; S.autocarica_mod = -1;
    S.mod = 0; S.strato = CAT[0].strato_base;
    { FILE *f = pt_fopen(S.file_conf, "r");
      if (f) { char r[400]; while (fgets(r, sizeof r, f)) { sscanf(r, "modello=%d", &S.mod); sscanf(r, "strato=%d", &S.strato);
                                                         if (!strncmp(r, "corpus=", 7)) { r[strcspn(r, "\r\n")] = 0; snprintf(S.corpus, sizeof S.corpus, "%s", r + 7); } }
               fclose(f); } }
    if (mod >= 0 && mod < N_CAT) { S.mod = mod; S.strato = strato >= 0 ? strato : CAT[mod].np_modello ? CAT[mod].np_strato : CAT[mod].strato_base; }
    else if (strato >= 0) S.strato = strato;
    if (S.mod < 0 || S.mod >= N_CAT) S.mod = 0;
    if (S.strato < 0 || S.strato >= CAT[S.mod].strati) S.strato = CAT[S.mod].strato_base;
    if (*S.corpus && !corpus_presente(S.corpus)) S.corpus[0] = 0;
    etichette_carica(&S.et, S.file_etichette);
    // caselle
    campo_metti(&S.frase, testo ? testo : TR("Oggi al mercato il tonno rosso costava 38 euro al chilo, una follia.", "Today at the market the red tuna cost 38 euros per kilo, madness."));
    S.ga.multi = S.gb.multi = 1; campo_metti(&S.ga, ESEMPIO_A); campo_metti(&S.gb, ESEMPIO_B); S.ga.cur = S.gb.cur = 0;
    S.quante.num = 1; campo_metti(&S.quante, "10");
    campo_metti(&S.prompt, TR("Oggi in pescheria ho visto", "Today at the fish market I saw"));
    S.feat3.num = 1; campo_metti(&S.feat3, "1790");
    S.forza.num = 2; campo_metti(&S.forza, TR("0,3", "0.3"));
    S.ntok.num = 1; campo_metti(&S.ntok, "40");
    S.temp.num = 2; campo_metti(&S.temp, "0");
    S.seme.num = 1; campo_metti(&S.seme, "0");
    S.feat4.num = 1;
    S.fuoco[1] = 3; S.fuoco[2] = 0; S.fuoco[3] = 1;
    stato(TENUE, TR("Premi Invio per caricare %s e analizzare la frase.", "Press Enter to load %s and analyze the sentence."), CAT[S.mod].nome);

    if (tb_init() != TB_OK) { fprintf(stderr, "sonda: serve un terminale\n"); return 1; }
    tb_set_output_mode(TB_OUTPUT_TRUECOLOR);
    tb_set_input_mode(TB_INPUT_ESC | TB_INPUT_MOUSE);
    cambia_scheda(scheda - 1);
    if (subito) azione_analizza();
    int esci = 0;
    while (!esci) {
        // risultati pronti dal lavoratore
        pthread_mutex_lock(&S.mx);
        Analisi *nuova = S.nuova; S.nuova = NULL;
        Confronto *cn = S.conf_nuovo; S.conf_nuovo = NULL;
        Indice *ixn = S.ix_nuovo; S.ix_nuovo = NULL;
        char *nome = S.nome_nuovo; S.nome_nuovo = NULL;
        int web = S.web_pronto; S.web_pronto = 0;
        int np = S.nomi_pronti; S.nomi_pronti = 0;
        if (np) { nomi_libera(&S.nomi); S.nomi = S.nomi_nuovi; S.nomi_mod = np - 1; }
        pthread_mutex_unlock(&S.mx);
        if (nuova) {
            Analisi *vecchia = S.an; S.an = nuova;
            if (vecchia) {
                for (int i = 0; i < vecchia->n; i++) free(vecchia->pezzi[i]);
                free(vecchia->pezzi); free(vecchia->idx); free(vecchia->val); free(vecchia->righe); free(vecchia);
            }
            S.scroll = 0; scegli_riga(0);
            S.sel_tok = nuova->n_righe ? nuova->righe[0].pos : 0;
            if (S.fuoco[0] == 0) S.fuoco[0] = 2;
        }
        if (cn) {
            if (S.conf) { free(S.conf->r[0]); free(S.conf->r[1]); free(S.conf); }
            S.conf = cn; memset(S.lc, 0, sizeof S.lc);
            if (S.fuoco[1] < 3) S.fuoco[1] = 3;
        }
        if (ixn) {
            if (S.ixn_mod == S.mod && S.ixn_strato == S.strato && !strcmp(S.ixn_corpus, S.corpus)) {
                indice_libera(S.ix); S.ix = ixn; S.ix_mod = S.mod; S.ix_strato = S.strato; snprintf(S.ix_corpus, sizeof S.ix_corpus, "%s", S.corpus); S.ix_gen++;
                S.lsugg.sel = S.lsugg.scroll = 0;
            } else { indice_libera(ixn); S.ix_mod = -1; }
        }
        if (nome) {
            if (S.nome_f == S.f4) { campo_metti(&S.etich, nome); S.fuoco[3] = 2; }
            free(nome);
        }
        if (web) { snprintf(S.corpus, sizeof S.corpus, "web"); salva_conf(); corpora_aggiorna(); }
        if (S.mod_caricato >= 0) prepara_nomi(S.mod_caricato);
        // nella scheda Esplora, con un indice pronto, il modello si carica da solo (serve per gli esempi)
        if (S.tab == SC_ESPLORA && S.ix && !S.occupato && !(S.m && S.mod_caricato == S.mod) && S.autocarica_mod != S.mod) {
            S.autocarica_mod = S.mod; azione_carica();
        }
        disegna();
        struct tb_event e;
        int r = tb_peek_event(&e, 120);
        if (r == TB_OK) esci = evento(&e);
        while (!esci && tb_peek_event(&e, 0) == TB_OK) esci = evento(&e);
    }
    tb_shutdown();
    return 0;
}
