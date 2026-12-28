#include "motore.h"
#include "steering.h"

#include "llama.h"
#include "ggml.h"
#include "ggml-backend.h"
#include "gguf.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "piattaforma.h"

#define N_CTX 2048

// registro per le prove: si attiva con la variabile d'ambiente SONDA_LOG=percorso
static void registra(const char *fmt, ...) {
    const char *p = getenv("SONDA_LOG");
    if (!p) return;
    FILE *f = fopen(p, "a"); if (!f) return;
    va_list a; va_start(a, fmt); vfprintf(f, fmt, a); va_end(a);
    fputc('\n', f); fclose(f);
}

typedef struct {
    char nome[32];      // tensore da catturare ("l_out-14"); vuoto = nessuno
    float *dati;
    int n_embd, n_token, max_token;
    double *somme; int da, a, presi;   // fascia di strati: si somma solo l'ultimo token di ognuno
} Cattura;

// Modifica durante la generazione: llama.cpp si ferma dopo lo strato, noi cambiamo i vettori,
// lui riparte dagli strati sopra con quelli cambiati (serve a "spegnere" una feature).
typedef struct {
    char nome[32];
    MotoreModifica fn; void *ud;
    int pos;                 // posizione del primo token del prossimo blocco
    float *buf; size_t cap;
    const float *dir;
    float forza;
    int durata, passo, dim;
    MotoreOperazione op;
    int fascia, da, a;       // DwarfStar: dir ha una riga per strato e si interviene da..a
} Modifica;

// "l_out-16" -> 16, altrimenti -1
static int strato_di(const char *nome) {
    if (strncmp(nome, "l_out-", 6) || nome[6] < '0' || nome[6] > '9') return -1;
    char *fine; long il = strtol(nome + 6, &fine, 10);
    return *fine ? -1 : (int)il;
}

struct Motore {
    struct llama_model *model;
    struct llama_context *ctx;      // per leggere gli strati (col gancio)
    struct llama_context *gen;      // per generare: il gancio interviene solo con una modifica attiva
    const struct llama_vocab *vocab;
    int n_embd, n_strati, n_vocab;
    char desc[128];
    ggml_backend_dev_t dispositivi[2]; // la lista esplicita vuota forza la CPU
    int blocchi_gpu;
    char calcolo[256];
    Cattura cat;
    Modifica mod;
    const char *inizio;             // primo pezzo della risposta scelto da chi usa Sonda
    int32_t prefisso[N_CTX];
    int n_prefisso;
};

static bool gancio_gen(struct ggml_tensor *t, bool ask, void *ud) {
    Modifica *g = (Modifica *)ud;
    int il = g->fascia ? strato_di(t->name) : -1;
    int mio = g->fascia ? il >= g->da && il <= g->a : !strcmp(t->name, g->nome);
    if ((!g->fn && !g->dir) || !mio) return !ask;
    if (ask) return true;
    if (t->type != GGML_TYPE_F32 || !ggml_is_contiguous(t) || t->ne[0] != g->dim) return true;
    int d = (int)t->ne[0], n = (int)t->ne[1];
    size_t byte = (size_t)n * d * sizeof(float);
    if (byte > g->cap) { free(g->buf); g->buf = malloc(byte); g->cap = g->buf ? byte : 0; if (!g->buf) return true; }
    ggml_backend_tensor_get(t, g->buf, 0, byte);
    if (g->dir) {
        float scala = g->durata ? forza_iniziale(g->forza, g->passo, g->durata) : g->forza;
        const float *dir = g->fascia ? g->dir + (size_t)il * d : g->dir;
        if (g->op == MOTORE_SOMMA) aggiungi_direzione(g->buf, n, d, dir, scala);
        else attenua_direzione(g->buf, n, d, dir, scala);
        if (g->fascia) registra("steering: strato=%d passo=%d n=%d forza=%.6f", il, g->passo, n, scala);
        else registra("steering: passo=%d n=%d forza=%.6f", g->passo, n, scala);
    } else g->fn(g->buf, n, d, g->pos, g->ud);
    ggml_backend_tensor_set(t, g->buf, 0, byte);
    g->pos += n;
    return true;
}

