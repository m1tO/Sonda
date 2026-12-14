// Sonda da terminale: la stessa analisi della finestra di Windows, disegnata con caratteri e colori
// (in stile btop). Per ora la scheda "Cosa si accende". Funziona in ogni terminale moderno e via SSH.
//
//   sonda [--modello N] [--strato S] [--testo "..."] [--modelli DIR] [--sae DIR] [--dati DIR] [--lingua it|en]
//
// Dati in $XDG_DATA_HOME/sonda (di solito ~/.local/share/sonda): modelli/, sae/, nomi/, etichette.json.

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
#include "scarica.h"
#include "piattaforma.h"
#include "catalogo.h"

#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define MAX_TOK 512
#define P 1024

// ------------------------------------------------------------------ colori (0xRRGGBB)
#define ROSA     0xff2e6e
#define BLU      0x4f8ff7
#define ARANCIO  0xf59e0b
#define VERDE    0x22c55e
#define TESTO    0xe4e4ef
#define TENUE    0x8a8aa0
#define BORDO    0x4b4b63
#define FONDO_T  0x262636   // fondo di un token spento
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

enum { LAV_NIENTE, LAV_ANALIZZA, LAV_SCARICA_SAE };

static struct {
    char dir_dati[P], dir_modelli[P], dir_sae[P], dir_nomi[P], file_etichette[P], file_conf[P];
    int mod, strato;                 // scelti
    // usati dal lavoratore (thread a parte)
    Motore *m; int mod_caricato;
    Sae sae; int sae_aperto, sae_mod, sae_strato;
    // risultati
    Analisi *an, *nuova;
    Etichette et;
    Nomi nomi, nomi_nuovi; int nomi_mod, nomi_pronti, nomi_scaricando;
    // interfaccia
    char frase[2048]; int cur;
    int focus;                       // 0 frase, 1 token, 2 feature
    int sel_tok, sel_riga, scroll, sel_f;
    int menu, menu_sel;
    char stato[600]; uint32_t stato_col;
    // lavoro in corso
    pthread_t th; volatile int occupato; int lavoro; double avanzamento;
    char lavoro_testo[2048]; int lavoro_mod, lavoro_strato;
    pthread_mutex_t mx;
    // geometria dell'ultimo disegno, per il mouse
    struct { int x, y, w, t; } tok_rett[MAX_TOK]; int n_tok_rett;
    int tab_y, righe_y0, righe_x0, righe_x1, righe_vis, frase_y;
    int tab_x[5];
} S;

static void stato(uint32_t col, const char *fmt, ...) {
    va_list a; va_start(a, fmt);
    pthread_mutex_lock(&S.mx);
    vsnprintf(S.stato, sizeof S.stato, fmt, a); S.stato_col = col;
    pthread_mutex_unlock(&S.mx);
    va_end(a);
}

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
static void salva_conf(void) {
    FILE *f = pt_fopen(S.file_conf, "w");
    if (f) { fprintf(f, "modello=%d\nstrato=%d\n", S.mod, S.strato); fclose(f); }
}