void motore_modifica(Motore *m, int strato, MotoreModifica fn, void *ud) {
    snprintf(m->mod.nome, sizeof m->mod.nome, "l_out-%d", strato);
    m->mod.ud = ud; m->mod.pos = 0;
    m->mod.fn = fn; m->mod.dir = NULL; m->mod.dim = m->n_embd; m->mod.fascia = 0;
}

void motore_direzione(Motore *m, int strato, const float *dir, MotoreOperazione op, float forza, int durata) {
    motore_modifica(m, strato, NULL, NULL);
    if (!dir || forza == 0 || durata < 0) return;
    m->mod.dir = dir;
    m->mod.op = op;
    m->mod.forza = forza;
    m->mod.durata = durata;
}

void motore_dwarfstar(Motore *m, int da, int a, const float *dirs, float forza, int durata) {
    motore_modifica(m, da, NULL, NULL);
    if (!dirs || forza == 0 || durata < 0 || da < 0 || a < da || a >= m->n_strati) return;
    m->mod.dir = dirs;
    m->mod.op = MOTORE_PROIEZIONE;
    m->mod.forza = forza;
    m->mod.durata = durata;
    m->mod.fascia = 1; m->mod.da = da; m->mod.a = a;
}

void motore_inizio(Motore *m, const char *testo) { m->inizio = testo; }

static bool gancio(struct ggml_tensor *t, bool ask, void *ud) {
    Cattura *c = (Cattura *)ud;
    if (c->somme) {
        int il = strato_di(t->name);
        if (il < c->da || il > c->a) return !ask;
        if (ask) return true;
        if (t->type != GGML_TYPE_F32 || t->ne[0] != c->n_embd) return true;
        size_t riga = (size_t)c->n_embd * sizeof(float);
        ggml_backend_tensor_get(t, c->dati, (size_t)(t->ne[1] - 1) * riga, riga);
        double *s = c->somme + (size_t)il * c->n_embd;
        for (int i = 0; i < c->n_embd; i++) s[i] += c->dati[i];
        c->presi++;
        return il < c->a;   // oltre la fascia non serve calcolare
    }
    if (!c->nome[0]) return false;
    if (ask) return strcmp(t->name, c->nome) == 0;
    if (strcmp(t->name, c->nome) != 0 || t->type != GGML_TYPE_F32 || !c->dati) return true;
    int n = (int)t->ne[1];
    if (c->n_token + n > c->max_token) n = c->max_token - c->n_token;
    if (n > 0) {
        ggml_backend_tensor_get(t, c->dati + (size_t)c->n_token * c->n_embd, 0, (size_t)n * c->n_embd * sizeof(float));
        c->n_token += n;
    }
    // Preso lo strato che serve, gli strati sopra non servono: false = llama.cpp si ferma qui
    // (con lo strato 14 di 28 il conto costa la meta'). SONDA_TUTTO=1 li calcola tutti, per le prove.
    static int tutto = -1;
    if (tutto < 0) tutto = getenv("SONDA_TUTTO") != NULL;
    return tutto;
}

static void silenzio(enum ggml_log_level l, const char *s, void *u) {
    (void)u;
    if (l >= GGML_LOG_LEVEL_ERROR) pt_debug(s);
}

static int core_fisici(void) { return pt_core_fisici(); }

static int solo_cpu(void) {
    const char *v = getenv("SONDA_CUDA");
    return v && !strcmp(v, "0");
}

static void carica_backend(void) {
    char dir[1200];
    if (!pt_cartella_exe(dir, sizeof dir)) return;
    ggml_backend_load_all_from_path(dir);
    if (solo_cpu() || ggml_backend_reg_by_name("CUDA")) return;
    // Evita di caricare centinaia di MB sui PC senza driver NVIDIA.
    void *driver = pt_driver_nvidia();
    if (!driver) { registra("CUDA: driver NVIDIA assente"); return; }
    char cuda[1300]; snprintf(cuda, sizeof cuda, "%s" PT_SEP_S "cuda", dir);
    void *plugin = pt_precarica_cuda(cuda);
    ggml_backend_load_all_from_path(cuda);   // controlla l'ABI e conserva il proprio riferimento
    if (!ggml_backend_reg_by_name("CUDA")) registra("CUDA: modulo non disponibile in %s", cuda);
    pt_libera_libreria(plugin);
    pt_libera_libreria(driver);
}

static ggml_backend_dev_t scegli_cuda(size_t *libera) {
    *libera = 0;
    ggml_backend_reg_t reg = ggml_backend_reg_by_name("CUDA");
    if (!reg || solo_cpu()) return NULL;
    ggml_backend_dev_t scelta = NULL;
    for (size_t i = 0; i < ggml_backend_reg_dev_count(reg); i++) {
        ggml_backend_dev_t d = ggml_backend_reg_dev_get(reg, i);
        size_t disponibile = 0, totale = 0;
        ggml_backend_dev_memory(d, &disponibile, &totale);
        registra("CUDA: %s, %zu MiB disponibili su %zu", ggml_backend_dev_description(d),
                 disponibile >> 20, totale >> 20);
        if (disponibile > *libera) { scelta = d; *libera = disponibile; }
    }
    return scelta;
}

// llama.cpp sposta prima gli ultimi blocchi, poi l'uscita. Legge solo i metadati GGUF.
int motore_strati_gpu(const char *percorso, size_t libera) {
    struct gguf_context *g = gguf_init_from_file(percorso, (struct gguf_init_params){.no_alloc = true});
    if (!g) return 0;
    size_t blocchi[128] = {0}, ingresso = 0, uscita = 0;
    int n = 0;
    for (int64_t i = 0; i < gguf_get_n_tensors(g); i++) {
        const char *nome = gguf_get_tensor_name(g, i);
        size_t byte = gguf_get_tensor_size(g, i);
        int j;
        if (sscanf(nome, "blk.%d.", &j) == 1 && j >= 0 && j < 128) {
            blocchi[j] += byte;
            if (j >= n) n = j + 1;
        } else if (!strcmp(nome, "token_embd.weight")) ingresso = byte;
        else if (!strcmp(nome, "output.weight")) uscita = byte;
    }
    gguf_free(g);
    // Spazio per due contesti, cache, buffer ed encoder SAE (1 GiB sul modello a 36 strati).
    size_t riserva = (size_t)(n == 36 ? 2560 : 1536) << 20;
    if (!n || libera <= riserva) return 0;
    size_t budget = libera - riserva;
    int k = 0;
    while (k < n && blocchi[n-1-k] <= budget) {
        budget -= blocchi[n-1-k]; k++;
    }
    if (k == n && (uscita ? uscita : ingresso) <= budget) k++;
    return k;
}

static MotoreAvanza avanza_fn; static void *avanza_ud;
void motore_avanzamento(MotoreAvanza fn, void *ud) { avanza_fn = fn; avanza_ud = ud; }
static bool avanza_llama(float x, void *ud) { (void)ud; if (avanza_fn) avanza_fn(x, avanza_ud); return true; }