// ------------------------------------------------------------------ etichette e nomi
static const char *etichetta_utente(int mod, int strato, int f) {
    char k[128]; snprintf(k, sizeof k, "%sL%d/%d", CAT[mod].pref, strato, f);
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
static void prepara_nomi(int mod) {
    if (!CAT[mod].np_modello || S.nomi_mod == mod || S.nomi_scaricando) return;
    S.nomi_scaricando = 1;
    pthread_t t;
    if (pthread_create(&t, NULL, lav_nomi, (void *)(intptr_t)mod)) S.nomi_scaricando = 0;
    else pthread_detach(t);
}

// ------------------------------------------------------------------ lavoro (thread a parte)
static int prog_sae(uint64_t fatto, uint64_t tot, void *ud) {
    (void)ud; S.avanzamento = tot ? (double)fatto / tot : 0; return 0;
}
static int prepara_modello(int mod, int strato) {
    char p[P]; int ok;
    if (S.mod_caricato != mod) {
        percorso_modello(mod, p, sizeof p, &ok);
        if (!ok) { stato(ROSA, TR("Manca il modello: %s", "Model missing: %s"), p); return -1; }
        if (S.m) { motore_chiudi(S.m); S.m = NULL; S.mod_caricato = -1; }
        stato(TENUE, TR("Carico %s…", "Loading %s…"), CAT[mod].nome);
        char err[512];
        S.m = motore_apri(p, err, sizeof err);
        if (!S.m) { stato(ROSA, "%s", err); return -1; }
        S.mod_caricato = mod;
    }
    if (!S.sae_aperto || S.sae_mod != mod || S.sae_strato != strato) {
        if (S.sae_aperto) { sae_chiudi(&S.sae); S.sae_aperto = 0; }
        percorso_sae(mod, strato, p, sizeof p);
        if (!pt_esiste(p)) {
            stato(ARANCIO, TR("Manca lo SAE dello strato %d (%.2f GB): premi d per scaricarlo.", "The SAE of layer %d is missing (%.2f GB): press d to download it."), strato, CAT[mod].gb_strato);
            return -1;
        }
        if (sae_apri(&S.sae, p)) { stato(ROSA, "SAE: %s", S.sae.errore); return -1; }
        S.sae_aperto = 1; S.sae_mod = mod; S.sae_strato = strato;
    }
    return 0;
}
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
static void analizza(void) {
    int mod = S.lavoro_mod, strato = S.lavoro_strato;
    if (prepara_modello(mod, strato)) return;
    int32_t tok[MAX_TOK];
    int n = motore_tokenizza(S.m, S.lavoro_testo, tok, MAX_TOK);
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
    int mod = S.lavoro_mod, strato = S.lavoro_strato;
    char dest[P], dir[P], url[512], err[256];
    snprintf(dir, sizeof dir, "%s/%s", S.dir_sae, strrchr(CAT[mod].repo, '/') + 1);
    pt_crea_cartella(S.dir_sae); pt_crea_cartella(dir);
    percorso_sae(mod, strato, dest, sizeof dest);
    snprintf(url, sizeof url, "https://huggingface.co/%s/resolve/main/layer%d.sae.pt", CAT[mod].repo, strato);
    stato(TENUE, TR("Scarico lo SAE dello strato %d…", "Downloading the SAE of layer %d…"), strato);
    S.avanzamento = 0;
    if (scarica_file(url, dest, prog_sae, NULL, err, sizeof err)) stato(ROSA, TR("Download non riuscito: %s", "Download failed: %s"), err);
    else stato(VERDE, TR("SAE dello strato %d scaricato. Premi Invio per analizzare.", "SAE of layer %d downloaded. Press Enter to analyze."), strato);
}
static void *lavoratore(void *p) {
    (void)p;
    if (S.lavoro == LAV_ANALIZZA) analizza();
    else if (S.lavoro == LAV_SCARICA_SAE) scarica_sae();
    S.occupato = 0;
    return NULL;
}
static void avvia(int lavoro) {
    if (S.occupato) { stato(ARANCIO, TR("Aspetta: sto ancora lavorando.", "Wait: still working.")); return; }
    S.lavoro = lavoro; S.lavoro_mod = S.mod; S.lavoro_strato = S.strato;
    snprintf(S.lavoro_testo, sizeof S.lavoro_testo, "%s", S.frase);
    S.occupato = 1;
    if (pthread_create(&S.th, NULL, lavoratore, NULL)) { S.occupato = 0; return; }
    pthread_detach(S.th);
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
        int cw = tb_wcwidth(c); if (cw < 0) { c = '?'; cw = 1; }
        if (w + cw > maxw) break;
        if (cw > 0) { tb_set_cell(x + w, y, c, fg, bg); if (cw == 2) tb_set_cell(x + w + 1, y, 0, fg, bg); }
        w += cw; s += n;
    }
    return w;
}
static void scrivif(int x, int y, int maxw, uintattr_t fg, uintattr_t bg, const char *fmt, ...) {
    char b[1024]; va_list a; va_start(a, fmt); vsnprintf(b, sizeof b, fmt, a); va_end(a);
    scrivi(x, y, maxw, fg, bg, b);
}
static void riempi(int x, int y, int w, uintattr_t bg) { for (int i = 0; i < w; i++) tb_set_cell(x + i, y, ' ', 0, bg); }
static void virgola(char *s) { if (!pt_inglese) for (; *s; s++) if (*s == '.') *s = ','; }

// riquadro con gli angoli arrotondati e il titolo nel bordo, come btop
static void riquadro(int x, int y, int w, int h, uint32_t col, const char *titolo, const char *destra) {
    if (w < 4 || h < 2) return;
    tb_set_cell(x, y, 0x256D, col, 0); tb_set_cell(x + w - 1, y, 0x256E, col, 0);
    tb_set_cell(x, y + h - 1, 0x2570, col, 0); tb_set_cell(x + w - 1, y + h - 1, 0x256F, col, 0);
    for (int i = 1; i < w - 1; i++) { tb_set_cell(x + i, y, 0x2500, col, 0); tb_set_cell(x + i, y + h - 1, 0x2500, col, 0); }
    for (int j = 1; j < h - 1; j++) { tb_set_cell(x, y + j, 0x2502, col, 0); tb_set_cell(x + w - 1, y + j, 0x2502, col, 0); }
    if (titolo && *titolo) {
        tb_set_cell(x + 2, y, 0x2524, col, 0);
        int l = scrivi(x + 3, y, w - 8, col | TB_BOLD, 0, titolo);
        tb_set_cell(x + 3 + l, y, 0x251C, col, 0);
    }
    if (destra && *destra) {
        int l = larghezza(destra); if (l > w - 10) l = w - 10;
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

// ------------------------------------------------------------------ disegno: le parti
static float valore(const Analisi *an, int t, int f) {
    for (int j = 0; j < an->k; j++) if (an->idx[t * an->k + j] == f) return an->val[t * an->k + j];
    return 0;
}
static void disegna_testata(int W) {
    riempi(0, 0, W, 0x1b1b29);
    scrivi(1, 0, 8, ROSA | TB_BOLD, 0x1b1b29, "\xE2\x97\x89 Sonda");
    char b[300];
    int ok; char p[P]; percorso_modello(S.mod, p, sizeof p, &ok);
    snprintf(b, sizeof b, "%s \xC2\xB7 %s %d%s \xC2\xB7 CPU %s", CAT[S.mod].nome, TR("strato", "layer"), S.strato,
             CAT[S.mod].np_modello && S.strato == CAT[S.mod].np_strato ? TR(" (con i nomi)", " (with names)") : "", sae_cicli());
    scrivi(11, 0, W - 12, TESTO, 0x1b1b29, b);
    // schede
    static const char *it[4] = {"Cosa si accende", "Confronta", "Steering", "Esplora feature"};
    static const char *en[4] = {"What lights up", "Compare", "Steering", "Explore features"};
    int x = 1; S.tab_y = 1;
    for (int i = 0; i < 4; i++) {
        char t[64]; snprintf(t, sizeof t, " %d %s ", i + 1, pt_inglese ? en[i] : it[i]);
        int l = larghezza(t);
        S.tab_x[i] = x;
        if (i == 0) scrivi(x, 1, l, 0x10101a | TB_BOLD, ROSA, t);
        else scrivi(x, 1, l, mescola(COL_SCHEDA[i], 0x1b1b29, 0.35), 0, t);
        x += l + 1;
    }
    S.tab_x[4] = x;
    for (int i = 0; i < W; i++) tb_set_cell(i, 2, 0x2594, ROSA, 0);   // ▔ del colore della scheda aperta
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

static void disegna_frase(int x, int y, int w) {
    S.frase_y = y;
    uint32_t col = S.focus == 0 ? ROSA : BORDO;
    riquadro(x, y, w, 3, col, TR("frase", "sentence"), TR("Invio = analizza", "Enter = analyze"));
    // il testo scorre se e' piu' lungo del riquadro: il cursore resta visibile
    int cw = 0; { char c = S.frase[S.cur]; S.frase[S.cur] = 0; cw = larghezza(S.frase); S.frase[S.cur] = c; }
    int spazio = w - 4, salta = cw > spazio - 1 ? cw - spazio + 1 : 0;
    const char *s = S.frase; int sk = 0; uint32_t c;
    while (*s && sk < salta) { int n = tb_utf8_char_to_unicode(&c, s); if (n <= 0) break; sk += tb_wcwidth(c); s += n; }
    if (!S.frase[0]) scrivi(x + 2, y + 1, spazio, TENUE, 0, TR("Scrivi qui la frase da analizzare, poi premi Invio.", "Type the sentence to analyze here, then press Enter."));
    else scrivi(x + 2, y + 1, spazio, TESTO, 0, s);
    if (S.focus == 0) tb_set_cursor(x + 2 + cw - sk, y + 1);
}

// la mappa: ogni token col fondo rosa tanto piu' acceso quanto piu' vale la feature scelta
static void disegna_token(int x, int y, int w, int h) {
    const Analisi *an = S.an;
    char destra[200] = "";
    if (an) {
        snprintf(destra, sizeof destra, TR("%d token \xC2\xB7 modello %.2f s \xC2\xB7 SAE %.2f s", "%d tokens \xC2\xB7 model %.2f s \xC2\xB7 SAE %.2f s"), an->n, an->s_modello, an->s_sae);
        virgola(destra);
    }
    riquadro(x, y, w, h, S.focus == 1 ? ROSA : BORDO, TR("token", "tokens"), destra);
    S.n_tok_rett = 0;
    if (!an) {
        scrivi(x + 2, y + 2, w - 4, TENUE, 0, TR("Qui compaiono i token della frase, colorati secondo la feature.", "The sentence's tokens show up here, tinted by the feature."));
        return;
    }
    float mx = 0;
    for (int t = 1; t < an->n; t++) { float v = valore(an, t, S.sel_f); if (v > mx) mx = v; }
    // riga di spiegazione
    int np; const char *e = etichetta(an->mod, an->strato, S.sel_f, &np);
    char riga[600];
    snprintf(riga, sizeof riga, TR("rosa = feature %d", "pink = feature %d"), S.sel_f);
    int l = scrivi(x + 2, y + 1, w - 4, TENUE, 0, riga);
    if (e) { l += scrivi(x + 2 + l, y + 1, w - 4 - l, TENUE, 0, " \xC2\xB7 "); if (np) l += scrivi(x + 2 + l, y + 1, w - 4 - l, 0x10101a, NP_COL, "NP"), l += scrivi(x + 2 + l, y + 1, w - 4 - l, 0, 0, " ");
             scrivi(x + 2 + l, y + 1, w - 4 - l, np ? NP_COL : TESTO, 0, e); }
    // materia oscura a destra della riga
    char mo[80]; snprintf(mo, sizeof mo, TR("materia oscura %.1f%%", "dark matter %.1f%%"), an->materia_oscura * 100); virgola(mo);
    int lm = larghezza(mo); scrivi(x + w - 3 - lm, y + 1, lm, ARANCIO, 0, mo);
    // i token, a capo quando non ci stanno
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
        if (sel) for (int i = 0; i < tw; i++) tb_set_cell(cx + i, cy + 1, 0x2580, S.focus == 1 ? 0xffffff : TENUE, 0);   // ▀ sotto il token scelto
        if (S.n_tok_rett < MAX_TOK) { S.tok_rett[S.n_tok_rett].x = cx; S.tok_rett[S.n_tok_rett].y = cy; S.tok_rett[S.n_tok_rett].w = tw; S.tok_rett[S.n_tok_rett].t = t; S.n_tok_rett++; }
        cx += tw + 1;
    }
}

static void disegna_feature(int x, int y, int w, int h) {
    const Analisi *an = S.an;
    char destra[80] = "";
    if (an) snprintf(destra, sizeof destra, TR("%d attive", "%d active"), an->n_righe);
    riquadro(x, y, w, h, S.focus == 2 ? ROSA : BORDO, TR("feature della frase", "features of the sentence"), destra);
    if (!an) return;
    int bw = w >= 90 ? 16 : 10;
    int cf = x + 2, cb = cf + 8, cv = cb + bw + 1, ct = cv + 8, ca = ct + 13, ce = ca + 7;
    scrivi(cf, y + 1, 7, TENUE, 0, "feature"); scrivi(cb, y + 1, bw, TENUE, 0, TR("picco", "peak"));
    scrivi(ct, y + 1, 12, TENUE, 0, TR("sul token", "on token")); scrivi(ca, y + 1, 6, TENUE, 0, TR("accesi", "lit"));
    scrivi(ce, y + 1, x + w - 2 - ce, TENUE, 0, TR("etichetta", "label"));
    S.righe_vis = h - 3; S.righe_y0 = y + 2; S.righe_x0 = x + 1; S.righe_x1 = x + w - 1;
    if (S.sel_riga < S.scroll) S.scroll = S.sel_riga;
    if (S.sel_riga >= S.scroll + S.righe_vis) S.scroll = S.sel_riga - S.righe_vis + 1;
    float mx = an->n_righe ? an->righe[0].picco : 1;
    for (int i = 0; i < S.righe_vis && S.scroll + i < an->n_righe; i++) {
        const RigaF *r = &an->righe[S.scroll + i];
        int yy = y + 2 + i, sel = S.scroll + i == S.sel_riga;
        uint32_t bg = sel ? (S.focus == 2 ? 0x3a2030 : 0x2a2a3a) : 0;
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
    }
    // barra di scorrimento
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
        snprintf(titolo, sizeof titolo, TR("token \xC2\xAB%s\xC2\xBB", "token \xC2\xAB%s\xC2\xBB"), p);
    } else snprintf(titolo, sizeof titolo, "token");
    int hg = h >= 18 ? 8 : 6;                       // altezza del grafico in basso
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
    // grafico a colonne: la feature scelta, token per token (come i grafici di btop)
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
    // stato a sinistra (o la barra del download), tasti a destra
    static const char *rotella[10] = {"\xE2\xA0\x8B", "\xE2\xA0\x99", "\xE2\xA0\xB9", "\xE2\xA0\xB8", "\xE2\xA0\xBC", "\xE2\xA0\xB4", "\xE2\xA0\xA6", "\xE2\xA0\xA7", "\xE2\xA0\x87", "\xE2\xA0\x8F"};
    static int giro; giro++;
    int x = 1;
    char st[600]; uint32_t col;
    pthread_mutex_lock(&S.mx); snprintf(st, sizeof st, "%s", S.stato); col = S.stato_col; pthread_mutex_unlock(&S.mx);
    if (S.occupato) { x += scrivi(x, y, 2, ROSA, 0x1b1b29, rotella[giro % 10]) + 1; }
    if (S.occupato && S.lavoro == LAV_SCARICA_SAE) {
        barra(x, y, 20, S.avanzamento, VERDE, 0x1b1b29); x += 21;
        char pc[16]; snprintf(pc, sizeof pc, "%3.0f%% ", S.avanzamento * 100); x += scrivi(x, y, 5, TESTO, 0x1b1b29, pc);
    }
    const char *tasti = TR("Tab sposta  \xE2\x86\x90\xE2\x86\x92 token  \xE2\x86\x91\xE2\x86\x93 feature  m modello  [ ] strato  q esci",
                           "Tab move  \xE2\x86\x90\xE2\x86\x92 token  \xE2\x86\x91\xE2\x86\x93 feature  m model  [ ] layer  q quit");
    int lt = larghezza(tasti);
    scrivi(x, y, W - x - lt - 3, col ? col : TENUE, 0x1b1b29, st);
    if (W - lt - 1 > x) scrivi(W - lt - 1, y, lt, TENUE, 0x1b1b29, tasti);
}

static void disegna(void) {
    tb_clear();
    tb_hide_cursor();
    int W = tb_width(), H = tb_height();
    if (W < 80 || H < 20) { scrivi(1, 1, W - 2, ROSA, 0, TR("Allarga il terminale (almeno 80 x 20).", "Make the terminal bigger (at least 80 x 20).")); tb_present(); return; }
    disegna_testata(W);
    disegna_frase(0, 3, W);
    int ht = 4 + 2 * righe_token(W), hmax = (H - 9) / 2;
    if (ht > hmax) ht = hmax;
    if (ht < 6) ht = 6;
    disegna_token(0, 6, W, ht);
    int yb = 6 + ht, hb = H - 1 - yb;
    int wl = W * 3 / 5;
    disegna_feature(0, yb, wl, hb);
    disegna_dettaglio(wl, yb, W - wl, hb);
    if (S.menu) disegna_menu(W, H);
    disegna_piede(W, H);
    tb_present();
}

// ------------------------------------------------------------------ tasti e mouse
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
static void cambia_strato(int d) {
    int s = S.strato + d;
    if (s < 0 || s >= CAT[S.mod].strati) return;
    S.strato = s; salva_conf();
    char p[P]; percorso_sae(S.mod, s, p, sizeof p);
    if (pt_esiste(p)) stato(TENUE, TR("Strato %d: premi Invio per analizzare.", "Layer %d: press Enter to analyze."), s);
    else stato(ARANCIO, TR("Strato %d: manca il suo SAE (%.2f GB), premi d per scaricarlo.", "Layer %d: its SAE is missing (%.2f GB), press d to download it."), s, CAT[S.mod].gb_strato);
}
static void inserisci(uint32_t ch) {
    char u[8]; int n = tb_utf8_unicode_to_char(u, ch);
    int l = (int)strlen(S.frase);
    if (l + n >= (int)sizeof S.frase - 1) return;
    memmove(S.frase + S.cur + n, S.frase + S.cur, l - S.cur + 1);
    memcpy(S.frase + S.cur, u, n); S.cur += n;
}
static void cancella_indietro(void) {
    if (!S.cur) return;
    int i = S.cur - 1; while (i > 0 && ((unsigned char)S.frase[i] >> 6) == 2) i--;
    memmove(S.frase + i, S.frase + S.cur, strlen(S.frase) - S.cur + 1); S.cur = i;
}
static void sposta_cursore(int d) {
    if (d < 0 && S.cur > 0) { S.cur--; while (S.cur > 0 && ((unsigned char)S.frase[S.cur] >> 6) == 2) S.cur--; }
    if (d > 0 && S.frase[S.cur]) { S.cur++; while (S.frase[S.cur] && ((unsigned char)S.frase[S.cur] >> 6) == 2) S.cur++; }
}
// 0 = continua, 1 = esci
static int evento(struct tb_event *e) {
    if (e->type == TB_EVENT_MOUSE && e->key == TB_KEY_MOUSE_LEFT) {
        if (S.menu) { S.menu = 0; return 0; }
        if (e->y == S.tab_y) {
            for (int i = 1; i < 4; i++) if (e->x >= S.tab_x[i] && e->x < S.tab_x[i + 1])
                stato(TENUE, TR("Questa scheda arriva presto: per ora c'e' \xC2\xAB" "Cosa si accende\xC2\xBB.", "This tab is coming soon: for now there is \xE2\x80\x9CWhat lights up\xE2\x80\x9D."));
            return 0;
        }
        if (e->y >= S.frase_y && e->y < S.frase_y + 3) { S.focus = 0; return 0; }
        for (int i = 0; i < S.n_tok_rett; i++)
            if (e->y == S.tok_rett[i].y && e->x >= S.tok_rett[i].x && e->x < S.tok_rett[i].x + S.tok_rett[i].w) { S.focus = 1; scegli_token(S.tok_rett[i].t); return 0; }
        if (e->y >= S.righe_y0 && e->y < S.righe_y0 + S.righe_vis && e->x >= S.righe_x0 && e->x < S.righe_x1) { S.focus = 2; scegli_riga(S.scroll + e->y - S.righe_y0); return 0; }
        return 0;
    }
    if (e->type == TB_EVENT_MOUSE && (e->key == TB_KEY_MOUSE_WHEEL_UP || e->key == TB_KEY_MOUSE_WHEEL_DOWN)) {
        scegli_riga(S.sel_riga + (e->key == TB_KEY_MOUSE_WHEEL_UP ? -3 : 3)); return 0;
    }
    if (e->type != TB_EVENT_KEY) return 0;
    if (e->key == TB_KEY_CTRL_C || e->key == TB_KEY_CTRL_Q) return 1;
    if (S.menu) {
        if (e->key == TB_KEY_ESC) S.menu = 0;
        else if (e->key == TB_KEY_ARROW_UP && S.menu_sel > 0) S.menu_sel--;
        else if (e->key == TB_KEY_ARROW_DOWN && S.menu_sel < N_CAT - 1) S.menu_sel++;
        else if (e->key == TB_KEY_ENTER) {
            S.menu = 0;
            if (S.menu_sel != S.mod) { S.mod = S.menu_sel; S.strato = CAT[S.mod].np_modello ? CAT[S.mod].np_strato : CAT[S.mod].strato_base; salva_conf(); }
            avvia(LAV_ANALIZZA);
        }
        return 0;
    }
    if (e->key == TB_KEY_TAB) { S.focus = (S.focus + 1) % 3; return 0; }
    if (e->key == TB_KEY_BACK_TAB) { S.focus = (S.focus + 2) % 3; return 0; }
    if (e->key == TB_KEY_ENTER) { avvia(LAV_ANALIZZA); return 0; }
    if (S.focus == 0) {
        if (e->key == TB_KEY_ESC) { S.focus = 2; return 0; }
        if (e->key == TB_KEY_BACKSPACE || e->key == TB_KEY_BACKSPACE2) cancella_indietro();
        else if (e->key == TB_KEY_DELETE && S.frase[S.cur]) { sposta_cursore(1); cancella_indietro(); }
        else if (e->key == TB_KEY_ARROW_LEFT) sposta_cursore(-1);
        else if (e->key == TB_KEY_ARROW_RIGHT) sposta_cursore(1);
        else if (e->key == TB_KEY_HOME || e->key == TB_KEY_CTRL_A) S.cur = 0;
        else if (e->key == TB_KEY_END || e->key == TB_KEY_CTRL_E) S.cur = (int)strlen(S.frase);
        else if (e->key == TB_KEY_CTRL_U) { S.frase[0] = 0; S.cur = 0; }
        else if (e->ch) inserisci(e->ch);
        else if (e->key == TB_KEY_SPACE) inserisci(' ');
        return 0;
    }
    if (e->ch == 'q') return 1;
    if (e->ch == 'm') { S.menu = 1; S.menu_sel = S.mod; return 0; }
    if (e->ch == '[') { cambia_strato(-1); return 0; }
    if (e->ch == ']') { cambia_strato(1); return 0; }
    if (e->ch == 'd') {
        char p[P]; percorso_sae(S.mod, S.strato, p, sizeof p);
        if (pt_esiste(p)) stato(TENUE, TR("Lo SAE dello strato %d c'e' gia'.", "The SAE of layer %d is already here."), S.strato);
        else avvia(LAV_SCARICA_SAE);
        return 0;
    }
    if (e->ch == '/' || e->ch == 'e') { S.focus = 0; return 0; }
    if (e->key == TB_KEY_ARROW_LEFT) { S.focus = 1; scegli_token(S.sel_tok - 1); }
    else if (e->key == TB_KEY_ARROW_RIGHT) { S.focus = 1; scegli_token(S.sel_tok + 1); }
    else if (e->key == TB_KEY_ARROW_UP) { S.focus = 2; scegli_riga(S.sel_riga - 1); }
    else if (e->key == TB_KEY_ARROW_DOWN) { S.focus = 2; scegli_riga(S.sel_riga + 1); }
    else if (e->key == TB_KEY_PGUP) scegli_riga(S.sel_riga - S.righe_vis);
    else if (e->key == TB_KEY_PGDN) scegli_riga(S.sel_riga + S.righe_vis);
    else if (e->key == TB_KEY_HOME) scegli_riga(0);
    else if (e->key == TB_KEY_END && S.an) scegli_riga(S.an->n_righe - 1);
    // sul token scelto: Spazio/f prende la sua feature piu' forte
    else if ((e->ch == 'f' || e->key == TB_KEY_SPACE) && S.an && S.sel_tok >= 0) {
        int f = S.an->idx[S.sel_tok * S.an->k];
        for (int r = 0; r < S.an->n_righe; r++) if (S.an->righe[r].f == f) { scegli_riga(r); break; }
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
    snprintf(S.file_etichette, P, "%s/etichette.json", S.dir_dati);
    snprintf(S.file_conf, P, "%s/sonda-terminale.conf", S.dir_dati);
}

int main(int argc, char **argv) {
    const char *dati = NULL, *testo = NULL; int lingua = -1, mod = -1, strato = -1, subito = 0;
    for (int i = 1; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(a, "--modelli") && v) { snprintf(S.dir_modelli, P, "%s", v); i++; }
        else if (!strcmp(a, "--sae") && v) { snprintf(S.dir_sae, P, "%s", v); i++; }
        else if (!strcmp(a, "--dati") && v) { dati = v; i++; }
        else if (!strcmp(a, "--modello") && v) { mod = atoi(v); i++; }
        else if (!strcmp(a, "--strato") && v) { strato = atoi(v); i++; }
        else if (!strcmp(a, "--testo") && v) { testo = v; i++; }
        else if (!strcmp(a, "--lingua") && v) { lingua = !strcmp(v, "en"); i++; }
        else if (!strcmp(a, "--analizza")) subito = 1;
        else if (!strcmp(a, "-h") || !strcmp(a, "--help")) {
            printf("sonda [--modello N] [--strato S] [--testo \"...\"] [--analizza] [--modelli DIR] [--sae DIR] [--dati DIR] [--lingua it|en]\n");
            for (int k = 0; k < N_CAT; k++) printf("  %d  %s\n", k, CAT[k].nome);
            return 0;
        }
    }
    pt_inglese = lingua >= 0 ? lingua : !pt_sistema_italiano();
    cartelle(dati);
    pthread_mutex_init(&S.mx, NULL);
    S.mod_caricato = -1; S.nomi_mod = -1; S.sel_tok = -1; S.sel_f = -1;
    // ultima scelta salvata
    S.mod = 0; S.strato = CAT[0].strato_base;
    { FILE *f = pt_fopen(S.file_conf, "r"); if (f) { char r[64]; while (fgets(r, sizeof r, f)) { sscanf(r, "modello=%d", &S.mod); sscanf(r, "strato=%d", &S.strato); } fclose(f); } }
    if (mod >= 0 && mod < N_CAT) { S.mod = mod; S.strato = strato >= 0 ? strato : CAT[mod].np_modello ? CAT[mod].np_strato : CAT[mod].strato_base; }
    else if (strato >= 0) S.strato = strato;
    if (S.mod < 0 || S.mod >= N_CAT) S.mod = 0;
    if (S.strato < 0 || S.strato >= CAT[S.mod].strati) S.strato = CAT[S.mod].strato_base;
    etichette_carica(&S.et, S.file_etichette);
    snprintf(S.frase, sizeof S.frase, "%s", testo ? testo : TR("Oggi al mercato il tonno rosso costava 38 euro al chilo, una follia.", "Today at the market the red tuna cost 38 euros per kilo, madness."));
    S.cur = (int)strlen(S.frase);
    stato(TENUE, TR("Premi Invio per caricare %s e analizzare la frase.", "Press Enter to load %s and analyze the sentence."), CAT[S.mod].nome);

    if (tb_init() != TB_OK) { fprintf(stderr, "sonda: serve un terminale\n"); return 1; }
    tb_set_output_mode(TB_OUTPUT_TRUECOLOR);
    tb_set_input_mode(TB_INPUT_ESC | TB_INPUT_MOUSE);
    if (subito) avvia(LAV_ANALIZZA);
    int esci = 0;
    while (!esci) {
        // risultati pronti dal lavoratore
        pthread_mutex_lock(&S.mx);
        Analisi *nuova = S.nuova; S.nuova = NULL;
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
            if (S.focus == 0) S.focus = 2;
            prepara_nomi(nuova->mod);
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