static Motore *apri_su(const char *percorso, ggml_backend_dev_t gpu, int strati,
                      char *errore, int n_errore) {
    Motore *m = calloc(1, sizeof *m);
    if (!m) { snprintf(errore, n_errore, TR("Memoria insufficiente", "Not enough memory")); return NULL; }
    m->dispositivi[0] = gpu;
    m->blocchi_gpu = strati;
    struct llama_model_params mp = llama_model_default_params();
    mp.devices = m->dispositivi;
    mp.n_gpu_layers = strati;
    mp.split_mode = LLAMA_SPLIT_MODE_NONE;
    mp.main_gpu = 0;
    mp.progress_callback = avanza_llama;
    m->model = llama_model_load_from_file(percorso, mp);
    if (avanza_fn) avanza_fn(-1, avanza_ud);   // pesi letti: ora i contesti
    if (!m->model) { snprintf(errore, n_errore, TR("Non riesco a caricare il modello:\n%s", "Could not load the model:\n%s"), percorso); free(m); return NULL; }
    m->vocab = llama_model_get_vocab(m->model);
    m->n_embd = llama_model_n_embd(m->model);
    m->n_strati = llama_model_n_layer(m->model);
    m->n_vocab = llama_vocab_n_tokens(m->vocab);
    llama_model_desc(m->model, m->desc, sizeof m->desc);

    struct llama_context_params cp = llama_context_default_params();
    cp.offload_kqv = cp.op_offload = gpu != NULL;
    cp.n_ctx = N_CTX; cp.n_batch = N_CTX; cp.n_ubatch = 512;
    int core = core_fisici();
    cp.n_threads = core; cp.n_threads_batch = core;
    cp.cb_eval = gancio_gen; cp.cb_eval_user_data = &m->mod;   // inerte finche' non c'e' una modifica
    m->gen = llama_init_from_model(m->model, cp);
    m->cat.n_embd = m->n_embd;
    cp.cb_eval = gancio; cp.cb_eval_user_data = &m->cat;
    cp.n_ctx = 1024; cp.n_batch = 1024;
    if (m->gen) m->ctx = llama_init_from_model(m->model, cp);
    if (!m->ctx || !m->gen) { snprintf(errore, n_errore, TR("Non riesco a creare il contesto", "Could not create the context")); motore_chiudi(m); return NULL; }
    if (!gpu) snprintf(m->calcolo, sizeof m->calcolo, "CPU");
    else if (strati > m->n_strati)
        snprintf(m->calcolo, sizeof m->calcolo, "CUDA · %s", ggml_backend_dev_description(gpu));
    else snprintf(m->calcolo, sizeof m->calcolo, "CUDA + CPU · %s · %d/%d strati su GPU",
                  ggml_backend_dev_description(gpu), strati, m->n_strati);
    return m;
}

Motore *motore_apri(const char *percorso, char *errore, int n_errore) {
    static int iniz = 0;
    if (!iniz) {
        llama_log_set(silenzio, NULL);
        carica_backend();
        llama_backend_init();
        iniz = 1;
    }
    if (!ggml_backend_dev_by_type(GGML_BACKEND_DEVICE_TYPE_CPU)) {
        snprintf(errore, n_errore, TR("Manca il motore di calcolo (file ggml-cpu-*.dll accanto a Sonda.exe)", "The compute engine is missing (ggml-cpu-* files next to Sonda)"));
        return NULL;
    }
    size_t libera;
    ggml_backend_dev_t gpu = scegli_cuda(&libera);
    int strati = gpu ? motore_strati_gpu(percorso, libera) : 0;
    Motore *m = NULL;
    // Se la VRAM disponibile è cambiata, riprova con meno blocchi, poi solo CPU.
    for (int i = 0; strati > 0 && i < 2; i++, strati /= 2) {
        registra("CUDA: provo %d blocchi (uscita inclusa se possibile)", strati);
        m = apri_su(percorso, gpu, strati, errore, n_errore);
        if (m) break;
        registra("CUDA: caricamento non riuscito: %s", errore);
    }
    if (!m) {
        m = apri_su(percorso, NULL, 0, errore, n_errore);
        if (m && gpu) snprintf(m->calcolo, sizeof m->calcolo, "CPU · CUDA non utilizzabile per questo modello");
    }
    if (m) { registra("Modello: %s", m->calcolo); if (n_errore) errore[0] = 0; }
    return m;
}

const char *motore_calcolo(const Motore *m) { return m->calcolo; }
int motore_blocchi_gpu(const Motore *m) { return m->blocchi_gpu; }
ggml_backend_dev_t motore_gpu(const Motore *m) { return m->dispositivi[0]; }

void motore_chiudi(Motore *m) {
    if (!m) return;
    if (m->ctx) llama_free(m->ctx);
    if (m->gen) llama_free(m->gen);
    llama_model_free(m->model);
    free(m->mod.buf);
    free(m);
}

int motore_n_strati(const Motore *m) { return m->n_strati; }
int motore_n_embd(const Motore *m) { return m->n_embd; }
const char *motore_descrizione(const Motore *m) { return m->desc; }

int motore_tokenizza(Motore *m, const char *testo, int32_t *tok, int max) {
    int n = llama_tokenize(m->vocab, testo, (int)strlen(testo), tok, max, true, false);
    if (n >= 0) return n;
    // testo piu' lungo di max token: si tengono i primi max (prima il testo veniva perso tutto)
    int32_t *t = malloc(sizeof(int32_t) * -n);
    n = llama_tokenize(m->vocab, testo, (int)strlen(testo), t, -n, true, false);
    if (n < 0) { free(t); return 0; }
    if (n > max) n = max;
    memcpy(tok, t, sizeof(int32_t) * n); free(t);
    return n;
}

int motore_pezzo(Motore *m, int32_t tok, char *buf, int n) {
    int k = llama_token_to_piece(m->vocab, tok, buf, n - 1, 0, false);
    if (k < 0) k = 0;
    buf[k] = 0;
    return k;
}

static void pulisci(struct llama_context *c) { llama_memory_clear(llama_get_memory(c), true); }

int motore_vocabolario(const Motore *m) { return m->n_vocab; }
int motore_fine(const Motore *m, int32_t id) { return llama_vocab_is_eog(m->vocab, id); }
int motore_voce(const Motore *m, int32_t id, char *buf, int cap) {
    return llama_token_to_piece(m->vocab, id, buf, cap, 0, true);
}

// Il prompt si tokenizza da solo. I token scelti si passano per ID: concatenare
// il testo e ritokenizzarlo potrebbe fondere due token o perdere un byte UTF-8.
int motore_contesto(void) { return N_CTX; }
const int32_t *motore_input(Motore *m) { return m->prefisso; }
const float *motore_prevedi(Motore *m, const char *prompt, const int32_t *scelte,
                            int n_scelte, int *usati) {
    int32_t tok[N_CTX];
    *usati = 0;
    if (n_scelte < 0 || n_scelte >= N_CTX) return NULL;
    int n = llama_tokenize(m->vocab, prompt, (int)strlen(prompt), tok, N_CTX, true, false);
    if (n <= 0 || n + n_scelte > N_CTX) return NULL;
    for (int i = 0; i < n_scelte; i++) {
        if (scelte[i] < 0 || scelte[i] >= m->n_vocab) return NULL;
        tok[n++] = scelte[i];
    }
    *usati = n;
    int da = m->n_prefisso;
    if (!da || da >= n || memcmp(tok, m->prefisso, da * sizeof *tok)) {
        pulisci(m->gen);
        m->mod.fn = NULL; m->mod.dir = NULL;
        llama_set_adapter_cvec(m->gen, NULL, 0, m->n_embd, 0, 0);
        da = 0;
    }
    m->n_prefisso = 0;
    if (llama_decode(m->gen, llama_batch_get_one(tok + da, n - da))) return NULL;
    memcpy(m->prefisso, tok, n * sizeof *tok);
    m->n_prefisso = n;
    return llama_get_logits_ith(m->gen, -1);
}

float *motore_leggi(Motore *m, const int32_t *tok, int n_tok, int strato) {
    if (n_tok <= 0 || n_tok > 1024 || strato < 0 || strato >= m->n_strati) return NULL;
    pulisci(m->ctx);
    Cattura *c = &m->cat;
    c->dati = calloc((size_t)n_tok * m->n_embd, sizeof(float));
    c->n_token = 0; c->max_token = n_tok;
    snprintf(c->nome, sizeof c->nome, "l_out-%d", strato);
    int r = llama_decode(m->ctx, llama_batch_get_one((int32_t *)tok, n_tok));
    c->nome[0] = 0;
    float *out = c->dati; c->dati = NULL;
    if (r != 0 || c->n_token != n_tok) { free(out); return NULL; }
    return out;
}

int motore_leggi_fascia(Motore *m, const int32_t *tok, int n_tok, int da, int a, double *somme) {
    // un blocco solo (n_ubatch 512): l'ultima riga e' davvero l'ultimo token
    if (n_tok <= 0 || n_tok > 512 || da < 0 || a < da || a >= m->n_strati) return 0;
    pulisci(m->ctx);
    Cattura *c = &m->cat;
    c->dati = malloc(sizeof(float) * m->n_embd);
    if (!c->dati) return 0;
    c->da = da; c->a = a; c->presi = 0; c->somme = somme;
    int r = llama_decode(m->ctx, llama_batch_get_one((int32_t *)tok, n_tok));
    c->somme = NULL; free(c->dati); c->dati = NULL;
    return r == 0 && c->presi == a - da + 1;
}

// ---------------------------------------------------------------- generazione
// Il testo iniziale della risposta va in coda al prompt: fa parte del prefill, a forza piena.
// Come in DwarfStar i segni speciali (</think> ecc.) valgono come tali.
static int accoda_inizio(Motore *m, int32_t *tok, int n, int max) {
    if (n <= 0 || !m->inizio || !*m->inizio) return n;
    int k = llama_tokenize(m->vocab, m->inizio, (int)strlen(m->inizio), tok + n, max - n, false, true);
    return k <= 0 ? -1 : n + k;
}

static uint32_t xorshift(uint32_t *s) { uint32_t x = *s; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return *s = x ? x : 1; }

typedef struct { float p; int id; } Cand;
static int per_p(const void *a, const void *b) { float x = ((const Cand *)a)->p, y = ((const Cand *)b)->p; return x < y ? 1 : x > y ? -1 : 0; }

// Come Hugging Face: penalita' di ripetizione su tutti i token gia' visti (prompt compreso),
// poi o la parola piu' probabile, o temperatura + top_p 0,95.
static int32_t scegli(Motore *m, float *logit, const int32_t *visti, int n_visti, float temp, float pen, uint32_t *rng) {
    if (pen != 1.0f) {
        for (int i = 0; i < n_visti; i++) {
            float *l = &logit[visti[i]];
            if (*l > 1e30f || *l < -1e30f) continue;
            *l = *l > 0 ? *l / pen : *l * pen;   // visti[] e' gia' senza doppioni
        }
    }
    int best = 0;
    for (int i = 1; i < m->n_vocab; i++) if (logit[i] > logit[best]) best = i;
    if (temp <= 0) return best;
    Cand *c = malloc(sizeof(Cand) * m->n_vocab);
    double z = 0;
    for (int i = 0; i < m->n_vocab; i++) { c[i].id = i; c[i].p = expf((logit[i] - logit[best]) / temp); z += c[i].p; }
    for (int i = 0; i < m->n_vocab; i++) c[i].p /= (float)z;
    qsort(c, m->n_vocab, sizeof(Cand), per_p);
    double cum = 0; int n = 0;
    while (n < m->n_vocab && cum < 0.95) cum += c[n++].p;
    double r = (xorshift(rng) / 4294967296.0) * cum, a = 0;
    int scelto = c[n - 1].id;
    for (int i = 0; i < n; i++) { a += c[i].p; if (r < a) { scelto = c[i].id; break; } }
    free(c);
    return scelto;
}

// I pezzi dei token possono spezzare un carattere UTF-8 (succede col cinese):
// si accumulano i byte e si manda fuori solo la parte completa.
static int utf8_completo(const char *s, int n) {
    int i = n;
    while (i > 0 && i > n - 4 && ((unsigned char)s[i - 1] & 0xC0) == 0x80) i--;
    if (i == 0) return 0;
    unsigned char c = (unsigned char)s[i - 1];
    int need = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1;
    return (n - (i - 1) >= need) ? n : i - 1;
}

static int genera_tok(Motore *m, int32_t *tok, int n, int strato, const float *vettore,
                      int max_nuovi, float temperatura, uint32_t seme, float penalita,
                      MotorePezzo su_pezzo, void *ud, volatile int *stop);

int motore_genera(Motore *m, const char *prompt, int strato, const float *vettore,
                  int max_nuovi, float temperatura, uint32_t seme, float penalita,
                  MotorePezzo su_pezzo, void *ud, volatile int *stop) {
    int32_t *tok = malloc(sizeof(int32_t) * N_CTX);
    int n = motore_tokenizza(m, prompt, tok, N_CTX - max_nuovi - 1);
    n = accoda_inizio(m, tok, n, N_CTX - max_nuovi - 1);
    if (n <= 0) { m->mod.dir = NULL; free(tok); return -1; }
    return genera_tok(m, tok, n, strato, vettore, max_nuovi, temperatura, seme, penalita, su_pezzo, ud, stop);
}

// Template ufficiale Qwen3 a turno singolo, senza ragionamento esplicito.
// I token di controllo si interpretano solo nel template, mai nel testo dell'utente.
int motore_tokenizza_qwen3(Motore *m, const char *testo, int32_t *tok, int max) {
    const char *parti[] = {"<|im_start|>user\n", testo, "<|im_end|>\n<|im_start|>assistant\n<think>\n\n</think>\n\n"};
    int n = 0;
    for (int i = 0; i < 3; i++) {
        if (n >= max) return -1;
        int k = llama_tokenize(m->vocab, parti[i], (int)strlen(parti[i]), tok + n, max - n, false, i != 1);
        if (k <= 0) return -1;
        n += k;
    }
    return n;
}

int motore_genera_qwen3(Motore *m, const char *prompt, int strato, const float *vettore,
                         int max_nuovi, float temperatura, uint32_t seme, float penalita,
                         MotorePezzo su_pezzo, void *ud, volatile int *stop) {
    int32_t *tok = malloc(sizeof(int32_t) * N_CTX);
    int n = tok ? motore_tokenizza_qwen3(m, prompt, tok, N_CTX - max_nuovi - 1) : -1;
    n = accoda_inizio(m, tok, n, N_CTX - max_nuovi - 1);
    if (n <= 0) { m->mod.dir = NULL; free(tok); return -1; }
    return genera_tok(m, tok, n, strato, vettore, max_nuovi, temperatura, seme, penalita, su_pezzo, ud, stop);
}

// Per i modelli "istruiti": la domanda passa dal modello di conversazione del GGUF
// (i segni speciali <|im_start|> ecc. vanno letti come tali). Risposta in out, troncata a n_out.
typedef struct { char *out; int n_out, k; } Raccolta;
static void raccogli(const char *t, void *ud) {
    Raccolta *r = ud; int l = (int)strlen(t);
    if (r->k + l >= r->n_out) l = r->n_out - 1 - r->k;
    if (l > 0) { memcpy(r->out + r->k, t, l); r->k += l; r->out[r->k] = 0; }
}
int motore_chat(Motore *m, const char *domanda, int max_nuovi, char *out, int n_out, volatile int *stop) {
    const char *modello = llama_model_chat_template(m->model, NULL);
    if (!modello) return -1;
    struct llama_chat_message msg = {"user", domanda};
    int cap = (int)strlen(domanda) * 2 + 512;
    char *testo = malloc(cap);
    int l = llama_chat_apply_template(modello, &msg, 1, true, testo, cap);
    if (l > cap) { testo = realloc(testo, l + 1); cap = l + 1; l = llama_chat_apply_template(modello, &msg, 1, true, testo, cap); }
    if (l <= 0) { free(testo); return -1; }
    int32_t *tok = malloc(sizeof(int32_t) * N_CTX);
    int n = llama_tokenize(m->vocab, testo, l, tok, N_CTX - max_nuovi - 1, true, true);
    free(testo);
    if (n <= 0) { free(tok); return -1; }
    Raccolta r = {out, n_out, 0}; out[0] = 0;
    return genera_tok(m, tok, n, 0, NULL, max_nuovi, 0, 0, 1.0f, raccogli, &r, stop);
}

static int genera_tok(Motore *m, int32_t *tok, int n, int strato, const float *vettore,
                      int max_nuovi, float temperatura, uint32_t seme, float penalita,
                      MotorePezzo su_pezzo, void *ud, volatile int *stop) {
    m->n_prefisso = 0;
    pulisci(m->gen);
    m->mod.pos = m->mod.passo = 0;
    float *cv = NULL;
    if (vettore && strato >= 1 && strato < m->n_strati) {
        cv = calloc((size_t)m->n_embd * m->n_strati, sizeof(float));
        memcpy(cv + (size_t)(strato - 1) * m->n_embd, vettore, sizeof(float) * m->n_embd);
        llama_set_adapter_cvec(m->gen, cv, (size_t)m->n_embd * m->n_strati, m->n_embd, strato, strato);
    } else {
        llama_set_adapter_cvec(m->gen, NULL, 0, m->n_embd, 0, 0);
    }
    uint32_t rng = seme ? seme * 2654435761u : 0x9E3779B9u;
    float *logit = malloc(sizeof(float) * m->n_vocab);
    char acc[512]; int n_acc = 0;
    int r = llama_decode(m->gen, llama_batch_get_one(tok, n));
    registra("genera: strato %d vettore %s, prompt %d token, decode=%d", strato, cv ? "si" : "no", n, r);
    if (cv) { double q = 0; for (int i = 0; i < m->n_embd; i++) q += (double)vettore[i] * vettore[i]; registra("  lunghezza vettore %.4f primo %.6f", sqrt(q), vettore[0]); }
    // Lo strato finale può avere una sola riga di logit, anche con più token.
    if (m->mod.dir && !m->mod.pos) r = -1;
    int prodotti = 0;
    while (r == 0 && prodotti < max_nuovi && !(stop && *stop)) {
        memcpy(logit, llama_get_logits_ith(m->gen, -1), sizeof(float) * m->n_vocab);
        // penalita': ogni token visto una volta sola (come HF, che usa gather/scatter)
        int32_t *unici = malloc(sizeof(int32_t) * n); int nu = 0;
        for (int i = 0; i < n; i++) {
            int dup = 0;
            for (int j = 0; j < nu; j++) if (unici[j] == tok[i]) { dup = 1; break; }
            if (!dup) unici[nu++] = tok[i];
        }
        int32_t t = scegli(m, logit, unici, nu, temperatura, penalita, &rng);
        free(unici);
        if (prodotti < 3) registra("  token %d: %d", prodotti, t);
        if (llama_vocab_is_eog(m->vocab, t)) { registra("  fine (EOG) dopo %d", prodotti); break; }
        tok[n++] = t; prodotti++;
        char p[256]; int k = motore_pezzo(m, t, p, sizeof p);
        if (n_acc + k < (int)sizeof acc) { memcpy(acc + n_acc, p, k); n_acc += k; }
        int ok = utf8_completo(acc, n_acc);
        if (ok > 0 && su_pezzo) {
            char out[512]; memcpy(out, acc, ok); out[ok] = 0;
            su_pezzo(out, ud);
            memmove(acc, acc + ok, n_acc - ok); n_acc -= ok;
        }
        // Conta solo le scelte del campionatore, mai i blocchi di prefill o i pezzi UTF-8.
        if (m->mod.dir && m->mod.durata && prodotti >= m->mod.durata) m->mod.dir = NULL;
        m->mod.passo = prodotti;
        int prima = m->mod.pos;
        r = llama_decode(m->gen, llama_batch_get_one(&tok[n - 1], 1));
        if (m->mod.dir && m->mod.pos == prima) r = -1;
    }
    llama_set_adapter_cvec(m->gen, NULL, 0, m->n_embd, 0, 0);
    m->mod.dir = NULL;
    free(cv); free(logit); free(tok);
    return r == 0 ? prodotti : -1;
}

const char *motore_processore(void) {
    static char b[256];
    if (!b[0]) {
        for (size_t i = 0; i < ggml_backend_dev_count(); i++) {
            ggml_backend_dev_t d = ggml_backend_dev_get(i);
            if (ggml_backend_dev_type(d) == GGML_BACKEND_DEVICE_TYPE_CPU) { snprintf(b, sizeof b, "%s", ggml_backend_dev_description(d)); break; }
        }
        const char *si = llama_print_system_info();
        snprintf(b + strlen(b), sizeof b - strlen(b), "%s", strstr(si, "AVX512 = 1") ? " · AVX-512" : strstr(si, "AVX2 = 1") ? " · AVX2" : strstr(si, "AVX = 1") ? " · AVX" : " · base");
    }
    return b;
}
