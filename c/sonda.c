// Sonda: guardare dentro i modelli Qwen con gli sparse autoencoder di Qwen-Scope.
// Finestra Windows in C puro. Il modello gira con llama.cpp (motore.c), lo SAE con sae.c.
//
// Cinque schede: Cosa si accende, Confronta, Steering, Esplora feature, Token Explorer.
// In alto: modello, strato, download degli SAE (anche tutti gli strati, in sottofondo).

#define WIN32_LEAN_AND_MEAN
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <process.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <wctype.h>

#include "dati.h"
#include "nomi.h"
#include "motore.h"
#include "steering.h"
#include "server_ssh.h"
static ProfiliSSH profili_ssh;
static const ServerSSH *server_attivo(void) { return &profili_ssh.v[profili_ssh.attivo]; }
static void server_impostazioni(void);
#include "sae.h"
#include "scarica.h"
#include "corpus.h"
#include "piattaforma.h"

// ------------------------------------------------------------------ catalogo
#include "catalogo.h"
#define MAX_STRATI 64
#define MAX_TOK 512
#define PERCORSO 1024    // un percorso Windows in UTF-8

// ------------------------------------------------------------------ messaggi
enum {
    WM_FINE_CARICA = WM_APP + 1, WM_FINE_ANALISI, WM_PEZZO, WM_FINE_GENERA, WM_STATO,
    WM_FINE_INDICE, WM_FINE_CONFRONTO, WM_DL_PROGRESSO, WM_DL_FINE, WM_ERRORE, WM_CORPUS, WM_SAE_CALCOLO, WM_NOME, WM_NOMI_FINE, WM_POD,
};

enum {
    ID_MODELLO = 100, ID_SCARICA_MODELLO, ID_STRATO, ID_SCARICA, ID_SCARICA_TUTTI, ID_ANNULLA, ID_BARRA, ID_STATO, ID_TAB,
    ID_TESTO = 200, ID_QUANTE, ID_ANALIZZA, ID_LISTA1, ID_CALORE, ID_ESEMPI1, ID_TITOLO1, ID_ESTENDI, ID_CERCA1,
    ID_GRUPPO_A = 300, ID_GRUPPO_B, ID_QUANTE2, ID_CONFRONTA, ID_LISTA2,
    ID_PROMPT = 400, ID_TIPO_ST, ID_MODO_AB, ID_OPZIONI_ST, ID_FEAT3, ID_FORZA, ID_NTOK, ID_TEMP, ID_SEME, ID_GENERA, ID_FERMA,
    ID_ORIG, ID_MOD, ID_INFO3, ID_AGGIUNGI_ST, ID_ATTENUA_ST, ID_PULISCI_ST, ID_DURATA, ID_STRATO_DA, ID_STRATO_A, ID_INIZIO, ID_DA_GRUPPI, ID_DA_FEATURE,
    ID_INDICE = 500, ID_SUGGERISCI, ID_FEAT4, ID_MOSTRA, ID_ESEMPI4, ID_ETICHETTA, ID_SALVA, ID_SUGG, ID_TUTTE,
    ID_CORPUS, ID_LINGUA, ID_NOMINA, ID_IMPOSTAZIONI,
};

// ------------------------------------------------------------------ stato
typedef enum { IN_ATTESA, IN_CARICA, SU_CPU, SU_GPU, MISTO } Dispositivo;

typedef struct {
    int n, k, strato, d_sae;
    wchar_t **pezzi;
    int *idx; float *val;      // n x k
    double s_modello, s_sae, materia_oscura;
} Analisi;

typedef struct { int f, pos, conta; float picco; } RigaF;

typedef struct { float v; int n; wchar_t **pezzi; int hit; } RigaEsempio;
typedef struct { wchar_t titolo[512]; int n; RigaEsempio *r; int scroll; } Esempi;

typedef struct { HWND h; int pagina; } Ctl;   // pagina -1 = sempre visibile

static struct {
    HINSTANCE ist;
    HWND win, tab, cb_modello, bt_modello, cb_strato, bt_tutti, bt_annulla, barra, stato, carica;
    HWND testo, quante, analizza, lista1, calore, esempi1, titolo1, estendi, cerca1;
    HWND gruppo_a, gruppo_b, quante2, confronta, lista2;
    int opzioni_st, precedente_st, strati_fascia, classico;
    HWND da_gruppi, da_feature;   // da dove viene la direzione dello steering
    HWND aggiungi_st, attenua_st;
    wchar_t forze_st[5][16]; // conserva separatamente somma iniziale, attenuazione e somma continua
    HWND prompt, tipo_st, modo_ab, opzioni_bt, guida_st, durata, strato_da, strato_a, inizio, feat3, forza, ntok, temp, seme, genera, ferma, orig, mod, info3, pulisci_st;
    HWND indice_bt, suggerisci, feat4, mostra, esempi4, etichetta, salva, sugg, tutte;
    HWND cb_corpus, impostazioni, nomina;
    Motore *nominatore;      // il piccolo modello "istruito" che propone i nomi delle feature
    int lingua_forzata, prova_spegni, ultimo_spegni;
    Ctl ctl[180]; int n_ctl;
    HFONT font, font_b, font_mono, font_mono_b, font_titolo;
    double S;                  // scala DPI
    int pagina;

    // percorsi (UTF-8)
    char dir_dati[MAX_PATH], dir_modelli[MAX_PATH], dir_sae[MAX_PATH], dir_indici[MAX_PATH];
    char file_etichette[MAX_PATH], file_corpus[MAX_PATH], file_ini[MAX_PATH];
    char dir_corpus[MAX_PATH], corpus[768]; // nome senza .txt, vuoto per gli esempi

    int modello, strato;       // ultima coppia salvata, finché non si sceglie un modello
    int modello_scelto;        // la selezione può precedere il caricamento
    int modello_in_coda;       // solo nella finestra, -1 se non c'è un cambio in attesa
    int modello_caricato;      // -1 = nessuno
    // Solo il thread della finestra scrive e disegna questi valori.
    Dispositivo disp_modello, disp_sae;
    int blocchi_gpu, strati_totali;
    Motore *m;
    CRITICAL_SECTION cs_m;     // protegge m mentre si apre/chiude
    Sae sae; int sae_strato;   // SAE aperto (mappato), -1 = nessuno
    float norma[MAX_STRATI];   // norma tipica del residual per strato (0 = da calcolare)

    volatile LONG occupato;    // lavoro di calcolo in corso
    volatile int ferma_lavoro;
    volatile LONG scaricando;
    volatile LONG scaricando_nomi;
    Nomi nomi; int nomi_mod;   // nomi di Neuronpedia caricati e di quale modello (-1 = nessuno)
    volatile int ferma_download;

    Analisi *an;
    RigaF *righe1; int n_righe1, frase_intera;
    int feat_sel, tok_sel, tok_sopra;
    Esempi es1, es4;
    Indice *ix; int ix_modello, ix_strato;
    Etichette et;
    RigaF *sugg_righe; int n_sugg;
    // barra del caricamento del modello: millesimi letti (-1 = prepara i contesti), dal thread che carica
    volatile LONG carica_av; volatile LONG64 carica_byte; int carica_vis, carica_ok; double carica_t0, carica_vista, carica_fine;
    wchar_t carica_nome[64];
    int prova, prova_in_coda; wchar_t foto[MAX_PATH]; const wchar_t *prova_testo, *prova_feature, *prova_cerca, *prova_forza;
} G;

// ------------------------------------------------------------------ utilita'
static wchar_t *W(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = malloc(sizeof(wchar_t) * (n ? n : 1));
    MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n ? n : 1);
    if (!n) w[0] = 0;
    return w;
}
static char *U8(const wchar_t *w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char *s = malloc(n ? n : 1);
    WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n ? n : 1, NULL, NULL);
    if (!n) s[0] = 0;
    return s;
}
static wchar_t *testo_di(HWND h) {
    int n = GetWindowTextLengthW(h);
    wchar_t *w = malloc(sizeof(wchar_t) * (n + 1));
    GetWindowTextW(h, w, n + 1);
    return w;
}
static char *testo_u8(HWND h) { wchar_t *w = testo_di(h); char *s = U8(w); free(w); return s; }
static double numero(HWND h, double def) {
    wchar_t b[64]; GetWindowTextW(h, b, 64);
    for (wchar_t *p = b; *p; p++) if (*p == L',') *p = L'.';
    wchar_t *fine; double v = wcstod(b, &fine);
    return fine == b ? def : v;
}
// Virgola decimale in italiano, solo dentro i numeri: «Qwen3-1.7B», «Qwen3.5» e «.gguf» restano come sono.
static void virgola(wchar_t *s) {
    if (pt_inglese) return;
    for (wchar_t *p = s; *p; p++) {
        if (*p != L'.' || p == s || !iswdigit(p[-1]) || !iswdigit(p[1])) continue;
        wchar_t *i = p - 1;
        while (i > s && iswdigit(i[-1])) i--;
        if (i > s && (iswalpha(i[-1]) || i[-1] == L'.' || (i[-1] == L'-' && i - 1 > s && iswalnum(i[-2])))) continue;
        *p = L',';
    }
}
static int esiste(const char *percorso) {
    wchar_t *w = W(percorso); DWORD a = GetFileAttributesW(w); free(w);
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
static uint64_t dimensione(const char *percorso) {
    wchar_t *w = W(percorso); WIN32_FILE_ATTRIBUTE_DATA fa; uint64_t r = 0;
    if (GetFileAttributesExW(w, GetFileExInfoStandard, &fa)) r = ((uint64_t)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;
    free(w); return r;
}
static void crea_cartella(const char *p) {
    char b[MAX_PATH]; snprintf(b, sizeof b, "%s", p);
    for (char *c = b + 3; *c; c++) if (*c == '\\') { *c = 0; wchar_t *w = W(b); CreateDirectoryW(w, NULL); free(w); *c = '\\'; }
    wchar_t *w = W(b); CreateDirectoryW(w, NULL); free(w);
}
static double adesso(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart / f.QuadPart; }
static int px(double v) { return (int)lround(v * G.S); }

static void stato(const wchar_t *fmt, ...) {
    wchar_t b[1024]; va_list a; va_start(a, fmt); vswprintf(b, 1024, fmt, a); va_end(a);
    SetWindowTextW(G.stato, b);
}
// dai thread di lavoro: il testo arriva alla finestra con un messaggio
static void stato_da_thread(const wchar_t *fmt, ...) {
    wchar_t *b = malloc(sizeof(wchar_t) * 1024); va_list a; va_start(a, fmt); vswprintf(b, 1024, fmt, a); va_end(a);
    PostMessageW(G.win, WM_STATO, 0, (LPARAM)b);
}

// pezzo di un token in forma leggibile: a capo -> ↵, tab -> →
static wchar_t *pezzo_w(Motore *m, int32_t t) {
    char p[256]; motore_pezzo(m, t, p, sizeof p);
    wchar_t *w = W(p);
    int vuoto = 1;
    for (wchar_t *c = w; *c; c++) { if (*c == L'\n') *c = 0x21B5; else if (*c == L'\t') *c = 0x2192; else if (*c == L'\r') *c = L' '; if (*c != L' ') vuoto = 0; }
    if (vuoto) for (wchar_t *c = w; *c; c++) *c = 0x2423;   // ␣
    return w;
}

// ------------------------------------------------------------------ percorsi
static void percorso_sae(int mod, int strato, char *out, int n, int *trovato) {
    const char *nome = strrchr(CAT[mod].repo, '/') + 1;
    snprintf(out, n, "%s\\%s\\layer%d.sae.pt", G.dir_sae, nome, strato);
    *trovato = esiste(out);
    if (*trovato) return;
    // gia' scaricato dalla app Python? cache di Hugging Face
    char base[MAX_PATH];
    const char *home = getenv("USERPROFILE");
    snprintf(base, sizeof base, "%s\\.cache\\huggingface\\hub\\models--Qwen--%s\\snapshots", home ? home : "", nome);
    char cerca[MAX_PATH]; snprintf(cerca, sizeof cerca, "%s\\*", base);
    wchar_t *wc = W(cerca);
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(wc, &fd);
    free(wc);
    if (h == INVALID_HANDLE_VALUE) { snprintf(out, n, "%s\\%s\\layer%d.sae.pt", G.dir_sae, nome, strato); return; }
    do {
        if (fd.cFileName[0] == L'.') continue;
        char *d = U8(fd.cFileName);
        char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\%s\\layer%d.sae.pt", base, d, strato);
        free(d);
        if (esiste(p)) { snprintf(out, n, "%s", p); *trovato = 1; break; }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    if (!*trovato) snprintf(out, n, "%s\\%s\\layer%d.sae.pt", G.dir_sae, nome, strato);
}

static int percorso_modello(int mod, char *out, int n) {
    for (int i = 0; i < 4 && CAT[mod].gguf[i]; i++) {
        snprintf(out, n, "%s\\%s", G.dir_modelli, CAT[mod].gguf[i]);
        if (esiste(out)) return 1;
    }
    snprintf(out, n, "%s\\%s", G.dir_modelli, CAT[mod].gguf[0]);
    return 0;
}

static void percorso_indice(int mod, int strato, char *out, int n) {
    snprintf(out, n, "%s\\%s%s%s_L%d.idx", G.dir_indici, CAT[mod].nome,
             *G.corpus ? "_" : "", G.corpus, strato);
}

static void percorso_corpus(const char *nome, char *out) {
    if (*nome) snprintf(out, PERCORSO, "%s\\%s.txt", G.dir_corpus, nome);
    else snprintf(out, PERCORSO, "%s", G.file_corpus);
}

static void chiave_etichetta(int mod, int strato, int f, char *out, int n) {
    snprintf(out, n, "%sL%d/%d", CAT[mod].pref, strato, f);
}
static const char *etichetta_utente(int strato, int f) {
    char k[128]; chiave_etichetta(G.modello_caricato >= 0 ? G.modello_caricato : G.modello, strato, f, k, sizeof k);
    return etichette_trova(&G.et, k);
}
// Da mostrare: l'etichetta dell'utente, se no il nome di Neuronpedia con davanti "[NP]".
static const char *etichetta_di(int strato, int f) {
    const char *e = etichetta_utente(strato, f);
    if (e) return e;
    static __thread char b[700];
    int mod = G.modello_caricato >= 0 ? G.modello_caricato : G.modello;
    if (G.nomi_mod != mod || strato != CAT[mod].np_strato) return NULL;
    const char *n = nomi_trova(&G.nomi, f);
    if (!n) return NULL;
    snprintf(b, sizeof b, "[NP] %s", n);
    return b;
}

// ------------------------------------------------------------------ configurazione
static void ini_leggi(const wchar_t *chiave, const char *def, char *out, int n) {
    wchar_t *wf = W(G.file_ini), *wd = W(def), b[MAX_PATH];
    GetPrivateProfileStringW(L"sonda", chiave, wd, b, MAX_PATH, wf);
    free(wf); free(wd);
    char *s = U8(b); snprintf(out, n, "%s", s); free(s);
}
static void ini_scrivi(const wchar_t *chiave, const wchar_t *valore) {
    wchar_t *wf = W(G.file_ini);
    WritePrivateProfileStringW(L"sonda", chiave, valore, wf);
    free(wf);
}

static void configura(void) {
    const char *la = getenv("LOCALAPPDATA");
    snprintf(G.dir_dati, MAX_PATH, "%s\\Sonda", la ? la : ".");
    crea_cartella(G.dir_dati);
    snprintf(G.file_ini, MAX_PATH, "%s\\sonda.ini", G.dir_dati);
    char def[MAX_PATH], exe_dir[MAX_PATH];
    wchar_t we[MAX_PATH]; GetModuleFileNameW(NULL, we, MAX_PATH);
    char *e = U8(we); snprintf(exe_dir, MAX_PATH, "%s", e); free(e);
    char *sl = strrchr(exe_dir, '\\'); if (sl) *sl = 0;

    snprintf(def, MAX_PATH, "%s\\modelli", G.dir_dati);   ini_leggi(L"modelli", def, G.dir_modelli, MAX_PATH);
    snprintf(def, MAX_PATH, "%s\\sae", G.dir_dati);       ini_leggi(L"sae", def, G.dir_sae, MAX_PATH);
    snprintf(def, MAX_PATH, "%s\\indici", G.dir_dati);    ini_leggi(L"indici", def, G.dir_indici, MAX_PATH);
    snprintf(def, MAX_PATH, "%s\\etichette.json", G.dir_dati); ini_leggi(L"etichette", def, G.file_etichette, MAX_PATH);
    snprintf(def, MAX_PATH, "%s\\corpus.txt", exe_dir);   ini_leggi(L"corpus", def, G.file_corpus, MAX_PATH);
    crea_cartella(G.dir_modelli); crea_cartella(G.dir_sae); crea_cartella(G.dir_indici);
    snprintf(G.dir_corpus, MAX_PATH, "%s\\corpus", G.dir_dati);
    crea_cartella(G.dir_corpus);
    char b[32];
    ini_leggi(L"modello", "", b, sizeof b);
    char *fine;
    long salvato = strtol(b, &fine, 10);
    G.modello_scelto = *b && !*fine && salvato >= 0 && salvato < N_CAT;
    G.modello = G.modello_scelto ? (int)salvato : 0;
    G.modello_in_coda = -1;
    ini_leggi(L"strato", "-1", b, sizeof b); G.strato = atoi(b);
    if (G.strato < 0 || G.strato >= CAT[G.modello].strati) G.strato = CAT[G.modello].strato_base;
    etichette_carica(&G.et, G.file_etichette);
    ini_leggi(L"lingua", "", b, sizeof b);
    if (!G.lingua_forzata) pt_inglese = !strcmp(b, "en") ? 1 : !strcmp(b, "it") ? 0 : !pt_sistema_italiano();
}

// ================================================================== lavori (thread)
typedef void (*Lavoro)(void *);
static Lavoro lavoro_attivo;  // usato solo dal thread della finestra
typedef struct { Lavoro f; void *arg; } Avvio;

static unsigned __stdcall esegui(void *p) {
    Avvio a = *(Avvio *)p; free(p);
    a.f(a.arg);
    PostMessageW(G.win, WM_STATO, 1, 0);   // sblocca i tasti dopo gli eventuali risultati
    return 0;
}
static void aggiorna_tasti(void);
static void lav_carica(void *arg);
static void aggiorna_dispositivi(void);
static void barra_carica_inizia(int mod);
static void scatta_foto(void);
static int avvia(Lavoro f, void *arg) {
    if (InterlockedCompareExchange(&G.occupato, 1, 0) != 0) { stato(TR(L"Aspetta: sto ancora lavorando.", L"Wait: I'm still working.")); return 0; }
    G.ferma_lavoro = 0;
    Avvio *a = malloc(sizeof *a); a->f = f; a->arg = arg;
    HANDLE h = (HANDLE)_beginthreadex(NULL, 0, esegui, a, 0, NULL);
    if (!h) {
        free(a); InterlockedExchange(&G.occupato, 0);
        stato(TR(L"Non riesco ad avviare il lavoro.", L"Could not start the job.")); return 0;
    }
    CloseHandle(h);
    lavoro_attivo = f;
    if (f == lav_carica) {
        barra_carica_inizia((int)(intptr_t)arg);
        G.disp_modello = IN_CARICA;
        G.disp_sae = IN_ATTESA;
        aggiorna_dispositivi();
    }
    aggiorna_tasti();
    return 1;
}
static void errore_da_thread(const wchar_t *fmt, ...) {
    wchar_t *b = malloc(sizeof(wchar_t) * 1024); va_list a; va_start(a, fmt); vswprintf(b, 1024, fmt, a); va_end(a);
    PostMessageW(G.win, WM_ERRORE, 0, (LPARAM)b);
}

// --- SAE dello strato (nel thread di lavoro)
static int prepara_sae(int strato) {
    if (G.sae_strato == strato) return 1;
    PostMessageW(G.win, WM_SAE_CALCOLO, IN_CARICA, strato);
    if (G.sae_strato >= 0) { sae_chiudi(&G.sae); G.sae_strato = -1; }
    char p[MAX_PATH]; int ok;
    percorso_sae(G.modello_caricato, strato, p, sizeof p, &ok);
    if (!ok) { errore_da_thread(TR(L"Lo SAE dello strato %d non c'è ancora: premi «Scarica strato».", L"The SAE for layer %d is not here yet: pick the layer again from the menu to download it."), strato); return 0; }
    if (sae_apri(&G.sae, p)) { wchar_t *e = W(G.sae.errore); errore_da_thread(TR(L"SAE dello strato %d: %ls", L"SAE for layer %d: %ls"), strato, e); free(e); return 0; }
    if (G.sae.d_model != motore_n_embd(G.m)) {
        errore_da_thread(TR(L"Questo SAE è per vettori da %d numeri, il modello ne ha %d.", L"This SAE is for vectors of %d numbers, the model has %d."), G.sae.d_model, motore_n_embd(G.m));
        sae_chiudi(&G.sae); return 0;
    }
    sae_attiva_gpu(&G.sae, motore_gpu(G.m));
    G.sae_strato = strato;
    PostMessageW(G.win, WM_SAE_CALCOLO, G.sae.gpu ? SU_GPU : SU_CPU, strato);
    return 1;
}

// Segnala subito il ritorno alla CPU, anche durante indici e confronti lunghi.
static void codifica_sae(const float *h, int n, int k, int *idx, float *val) {
    int era_gpu = G.sae.gpu != NULL;
    sae_codifica_molti(&G.sae, h, n, k, idx, val, NULL);
    if (era_gpu && !G.sae.gpu) PostMessageW(G.win, WM_SAE_CALCOLO, SU_CPU, G.sae_strato);
}

// --- norma tipica del residual (come lab.py: mediana, primo token escluso)
static int per_float(const void *a, const void *b) { float x = *(const float *)a, y = *(const float *)b; return x < y ? -1 : x > y; }
static float norma_tipica(int strato) {
    if (G.norma[strato] > 0) return G.norma[strato];
    const char *t = "Il pescatore torna al porto all'alba. The weather today is mild and the "
                    "market opens at eight. def somma(a, b): return a + b";
    int32_t tok[256]; int n = motore_tokenizza(G.m, t, tok, 256);
    float *h = motore_leggi(G.m, tok, n, strato);
    if (!h) return 1;
    int D = motore_n_embd(G.m);
    float *nn = malloc(sizeof(float) * n);
    for (int i = 1; i < n; i++) { double s = 0; for (int d = 0; d < D; d++) s += (double)h[(size_t)i * D + d] * h[(size_t)i * D + d]; nn[i - 1] = (float)sqrt(s); }
    qsort(nn, n - 1, sizeof(float), per_float);
    int m = n - 1;
    G.norma[strato] = m % 2 ? nn[m / 2] : nn[m / 2 - 1];   // torch.median: il valore piu' basso dei due centrali
    free(nn); free(h);
    return G.norma[strato];
}

// --- 0. carica modello
static void su_avanza(float x, void *ud) { (void)ud; InterlockedExchange(&G.carica_av, x < 0 ? -1 : (LONG)(x * 1000)); }
static void lav_carica(void *arg) {
    int mod = (int)(intptr_t)arg;
    char p[MAX_PATH];
    if (!percorso_modello(mod, p, sizeof p)) {
        if (CAT[mod].dl_url) errore_da_thread(TR(L"%hs non è ancora sul PC: premi «Scarica il modello» (%.1f GB).", L"%hs is not on this PC yet: press «Download model» (%.1f GB)."), CAT[mod].nome, CAT[mod].dl_byte / 1e9);
        else { wchar_t *w = W(p); errore_da_thread(TR(L"Manca il file del modello: %ls", L"Model file missing: %ls"), w); free(w); }
        PostMessageW(G.win, WM_FINE_CARICA, 0, -1); return;
    }
    MEMORYSTATUSEX ms = {sizeof ms}; GlobalMemoryStatusEx(&ms);
    uint64_t serve = dimensione(p);
    InterlockedExchange64(&G.carica_byte, (LONG64)serve);
    stato_da_thread(TR(L"Carico %hs (%.1f GB; RAM libera %.1f GB)…", L"Loading %hs (%.1f GB; free RAM %.1f GB)…"), CAT[mod].nome, serve / 1e9, ms.ullAvailPhys / 1e9);
    EnterCriticalSection(&G.cs_m);
    if (G.sae_strato >= 0) { sae_chiudi(&G.sae); G.sae_strato = -1; }
    if (G.m) { motore_chiudi(G.m); G.m = NULL; }
    G.modello_caricato = -1;
    LeaveCriticalSection(&G.cs_m);
    double t0 = adesso();
    char err[512];
    motore_avanzamento(su_avanza, NULL);
    Motore *m = motore_apri(p, err, sizeof err);
    motore_avanzamento(NULL, NULL);
    EnterCriticalSection(&G.cs_m);
    G.m = m;
    if (m) { G.modello_caricato = mod; memset(G.norma, 0, sizeof G.norma); }
    LeaveCriticalSection(&G.cs_m);
    if (!m) { wchar_t *w = W(err); errore_da_thread(L"%ls", w); free(w); PostMessageW(G.win, WM_FINE_CARICA, 0, -1); return; }
    double s = adesso() - t0;
    if (!motore_gpu(m) && serve > ms.ullAvailPhys)
        stato_da_thread(TR(L"%hs pronto (%.1f s). Attenzione: pesa %.1f GB e di RAM libera ce n'erano %.1f: sarà lento.", L"%hs ready (%.1f s). Warning: it takes %.1f GB and only %.1f GB of RAM were free: it will be slow."),
                        CAT[mod].nome, s, serve / 1e9, ms.ullAvailPhys / 1e9);
    else {
        wchar_t *w = W(motore_gpu(m) ? motore_calcolo(m) : motore_processore());
        stato_da_thread(TR(L"%hs pronto in %.1f s · %d strati · %d numeri per token · %ls", L"%hs ready in %.1f s · %d layers · %d numbers per token · %ls"), CAT[mod].nome, s,
                        motore_n_strati(m), motore_n_embd(m), w);
        free(w);
    }
    PostMessageW(G.win, WM_FINE_CARICA, 0, mod);
}

// --- 1. analizza
typedef struct { char *testo; int strato; } ArgAnalisi;
static void lav_analizza(void *p) {
    ArgAnalisi *a = p;
    if (!G.m) { errore_da_thread(TR(L"Nessun modello caricato.", L"No model loaded.")); goto fine; }
    if (!prepara_sae(a->strato)) goto fine;
    int32_t tok[MAX_TOK];
    int n = motore_tokenizza(G.m, a->testo, tok, MAX_TOK);
    if (n <= 0) { errore_da_thread(TR(L"Scrivi un testo.", L"Write some text.")); goto fine; }
    stato_da_thread(TR(L"Leggo lo strato %d…", L"Reading layer %d…"), a->strato);
    double t0 = adesso();
    float *h = motore_leggi(G.m, tok, n, a->strato);
    if (!h) { errore_da_thread(TR(L"Lettura dello strato non riuscita.", L"Could not read the layer.")); goto fine; }
    double t1 = adesso();
    int k = CAT[G.modello_caricato].k, D = G.sae.d_model;
    Analisi *an = calloc(1, sizeof *an);
    an->n = n; an->k = k; an->strato = a->strato; an->d_sae = G.sae.d_sae;
    an->idx = malloc(sizeof(int) * n * k); an->val = malloc(sizeof(float) * n * k);
    codifica_sae(h, n, k, an->idx, an->val);
    an->s_modello = t1 - t0; an->s_sae = adesso() - t1;
    // materia oscura (come passo2: primo token escluso)
    if (n > 1) {
        float *ric = malloc(sizeof(float) * D);
        double *media = calloc(D, sizeof(double)), err = 0, tot = 0;
        for (int i = 1; i < n; i++) for (int d = 0; d < D; d++) media[d] += h[(size_t)i * D + d] / (n - 1);
        for (int i = 1; i < n; i++) {
            sae_ricostruisci(&G.sae, k, an->idx + i * k, an->val + i * k, ric);
            for (int d = 0; d < D; d++) { double e = h[(size_t)i * D + d] - ric[d], q = h[(size_t)i * D + d] - media[d]; err += e * e; tot += q * q; }
        }
        an->materia_oscura = tot > 0 ? err / tot : 0;
        free(ric); free(media);
    }
    an->pezzi = malloc(sizeof(wchar_t *) * n);
    for (int i = 0; i < n; i++) an->pezzi[i] = pezzo_w(G.m, tok[i]);
    free(h);
    PostMessageW(G.win, WM_FINE_ANALISI, 0, (LPARAM)an);
fine:
    free(a->testo); free(a);
}

// --- 2. confronta
typedef struct { char **a, **b; int na, nb, strato, quante; } ArgConfronto;
typedef struct { int f; int lato; float diff, ma, mb; } RigaC;
typedef struct { RigaC *r; int n; int strato; } Confronto;

// Il confronto chat usa la posizione che predice la prima parola dell'assistente.
// La stessa posizione deve essere usata per lo SAE e per la direzione A−B.
static int token_confronto(const char *testo, int32_t *tok) {
    return CAT[G.modello_caricato].chat_qwen3
        ? motore_tokenizza_qwen3(G.m, testo, tok, MAX_TOK)
        : motore_tokenizza(G.m, testo, tok, MAX_TOK);
}
static int inizio_confronto(int n) { return CAT[G.modello_caricato].chat_qwen3 ? n - 1 : 1; }

static float *medie_sae(char **frasi, int n, int strato) {
    int F = G.sae.d_sae, k = CAT[G.modello_caricato].k;
    float *m = calloc(F, sizeof(float)); long tot = 0;
    for (int s = 0; s < n && !G.ferma_lavoro; s++) {
        int32_t tok[MAX_TOK]; int nt = token_confronto(frasi[s], tok);
        if (nt < 0) { free(m); return NULL; }
        if (nt < 2) continue;
        float *h = motore_leggi(G.m, tok, nt, strato);
        if (!h) { free(m); return NULL; }
        int da = inizio_confronto(nt), righe = nt - da;
        int *I = malloc(sizeof(int) * righe * k); float *V = malloc(sizeof(float) * righe * k);
        codifica_sae(h + (size_t)da * G.sae.d_model, righe, k, I, V);
        for (int j = 0; j < righe * k; j++) m[I[j]] += V[j];
        tot += righe; free(I); free(V); free(h);
    }
    for (int f = 0; f < F; f++) m[f] /= tot ? tot : 1;
    return m;
}

static void lav_confronta(void *p) {
    ArgConfronto *a = p;
    if (!G.m) { errore_da_thread(TR(L"Nessun modello caricato.", L"No model loaded.")); goto fine; }
    if (!prepara_sae(a->strato)) goto fine;
    stato_da_thread(TR(L"Confronto %d frasi contro %d allo strato %d…", L"Comparing %d sentences against %d at layer %d…"), a->na, a->nb, a->strato);
    float *ma = medie_sae(a->a, a->na, a->strato), *mb = medie_sae(a->b, a->nb, a->strato);
    if (!ma || !mb) {
        free(ma); free(mb);
        errore_da_thread(TR(L"Verifica le frasi dei due gruppi. Limite di 512 token inclusi i marcatori di chat.",
                            L"Check both groups. Limit of 512 tokens including chat markers."));
        goto fine;
    }
    if (G.ferma_lavoro) { free(ma); free(mb); stato_da_thread(TR(L"Confronto interrotto.", L"Comparison stopped.")); goto fine; }
    int F = G.sae.d_sae;
    Confronto *c = calloc(1, sizeof *c);
    c->strato = a->strato;
    c->r = malloc(sizeof(RigaC) * a->quante * 2);
    for (int lato = 0; lato < 2; lato++) {
        char *preso = calloc(F, 1);
        for (int q = 0; q < a->quante; q++) {
            int best = -1; float bv = 0;
            for (int f = 0; f < F; f++) {
                if (preso[f]) continue;
                float d = lato == 0 ? ma[f] - mb[f] : mb[f] - ma[f];
                if (best < 0 || d > bv) { best = f; bv = d; }
            }
            preso[best] = 1;
            c->r[c->n++] = (RigaC){best, lato, bv, ma[best], mb[best]};
        }
        free(preso);
    }
    free(ma); free(mb);
    PostMessageW(G.win, WM_FINE_CONFRONTO, 0, (LPARAM)c);
fine:
    for (int i = 0; i < a->na; i++) free(a->a[i]);
    for (int i = 0; i < a->nb; i++) free(a->b[i]);
    free(a->a); free(a->b); free(a);
}

// --- 3. steering
enum { ST_INIZIALE, ST_SOMMA, ST_SPEGNI, ST_DWARFSTAR };
enum { ST_AGGIUNGI, ST_ATTENUA, ST_CONTINUA, ST_SPENTA, ST_FASCIA };
enum { DURATA_ST = 12, DURATA_MAX = 500 };   // token del decadimento: valore di partenza e massimo
typedef struct {
    char *prompt; int strato, modo_ab, spegni, iniziale, aggiungi, feature, max_tok, durata, dwarfstar, da, fino; char *inizio; float forza, temp; uint32_t seme;
    int remoto; ServerSSH server;   // DwarfStar sul server
    char **a, **b; int na, nb;
} ArgGenera;
typedef struct { int quale; } CtxPezzo;
static void su_pezzo(const char *t, void *ud) {
    CtxPezzo *c = ud;
    wchar_t *w = W(t);
    PostMessageW(G.win, WM_PEZZO, c->quale, (LPARAM)w);
}
static float *media_residual(char **frasi, int n, int strato) {
    int D = motore_n_embd(G.m);
    double *s = calloc(D, sizeof(double)); long tot = 0;
    for (int i = 0; i < n; i++) {
        int32_t tok[MAX_TOK]; int nt = token_confronto(frasi[i], tok);
        if (nt < 0) { free(s); return NULL; }
        if (nt < 2) continue;
        float *h = motore_leggi(G.m, tok, nt, strato);
        if (!h) { free(s); return NULL; }
        int da = inizio_confronto(nt);
        for (int t = da; t < nt; t++) for (int d = 0; d < D; d++) s[d] += h[(size_t)t * D + d];
        tot += nt - da; free(h);
    }
    float *m = malloc(sizeof(float) * D);
    for (int d = 0; d < D; d++) m[d] = (float)(s[d] / (tot ? tot : 1));
    free(s);
    return m;
}
// Le direzioni di DwarfStar, una per strato: ultimo token prima della risposta, coppie riga per riga.
static float *direzioni_dwarfstar(ArgGenera *a, int coppie) {
    int D = motore_n_embd(G.m), L = motore_n_strati(G.m), ok = 1;
    double *s[2] = {calloc((size_t)L * D, sizeof(double)), calloc((size_t)L * D, sizeof(double))};
    float *dirs = calloc((size_t)L * D, sizeof(float));
    for (int g = 0; g < 2; g++) for (int i = 0; ok && i < coppie && !G.ferma_lavoro; i++) {
        int32_t tok[MAX_TOK]; int n = token_confronto(g ? a->b[i] : a->a[i], tok);
        ok = n > 0 && motore_leggi_fascia(G.m, tok, n, a->da, a->fino, s[g]);
    }
    for (int l = a->da; ok && l <= a->fino && !G.ferma_lavoro; l++)
        ok = direzione_dwarfstar(s[0] + (size_t)l * D, s[1] + (size_t)l * D, coppie, D, dirs + (size_t)l * D);
    free(s[0]); free(s[1]);
    if (!ok) { free(dirs); return NULL; }
    return dirs;
}
// "Spegni": dove la feature e' accesa si toglie esattamente il suo contributo (valore x freccia di
// scrittura), dove e' spenta non si tocca nulla. Il primo token (pozzo dell'attenzione) resta com'e'.
typedef struct { int f, blocchi, prompt_tok, prompt_on, gen_tok, gen_on; const float *dir; } Spegni;
static void spegni_feature(float *h, int n, int d, int pos0, void *ud) {
    Spegni *sp = ud;
    int K = CAT[G.modello_caricato].k;
    int *I = malloc(sizeof(int) * n * K), *acc = malloc(sizeof(int) * n); float *V = malloc(sizeof(float) * n * K);
    sae_codifica_molti(&G.sae, h, n, K, I, V, acc);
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

static void lav_genera_pod(ArgGenera *a, int coppie);
static void lav_genera(void *p) {
    ArgGenera *a = p;
    float *v = NULL, *dirs = NULL;
    int coppie = a->na < a->nb ? a->na : a->nb;
    if (a->remoto) { lav_genera_pod(a, coppie); goto fine; }
    if (!G.m) { errore_da_thread(TR(L"Nessun modello caricato.", L"No model loaded.")); goto fine; }
    if (!a->dwarfstar && a->strato < 1) { errore_da_thread(TR(L"Lo steering si può fare dallo strato 1 in su.", L"Steering works from layer 1 up.")); goto fine; }
    int D = motore_n_embd(G.m);
    stato_da_thread(TR(L"Preparo il vettore…", L"Preparing the vector…"));
    float nt = a->aggiungi || (!a->iniziale && !a->spegni && !a->dwarfstar) ? norma_tipica(a->strato) : 0;
    v = malloc(sizeof(float) * D);
    wchar_t cosa[512];
    if (a->dwarfstar) {
        if (!coppie) { errore_da_thread(TR(L"Il directional steering usa la differenza A−B: servono frasi in tutti e due i gruppi (scheda Confronta).", L"Directional steering uses the A−B difference: it needs sentences in both groups (Compare tab).")); goto fine; }
        if (!(dirs = direzioni_dwarfstar(a, coppie))) {
            errore_da_thread(TR(L"Non riesco a calcolare le direzioni. Controlla che A e B siano diversi e sotto i 512 token.",
                                L"Could not compute the directions. Check that A and B differ and stay under 512 tokens."));
            goto fine;
        }
    } else if (!a->modo_ab) {
        if (!prepara_sae(a->strato)) goto fine;
        if (a->feature < 0 || a->feature >= G.sae.d_sae) { errore_da_thread(TR(L"La feature va da 0 a %d.", L"Features go from 0 to %d."), G.sae.d_sae - 1); goto fine; }
        sae_direzione(&G.sae, a->feature, v);
        const char *e = etichetta_di(a->strato, a->feature);
        wchar_t *we = W(e ? e : "");
        swprintf(cosa, 512, L"feature %d%ls%ls%ls", a->feature, e ? L" (" : L"", we, e ? L")" : L"");
        free(we);
    } else {
        if (!a->na || !a->nb) { errore_da_thread(TR(L"Per la differenza A−B servono frasi in tutti e due i gruppi (scheda Confronta).", L"The A−B difference needs sentences in both groups (Compare tab).")); goto fine; }
        float *ma = media_residual(a->a, a->na, a->strato), *mb = media_residual(a->b, a->nb, a->strato);
        if (!ma || !mb) {
            free(ma); free(mb);
            errore_da_thread(TR(L"Controlla le frasi A e B. Massimo 512 token inclusi i marcatori di chat.",
                                L"Check A and B. Maximum 512 tokens including chat markers."));
            goto fine;
        }
        double n2 = 0;
        for (int d = 0; d < D; d++) { v[d] = ma[d] - mb[d]; n2 += (double)v[d] * v[d]; }
        for (int d = 0; d < D; d++) v[d] /= (float)sqrt(n2 > 0 ? n2 : 1);
        free(ma); free(mb);
        swprintf(cosa, 512, TR(L"direzione A−B (%d contro %d frasi)", L"A−B direction (%d vs %d sentences)"), a->na, a->nb);
    }
    Spegni sp = {.f = a->feature, .dir = v};
    if (a->iniziale) {
        if (!direzione_unitaria(v, D)) {
            errore_da_thread(TR(L"Direzione nulla. Scegli un’altra feature o due gruppi diversi.",
                                L"Zero direction. Choose another feature or two different groups."));
            goto fine;
        }
    } else if (!a->spegni && !a->dwarfstar) {
        for (int d = 0; d < D; d++) v[d] *= a->forza * nt;
    }
    CtxPezzo c0 = {0}, c1 = {1};
    motore_inizio(G.m, a->inizio);   // uguale nei due testi: la differenza resta solo lo steering
    if (a->inizio) { su_pezzo(a->inizio, &c0); su_pezzo(a->inizio, &c1); }
    stato_da_thread(TR(L"Genero l'originale…", L"Generating the original…"));
    double t0 = adesso();
    int (*genera)(Motore *,const char *,int,const float *,int,float,uint32_t,float,MotorePezzo,void *,volatile int *) =
        CAT[G.modello_caricato].chat_qwen3 ? motore_genera_qwen3 : motore_genera;
    int n0 = genera(G.m, a->prompt, a->strato, NULL, a->max_tok, a->temp, a->seme, 1.15f, su_pezzo, &c0, &G.ferma_lavoro);
    double t1 = adesso();
    int n1 = 0;
    if (n0 >= 0 && !G.ferma_lavoro) {
        stato_da_thread(TR(L"Genero la seconda risposta…", L"Generating the second response…"));
        const float *somma = NULL;
        if (a->dwarfstar) motore_dwarfstar(G.m, a->da, a->fino, dirs, a->forza, a->durata);
        else if (a->aggiungi) motore_direzione(G.m, a->strato, v, MOTORE_SOMMA, a->forza * nt, a->durata);
        else if (a->iniziale) motore_direzione(G.m, a->strato, v, MOTORE_PROIEZIONE, a->forza / 100, a->durata);
        else if (a->spegni) motore_modifica(G.m, a->strato, spegni_feature, &sp);
        else somma = v;
        n1 = genera(G.m, a->prompt, a->strato, somma, a->max_tok, a->temp, a->seme, 1.15f, su_pezzo, &c1, &G.ferma_lavoro);
        motore_modifica(G.m, a->strato, NULL, NULL);
    }
    motore_inizio(G.m, NULL);
    if (n0 < 0 || n1 < 0) {
        errore_da_thread(TR(L"Confronto interrotto. Verifica lo strato e la lunghezza del prompt.",
                            L"Comparison interrupted. Check the layer and prompt length."));
        goto fine;
    }
    wchar_t *info = malloc(sizeof(wchar_t) * 1024), f1[32], f2[32];
    swprintf(f1, 32, L"%+.2f", a->forza); virgola(f1);
    swprintf(f2, 32, L"%.1f", n0 > 0 ? n0 / (t1 - t0) : 0.0); virgola(f2);
    wchar_t cala[64];
    if (a->durata) swprintf(cala, 64, TR(L"fade %d token", L"fade %d tokens"), a->durata);
    else wcscpy(cala, TR(L"costante", L"constant"));
    const wchar_t *con_inizio = a->inizio ? TR(L" · inject nei due testi", L" · inject in both texts") : L"";
    if (a->dwarfstar) {
        swprintf(f1, 32, L"%.5g", a->forza); virgola(f1);
        swprintf(info, 1024, TR(L"Directional steering · strati %d-%d · A−B (%d %ls) · forza %ls, %ls · %d token generati a destra%ls",
                                L"Directional steering · layers %d-%d · A−B (%d %ls) · strength %ls, %ls · %d tokens generated on the right%ls"),
                 a->da, a->fino, coppie, coppie==1 ? TR(L"coppia",L"pair") : TR(L"coppie",L"pairs"), f1, cala, n1, con_inizio);
    } else if (a->aggiungi) {
        swprintf(f1, 32, L"%.5g", a->forza); virgola(f1);
        swprintf(info, 1024, TR(L"Strato %d · %ls · aggiunta con forza %ls, %ls · %d token generati a destra%ls",
                                L"Layer %d · %ls · added at strength %ls, %ls · %d tokens generated on the right%ls"),
                 a->strato, cosa, f1, cala, n1, con_inizio);
    } else if (a->iniziale) {
        swprintf(f1, 32, L"%.5g", fabsf(a->forza)); virgola(f1);
        const wchar_t *azione = a->forza < 0 ? TR(L"amplificazione", L"boost") : TR(L"attenuazione", L"reduction");
        swprintf(info, 1024, TR(L"Strato %d · %ls · %ls iniziale %ls%%, %ls · %d token generati a destra",
                                L"Layer %d · %ls · initial %ls %ls%%, %ls · %d tokens generated on the right"),
                 a->strato, cosa, azione, f1, cala, n1);
    } else if (a->spegni)
        swprintf(info, 1024, TR(L"Strato %d · %ls spenta · era accesa su %d di %d token del prompt e su %d di %d token scritti%ls · %ls token al secondo",
                                L"Layer %d · %ls switched off · it fired on %d of %d prompt tokens and %d of %d written tokens%ls · %ls tokens per second"),
                 a->strato, cosa, sp.prompt_on, sp.prompt_tok, sp.gen_on, sp.gen_tok,
                 sp.prompt_on + sp.gen_on ? L"" : TR(L" (mai accesa: il testo non può cambiare)", L" (never fired: the text cannot change)"), f2);
    else swprintf(info, 1024, TR(L"Strato %d · %ls · forza %ls (= %.0f su una lunghezza tipica di %.0f) · %ls token al secondo", L"Layer %d · %ls · strength %ls (= %.0f on a typical length of %.0f) · %ls tokens per second"),
             a->strato, cosa, f1, fabsf(a->forza) * nt, nt, f2);
    PostMessageW(G.win, WM_FINE_GENERA, 0, (LPARAM)info);
fine:
    free(v); free(dirs); free(a->inizio); free(a->prompt);
    for (int i = 0; i < a->na; i++) free(a->a[i]);
    for (int i = 0; i < a->nb; i++) free(a->b[i]);
    free(a->a); free(a->b); free(a);
}

// --- 4. indice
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
static int progresso_web(int fatti, int totale, const char *fonte, void *ud) {
    (void)ud;
    stato_da_thread(TR(L"Scarico il corpus · %hs · %d/%d", L"Downloading the corpus · %hs · %d/%d"), fonte, fatti, totale);
    return G.ferma_lavoro;
}

static int prepara_web(void) {
    char file[PERCORSO], fonti[PERCORSO], err[512] = "";
    percorso_corpus("web", file);
    percorso_corpus("web.fonti", fonti);
    if (esiste(file) && esiste(fonti)) return 1;
    int r = corpus_scarica_web(file, fonti, progresso_web, NULL, err, sizeof err);
    if (r == 1) { stato_da_thread(TR(L"Download del corpus annullato.", L"Corpus download cancelled.")); return 0; }
    if (r) {
        wchar_t *e = W(err);
        errore_da_thread(TR(L"Download del corpus non riuscito · %ls", L"Corpus download failed · %ls"), e);
        free(e);
        return 0;
    }
    return 1;
}

static void lav_web(void *arg) {
    (void)arg;
    if (prepara_web()) PostMessageW(G.win, WM_CORPUS, 0, (LPARAM)_strdup("web"));
}

// GetOpenFileName restituisce un percorso intero oppure la cartella
// seguita dai nomi dei file, tutti separati da NUL.
static void lav_importa(void *arg) {
    wchar_t *buf = arg, *nomi = buf + wcslen(buf) + 1;
    int multipli = *nomi != 0, n = 0;
    if (!multipli) { nomi = buf; n = 1; }
    else for (wchar_t *p = nomi; *p; p += wcslen(p) + 1) n++;
    const wchar_t **file = calloc(n, sizeof *file);
    wchar_t *p = nomi;
    for (int i = 0; i < n; i++, p += wcslen(p) + 1) {
        if (!multipli) file[i] = p;
        else {
            size_t len = wcslen(buf) + wcslen(p) + 2;
            wchar_t *f = malloc(len * sizeof *f);
            swprintf(f, len, L"%ls\\%ls", buf, p);
            file[i] = f;
        }
    }
    wchar_t base[96] = {0}, nome[144];
    const wchar_t *inizio = wcsrchr(file[0], L'\\');
    wcsncpy(base, inizio ? inizio + 1 : file[0], 80);
    wchar_t *ext = wcsrchr(base, L'.');
    if (ext && !_wcsicmp(ext, L".txt")) *ext = 0;
    if (!*base) wcscpy(base, TR(L"Testi", L"Texts"));
    char *id = NULL, dest[PERCORSO], err[512] = "";
    for (int i = 1; ; i++) {
        if (n > 1) swprintf(nome, 144, L"%ls + %d", base, n - 1);
        else wcscpy(nome, base);
        if (i > 1) swprintf(nome + wcslen(nome), 32, L" (%d)", i);
        if (!_wcsicmp(nome,L"web") || !_wcsicmp(nome,L"web.fonti") || !_wcsicmp(nome,L"esempi")) continue;
        id = U8(nome); percorso_corpus(id, dest);
        if (!esiste(dest)) break;
        free(id);
    }
    stato_da_thread(TR(L"Importo %d file…", L"Importing %d files…"), n);
    char **file8 = malloc(sizeof(char *) * n);
    for (int i = 0; i < n; i++) file8[i] = U8(file[i]);
    int r_imp = corpus_importa((const char **)file8, n, dest, &G.ferma_lavoro, err, sizeof err);
    for (int i = 0; i < n; i++) free(file8[i]);
    free(file8);
    if (r_imp) {
        wchar_t *e = W(err); errore_da_thread(TR(L"Importazione non riuscita · %ls", L"Import failed · %ls"), e); free(e); free(id);
    } else PostMessageW(G.win, WM_CORPUS, 0, (LPARAM)id);
    if (multipli) for (int i = 0; i < n; i++) free((void *)file[i]);
    free(file); free(buf);
}

// Ogni testo passa da solo nel modello. Solo lo SAE lavora sui vettori
// di più testi insieme, conservando per ciascuno la posizione originale.
typedef struct {
    int n, frase[MAX_TOK], pos[MAX_TOK];
    float *h, *val;
    int *idx;
} Lotto;

static void codifica_lotto(Indice *ix, Lotto *l, int k) {
    codifica_sae(l->h, l->n, k, l->idx, l->val);
    for (int i = 0; i < l->n; i++)
        indice_aggiungi(ix, l->frase[i], l->pos[i], k, l->idx + i*k, l->val + i*k);
    ix->n_token += l->n;
    l->n = 0;
}

// ================================================================== nomi alle feature
// Un modello piccolo che sa conversare (Qwen3-4B-Instruct) guarda i 12 esempi piu' forti della
// feature e propone un nome. Provato alla cieca su 20 feature del 1.7B, strato 14, testo dal web:
// un giudice riconosce dal nome dove la feature si accende nel 72% dei casi (a caso: 50%).
#define NOMI_FILE "Qwen3-4B-Instruct-2507-Q4_K_M.gguf"
#define NOMI_URL  "https://huggingface.co/unsloth/Qwen3-4B-Instruct-2507-GGUF/resolve/main/" NOMI_FILE
#define NOMI_BYTE 2497281120ull
#define NOMI_SHA  "3605803b982cb64aead44f6c1b2ae36e3acdb41d8e46c8a94c6533bc4c67e597"
static void percorso_nominatore(char *out, int n) { snprintf(out, n, "%s\\%s", G.dir_modelli, NOMI_FILE); }
static int prog_nominatore(uint64_t fatto, uint64_t tot, void *ud) {
    (void)ud; stato_da_thread(TR(L"Scarico il modello che propone i nomi: %.2f di %.2f GB", L"Downloading the model that suggests names: %.2f of %.2f GB"), fatto / 1e9, tot / 1e9);
    return G.ferma_lavoro;
}
static int prog_impronta_nomi(uint64_t fatto, uint64_t tot, void *ud) {
    (void)ud; stato_da_thread(TR(L"Controllo che il file sia integro (impronta SHA-256): %.0f%%", L"Checking the file is intact (SHA-256 hash): %.0f%%"), tot ? 100.0 * fatto / tot : 0.0);
    return G.ferma_lavoro;
}
static void lav_nome(void *arg) {
    int f = (int)(intptr_t)arg;
    char p[MAX_PATH], err[512];
    percorso_nominatore(p, sizeof p);
    if (!G.nominatore && !esiste(p)) {
        int r = scarica_file(NOMI_URL, p, prog_nominatore, NULL, err, sizeof err);
        if (r == 1) { stato_da_thread(TR(L"Download interrotto. Riprendendo, si riparte da dove era.", L"Download stopped. Restarting it resumes where it left off.")); return; }
        if (r < 0) { wchar_t *w = W(err); errore_da_thread(TR(L"Download del modello non riuscito: %ls", L"Model download failed: %ls"), w); free(w); return; }
        char h[65];
        if (impronta_sha256(p, h, prog_impronta_nomi, NULL) || strcmp(h, NOMI_SHA)) {
            if (!G.ferma_lavoro) { pt_cancella(p); errore_da_thread(TR(L"Il file scaricato non è identico a quello pubblicato (impronta diversa): l'ho cancellato. Riprova.", L"The downloaded file is not identical to the published one (different hash): I deleted it. Try again.")); }
            return;
        }
    }
    if (!G.nominatore) {
        stato_da_thread(TR(L"Carico il modello che propone i nomi (Qwen3-4B-Instruct)…", L"Loading the model that suggests names (Qwen3-4B-Instruct)…"));
        G.nominatore = motore_apri(p, err, sizeof err);
        if (!G.nominatore) { wchar_t *w = W(err); errore_da_thread(L"%ls", w); free(w); return; }
    }
    // gli esempi: la parola accesa e il contesto, con la parola tra ⟦ ⟧
    size_t cap = 16384, k = 0; char *es = malloc(cap); es[0] = 0;
    int n_es = 0;
    EnterCriticalSection(&G.cs_m);
    if (G.m && G.ix && f >= 0 && f < G.ix->d_sae) {
        Occorrenza *o = G.ix->occ + (size_t)f * INDICE_TOP;
        for (int i = 0; i < INDICE_TOP && o[i].v > 0; i++) {
            int32_t tok[MAX_TOK]; int nt = motore_tokenizza(G.m, G.ix->frasi[o[i].frase], tok, MAX_TOK);
            int q = o[i].pos; if (q >= nt) continue;
            int lo = q - 16 < 1 ? 1 : q - 16, hi = q + 6 < nt ? q + 6 : nt;
            char parola[256]; int l = motore_pezzo(G.m, tok[q], parola, sizeof parola - 1); parola[l > 0 ? l : 0] = 0;
            k += snprintf(es + k, cap - k, TR("%d. parola accesa: «%s» (intensità %.0f)\n   contesto: ", "%d. active word: «%s» (strength %.0f)\n   context: "), ++n_es, parola, o[i].v);
            for (int j = lo; j < hi && k < cap - 600; j++) {
                char b[256]; int lb = motore_pezzo(G.m, tok[j], b, sizeof b - 1); b[lb > 0 ? lb : 0] = 0;
                for (char *c = b; *c; c++) if (*c == '\n' || *c == '\r' || *c == '\t') *c = ' ';
                k += snprintf(es + k, cap - k, j == q ? "⟦%s⟧" : "%s", b);
            }
            k += snprintf(es + k, cap - k, "\n");
        }
    }
    LeaveCriticalSection(&G.cs_m);
    if (!n_es) { free(es); errore_da_thread(TR(L"Questa feature non ha esempi nel corpus: niente da cui dedurre un nome.", L"This feature has no examples in the corpus: nothing to infer a name from.")); return; }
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
    char *domanda = malloc(strlen(istr) + k + 1); strcpy(domanda, istr); strcat(domanda, es); free(es);
    stato_da_thread(TR(L"Il modello sta leggendo i %d esempi della feature %d…", L"The model is reading the %d examples of feature %d…"), n_es, f);
    char risposta[4096];
    int r = motore_chat(G.nominatore, domanda, 400, risposta, sizeof risposta, &G.ferma_lavoro);
    free(domanda);
    if (G.ferma_lavoro) { stato_da_thread(TR(L"Fermato.", L"Stopped.")); return; }
    if (r < 0) { errore_da_thread(TR(L"Il modello che propone i nomi non ha risposto.", L"The model that suggests names did not answer.")); return; }
    // l'ultima riga "NOME:" (o NAME:), altrimenti l'ultima riga non vuota
    char *nome = NULL;
    for (char *c = risposta; (c = strstr(c, TR("NOME:", "NAME:"))); c += 5) nome = c + 5;
    if (!nome) { nome = risposta; for (char *c = risposta; *c; c++) if (*c == '\n' && c[1] && c[1] != '\n') nome = c + 1; }
    while (*nome == ' ' || *nome == '*' || *nome == '"') nome++;
    char *fine = strchr(nome, '\n'); if (fine) *fine = 0;
    for (int l = (int)strlen(nome); l > 0 && strchr(" *\".", nome[l - 1]); l--) nome[l - 1] = 0;
    char *pacco = malloc(strlen(nome) + 16); sprintf(pacco, "%d\t%s", f, nome);
    PostMessageW(G.win, WM_NOME, 0, (LPARAM)pacco);
}

static void lav_indice(void *p) {
    int strato = (int)(intptr_t)p;
    if (!G.m) { errore_da_thread(TR(L"Nessun modello caricato.", L"No model loaded.")); return; }
    if (!prepara_sae(strato)) return;
    if (!strcmp(G.corpus, "web") && !prepara_web()) return;
    char file[PERCORSO]; percorso_corpus(G.corpus, file);
    char *c = leggi_file(file, NULL);
    if (!c) { wchar_t *w = W(file); errore_da_thread(TR(L"Manca il corpus: %ls", L"Corpus missing: %ls"), w); free(w); return; }
    int n; char **frasi = *G.corpus ? corpus_pezzi(c, &n) : righe_di(c, &n);
    free(c);
    Indice *ix = indice_nuovo(G.sae.d_sae, n, frasi);
    int k = CAT[G.modello_caricato].k, d = G.sae.d_model;
    Lotto l = {0};
    l.h = malloc(sizeof(float) * MAX_TOK * d);
    l.idx = malloc(sizeof(int) * MAX_TOK * k);
    l.val = malloc(sizeof(float) * MAX_TOK * k);
    if (!l.h || !l.idx || !l.val) { errore_da_thread(TR(L"Memoria insufficiente per l'indice.", L"Not enough memory for the index.")); goto fine; }
    double t0 = adesso();
    for (int s = 0; s < n && !G.ferma_lavoro; s++) {
        int32_t tok[MAX_TOK]; int nt = motore_tokenizza(G.m, frasi[s], tok, MAX_TOK);
        if (nt < 2) continue;
        float *h = motore_leggi(G.m, tok, nt, strato);
        if (!h) { errore_da_thread(TR(L"Errore del modello sul testo %d. Indice non salvato.", L"Model error on text %d. Index not saved."), s + 1); goto fine; }
        for (int t = 1; t < nt; t++) {
            memcpy(l.h + l.n*d, h + t*d, sizeof(float) * d);
            l.frase[l.n] = s; l.pos[l.n++] = t;
            if (l.n == MAX_TOK) codifica_lotto(ix, &l, k);
        }
        free(h);
        double e = adesso() - t0;
        stato_da_thread(TR(L"Indice dello strato %d · testo %d di %d · mancano circa %.0f s", L"Index for layer %d · text %d of %d · about %.0f s left"), strato, s + 1, n, e / (s + 1) * (n - s - 1));
    }
    if (l.n && !G.ferma_lavoro) codifica_lotto(ix, &l, k);
    if (G.ferma_lavoro) { stato_da_thread(TR(L"Indice interrotto.", L"Index stopped.")); goto fine; }
    if (!ix->n_token) { errore_da_thread(TR(L"Servono testi con almeno due token.", L"Texts need at least two tokens.")); goto fine; }
    char pi[PERCORSO]; percorso_indice(G.modello_caricato, strato, pi, sizeof pi);
    if (indice_salva(ix, pi)) { errore_da_thread(TR(L"Impossibile salvare l'indice.", L"Could not save the index.")); goto fine; }
    PostMessageW(G.win, WM_FINE_INDICE, strato, (LPARAM)ix);
    ix = NULL;
fine:
    free(l.h); free(l.idx); free(l.val); indice_libera(ix);
}

// ================================================================== download (thread a parte)
typedef struct { int mod; int *strati; int n; int modello; } ArgDl;
typedef struct { int mod, strato, i, n; } CtxDl;
static int dl_progresso(uint64_t fatto, uint64_t tot, void *ud) {
    CtxDl *c = ud;
    int perm = tot ? (int)(fatto * 1000 / tot) : 0;
    wchar_t *b = malloc(sizeof(wchar_t) * 256);
    swprintf(b, 256, TR(L"Scarico lo SAE dello strato %d (%d di %d): %.0f di %.0f MB", L"Downloading the SAE for layer %d (%d of %d): %.0f of %.0f MB"), c->strato, c->i + 1, c->n, fatto / 1e6, tot / 1e6);
    PostMessageW(G.win, WM_DL_PROGRESSO, perm, (LPARAM)b);
    return G.ferma_download;
}
static int sha_progresso(uint64_t fatto, uint64_t tot, void *ud) {
    (void)ud;
    wchar_t *b = malloc(sizeof(wchar_t) * 256);
    swprintf(b, 256, TR(L"Controllo che il file sia integro (impronta SHA-256): %.0f%%", L"Checking the file is intact (SHA-256 hash): %.0f%%"), tot ? 100.0 * fatto / tot : 0.0);
    PostMessageW(G.win, WM_DL_PROGRESSO, tot ? (int)(fatto * 1000 / tot) : 0, (LPARAM)b);
    return G.ferma_download;
}
static int dl_mod_progresso(uint64_t fatto, uint64_t tot, void *ud) {
    const Voce *v = ud;
    int perm = tot ? (int)(fatto * 1000 / tot) : 0;
    wchar_t *b = malloc(sizeof(wchar_t) * 256);
    swprintf(b, 256, TR(L"Scarico il modello %hs: %.2f di %.2f GB", L"Downloading model %hs: %.2f of %.2f GB"), v->nome, fatto / 1e9, tot / 1e9);
    virgola(b);
    PostMessageW(G.win, WM_DL_PROGRESSO, perm, (LPARAM)b);
    return G.ferma_download;
}
static void scarica_modello(ArgDl *a) {
    const Voce *v = &CAT[a->mod];
    char dest[MAX_PATH], err[256], hex[65];
    snprintf(dest, sizeof dest, "%s\\%s", G.dir_modelli, v->dl_file);
    wchar_t *fine = malloc(sizeof(wchar_t) * 600);
    int r = scarica_file(v->dl_url, dest, dl_mod_progresso, (void *)v, err, sizeof err);
    if (r == 1) swprintf(fine, 600, TR(L"Download del modello interrotto. Riprendendo, si riparte da dove era.", L"Model download stopped. Restarting it resumes where it left off."));
    else if (r < 0) { wchar_t *we = W(err); swprintf(fine, 600, TR(L"Download del modello non riuscito: %ls", L"Model download failed: %ls"), we); free(we); }
    else {
        int h = impronta_sha256(dest, hex, sha_progresso, NULL);
        if (h == 1) { swprintf(fine, 600, TR(L"Controllo interrotto: il file c'è, ma non è stato verificato.", L"Check stopped: the file is there, but it was not verified.")); r = 0; }
        else if (h != 0 || strcmp(hex, v->dl_sha)) {
            wchar_t *w = W(dest); DeleteFileW(w); free(w);
            swprintf(fine, 600, TR(L"Il file scaricato non è identico a quello pubblicato (impronta diversa): l'ho cancellato. Riprova.", L"The downloaded file is not identical to the published one (different hash): I deleted it. Try again."));
            r = -1;
        } else swprintf(fine, 600, TR(L"%hs scaricato e controllato: identico a quello pubblicato.", L"%hs downloaded and checked: identical to the published one."), v->nome);
    }
    InterlockedExchange(&G.scaricando, 0);
    PostMessageW(G.win, WM_DL_FINE, r == 0 ? 2 : 0, (LPARAM)fine);
    if (r == 0) PostMessageW(G.win, WM_DL_FINE, 3, a->mod);
}
static unsigned __stdcall lav_download(void *p) {
    ArgDl *a = p;
    if (a->modello) { scarica_modello(a); free(a->strati); free(a); return 0; }
    const char *nome = strrchr(CAT[a->mod].repo, '/') + 1;
    char dir[MAX_PATH]; snprintf(dir, sizeof dir, "%s\\%s", G.dir_sae, nome);
    crea_cartella(dir);
    int fatti = 0, errori = 0;
    wchar_t *msg = NULL;
    for (int i = 0; i < a->n && !G.ferma_download; i++) {
        char dest[MAX_PATH], url[512], err[256]; int ok;
        percorso_sae(a->mod, a->strati[i], dest, sizeof dest, &ok);
        if (ok) continue;
        snprintf(dest, sizeof dest, "%s\\layer%d.sae.pt", dir, a->strati[i]);
        snprintf(url, sizeof url, "https://huggingface.co/%s/resolve/main/layer%d.sae.pt", CAT[a->mod].repo, a->strati[i]);
        CtxDl c = {a->mod, a->strati[i], i, a->n};
        int r = scarica_file(url, dest, dl_progresso, &c, err, sizeof err);
        if (r == 0) { fatti++; PostMessageW(G.win, WM_DL_FINE, 1, 0); }
        else if (r < 0) {
            errori++;
            free(msg); msg = malloc(sizeof(wchar_t) * 512);
            wchar_t *we = W(err); swprintf(msg, 512, TR(L"Strato %d: %ls", L"Layer %d: %ls"), a->strati[i], we); free(we);
        }
    }
    wchar_t *fine = malloc(sizeof(wchar_t) * 600);
    if (G.ferma_download) swprintf(fine, 600, TR(L"Download interrotto (%d strati completati). Riprendendo, si riparte da dove era.", L"Download stopped (%d layers done). Restarting it resumes where it left off."), fatti);
    else if (errori) swprintf(fine, 600, TR(L"Download: %d strati scaricati, %d non riusciti. %ls", L"Download: %d layers downloaded, %d failed. %ls"), fatti, errori, msg ? msg : L"");
    else swprintf(fine, 600, TR(L"Download completato: %d strati scaricati.", L"Download complete: %d layers downloaded."), fatti);
    free(msg);
    free(a->strati); free(a);
    InterlockedExchange(&G.scaricando, 0);
    PostMessageW(G.win, WM_DL_FINE, 0, (LPARAM)fine);
    return 0;
}
static int spazio_libero_gb(const char *dir, double *gb) {
    wchar_t *w = W(dir); ULARGE_INTEGER l; int ok = GetDiskFreeSpaceExW(w, &l, NULL, NULL); free(w);
    *gb = ok ? l.QuadPart / 1e9 : 0; return ok;
}
static void avvia_download_modello(void) {
    const Voce *v = &CAT[G.modello];
    char p[MAX_PATH];
    if (percorso_modello(G.modello, p, sizeof p)) { stato(TR(L"%hs è già sul PC.", L"%hs is already on this PC."), v->nome); return; }
    if (!v->dl_url) { stato(TR(L"Questo modello non si scarica dalla app: va convertito a mano (vedi LEGGIMI).", L"This model can't be downloaded from the app: it has to be converted by hand (see LEGGIMI).")); return; }
    double libero; spazio_libero_gb(G.dir_modelli, &libero);
    double gb = v->dl_byte / 1e9;
    if (libero < gb + 1) { stato(TR(L"Spazio insufficiente: servono %.1f GB, liberi %.1f GB.", L"Not enough disk space: %.1f GB needed, %.1f GB free."), gb + 1, libero); return; }
    MEMORYSTATUSEX ms = {sizeof ms}; GlobalMemoryStatusEx(&ms);
    double ram = ms.ullTotalPhys / 1e9;
    wchar_t q[600];
    swprintf(q, 600, TR(L"Scaricare %hs?\n\nFile: %hs (%.1f GB) da Hugging Face.\nSpazio libero: %.0f GB.\nRAM del PC: %.0f GB%ls", L"Download %hs?\n\nFile: %hs (%.1f GB) from Hugging Face.\nFree disk space: %.0f GB.\nPC RAM: %.0f GB%ls"),
             v->nome, v->dl_file, gb, libero, ram,
             gb + 2 > ram ? TR(L"\n\nAttenzione: il modello è più grande della RAM. Funzionerà, ma leggendo dal disco: sarà molto lento.", L"\n\nWarning: the model is bigger than the RAM. It will work, but reading from disk: it will be very slow.")
             : gb + 6 > ram ? TR(L"\n\nIl modello occupa quasi tutta la RAM: chiudi i programmi pesanti mentre lo usi.", L"\n\nThe model fills almost all the RAM: close heavy programs while you use it.") : L"");
    virgola(q);
    if (!G.prova && MessageBoxW(G.win, q, TR(L"Scarica il modello", L"Download model"), MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
    if (InterlockedCompareExchange(&G.scaricando, 1, 0) != 0) { stato(TR(L"Sto già scaricando.", L"Already downloading.")); return; }
    ArgDl *a = calloc(1, sizeof *a);
    a->mod = G.modello; a->modello = 1; a->strati = NULL;
    G.ferma_download = 0;
    HANDLE h = (HANDLE)_beginthreadex(NULL, 0, lav_download, a, 0, NULL);
    if (h) CloseHandle(h);
    aggiorna_tasti();
}
// ------------------------------------------------------------------ nomi di Neuronpedia
static void percorso_nomi(int mod, char *out, int n) {
    snprintf(out, n, "%s\\nomi\\%s_%s.tsv", G.dir_dati, CAT[mod].np_modello, CAT[mod].np_sae);
}
static unsigned __stdcall lav_nomi(void *p) {
    int mod = (int)(intptr_t)p;
    char dir[MAX_PATH], dest[MAX_PATH], err[512] = "";
    snprintf(dir, sizeof dir, "%s\\nomi", G.dir_dati); crea_cartella(dir);
    percorso_nomi(mod, dest, sizeof dest);
    int r = nomi_scarica_neuronpedia(CAT[mod].np_modello, CAT[mod].np_sae, 0, dest, dir, NULL, NULL, err, sizeof err);
    wchar_t *msg = NULL;
    if (r) { msg = malloc(sizeof(wchar_t) * 700); swprintf(msg, 700, TR(L"Nomi di Neuronpedia non scaricati: %hs", L"Neuronpedia names not downloaded: %hs"), err); }
    InterlockedExchange(&G.scaricando_nomi, 0);
    PostMessageW(G.win, WM_NOMI_FINE, mod, (LPARAM)msg);
    return 0;
}
// Col modello caricato: se ha i nomi, li legge dal disco o li scarica (circa 1 MB, mezzo minuto).
static void prepara_nomi(void) {
    int mod = G.modello_caricato;
    if (mod < 0 || !CAT[mod].np_modello || G.nomi_mod == mod) return;
    char p[MAX_PATH]; percorso_nomi(mod, p, sizeof p);
    if (esiste(p)) {
        nomi_libera(&G.nomi); G.nomi_mod = -1;
        if (!nomi_carica(&G.nomi, p, 131072)) G.nomi_mod = mod;
        return;
    }
    if (InterlockedCompareExchange(&G.scaricando_nomi, 1, 0) != 0) return;
    HANDLE h = (HANDLE)_beginthreadex(NULL, 0, lav_nomi, (void *)(intptr_t)mod, 0, NULL);
    if (h) CloseHandle(h); else InterlockedExchange(&G.scaricando_nomi, 0);
}

static void avvia_download(int tutti);
// Strato scelto dal menu: se il suo SAE non c'e', parte subito il download (o appena finisce quello in corso).
static int strato_in_coda = -1;
static void scarica_se_manca(void) {
    char p[MAX_PATH]; int ok; percorso_sae(G.modello, G.strato, p, sizeof p, &ok);
    if (ok) { strato_in_coda = -1; return; }
    if (G.scaricando) {
        strato_in_coda = G.strato;
        stato(TR(L"Lo strato %d lo scarico appena finisce il download in corso.", L"I'll download layer %d as soon as the current download ends."), G.strato);
        return;
    }
    avvia_download(0);
}
static void avvia_download(int tutti) {
    if (InterlockedCompareExchange(&G.scaricando, 1, 0) != 0) { stato(TR(L"Sto già scaricando.", L"Already downloading.")); return; }
    ArgDl *a = calloc(1, sizeof *a);
    a->mod = G.modello;
    a->strati = malloc(sizeof(int) * MAX_STRATI);
    if (tutti) {
        // prima quello scelto, poi gli altri in ordine
        a->strati[a->n++] = G.strato;
        for (int s = 0; s < CAT[G.modello].strati; s++) if (s != G.strato) a->strati[a->n++] = s;
    } else a->strati[a->n++] = G.strato;
    G.ferma_download = 0;
    HANDLE h = (HANDLE)_beginthreadex(NULL, 0, lav_download, a, 0, NULL);
    if (h) CloseHandle(h);
    aggiorna_tasti();
}

// ================================================================== disegno: calore ed esempi
#define ROSA RGB(192, 34, 96)
static COLORREF mescola(COLORREF a, COLORREF b, double t) {
    return RGB((int)(GetRValue(a) * (1 - t) + GetRValue(b) * t), (int)(GetGValue(a) * (1 - t) + GetGValue(b) * t),
               (int)(GetBValue(a) * (1 - t) + GetBValue(b) * t));
}
static float valore_di(const Analisi *an, int t, int f) {
    for (int j = 0; j < an->k; j++) if (an->idx[t * an->k + j] == f) return an->val[t * an->k + j];
    return 0;
}

typedef struct { RECT r; } Scatola;
static Scatola *scatole; static int n_scatole, riga_token, max_riga_token;

// Dispone i token come parole su righe (va a capo quando non c'e' spazio).
static void disponi_token(HDC dc, int larghezza, int top) {
    free(scatole); scatole = NULL; n_scatole = 0;
    if (!G.an) return;
    scatole = malloc(sizeof(Scatola) * G.an->n); n_scatole = G.an->n;
    SelectObject(dc, G.font_mono);
    TEXTMETRICW tm; GetTextMetricsW(dc, &tm);
    int x = px(8), y = top, h = tm.tmHeight + px(6);
    for (int i = 0; i < G.an->n; i++) {
        SIZE sz; const wchar_t *p = G.an->pezzi[i];
        GetTextExtentPoint32W(dc, p, (int)wcslen(p), &sz);
        int w = sz.cx + px(6);
        if (x + w > larghezza - px(8) && x > px(8)) { x = px(8); y += h + px(4); }
        SetRect(&scatole[i].r, x, y, x + w, y + h);
        x += w + px(2);
    }
}

// ------------------------------------------------------------------ barra del caricamento
// Prende il posto della riga di stato mentre il modello si carica: sfumatura rosa -> viola,
// un riflesso che scorre, e dentro GB letti, percentuale e tempo che manca.
#define VIOLA RGB(124, 77, 255)
static void barra_carica_inizia(int mod) {
    InterlockedExchange(&G.carica_av, 0); InterlockedExchange64(&G.carica_byte, 0);
    G.carica_vis = 1; G.carica_ok = 0; G.carica_t0 = adesso(); G.carica_vista = 0; G.carica_fine = 0;
    wchar_t *w = W(CAT[mod].nome); wcsncpy(G.carica_nome, w, 63); G.carica_nome[63] = 0; free(w);
    ShowWindow(G.stato, SW_HIDE); ShowWindow(G.carica, SW_SHOW);
    SetTimer(G.carica, 1, 16, NULL);
}
static void barra_carica_finisce(int ok) {
    if (!G.carica_vis) return;
    if (!ok) { G.carica_vis = 0; KillTimer(G.carica, 1); ShowWindow(G.carica, SW_HIDE); ShowWindow(G.stato, SW_SHOW); return; }
    G.carica_ok = 1; G.carica_fine = adesso();   // resta piena un attimo con «pronto», poi torna la riga di stato
}
static LRESULT CALLBACK proc_carica(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_TIMER: {
        double ora = adesso();
        if (G.carica_ok && ora - G.carica_fine > 0.9) {
            G.carica_vis = 0; KillTimer(h, 1); ShowWindow(h, SW_HIDE); ShowWindow(G.stato, SW_SHOW);
            return 0;
        }
        LONG av = G.carica_ok ? 1000 : G.carica_av;
        double meta = av < 0 ? 1.0 : av / 1000.0;
        if (meta < G.carica_vista - 0.2) G.carica_vista = meta;     // CUDA non bastava: si riparte sulla CPU
        G.carica_vista += (meta - G.carica_vista) * 0.18;
        InvalidateRect(h, NULL, FALSE);
        return 0;
    }
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc0 = BeginPaint(h, &ps);
        RECT rc; GetClientRect(h, &rc);
        int w = rc.right, hh = rc.bottom;
        HDC dc = CreateCompatibleDC(dc0); HBITMAP bm = CreateCompatibleBitmap(dc0, w, hh);
        HGDIOBJ bm0 = SelectObject(dc, bm);
        FillRect(dc, &rc, GetSysColorBrush(COLOR_WINDOW));
        double ora = adesso(), t = ora - G.carica_t0;
        LONG av = G.carica_ok ? 1000 : G.carica_av;
        int contesti = av < 0 && !G.carica_ok;
        int fw = (int)(w * fmin(1.0, fmax(0.0, G.carica_vista)) + 0.5);
        // pista e riempimento dentro un rettangolo dagli angoli tondi
        HRGN rg = CreateRoundRectRgn(0, 0, w + 1, hh + 1, hh, hh);
        SelectClipRgn(dc, rg);
        HBRUSH pista = CreateSolidBrush(RGB(236, 236, 243)); FillRect(dc, &rc, pista); DeleteObject(pista);
        // anche la punta del pieno e' tonda (se e' piu' largo dell'altezza)
        if (fw >= hh) { HRGN punta = CreateRoundRectRgn(0, 0, fw + 1, hh + 1, hh, hh); CombineRgn(rg, rg, punta, RGN_AND); DeleteObject(punta); SelectClipRgn(dc, rg); }
        double giro = contesti ? 0.8 : 1.6;                        // il riflesso corre piu' veloce mentre prepara i contesti
        double sx = fmod(t / giro, 1.0) * (fw + hh * 6) - hh * 3;
        for (int x = 0; x < fw; x++) {
            COLORREF c = mescola(ROSA, VIOLA, w > 1 ? (double)x / (w - 1) : 0);
            double d = (x - sx) / (hh * 1.6), luce = G.carica_ok ? 0 : 0.38 * exp(-d * d);
            RECT su = {x, 0, x + 1, hh / 2}, giu = {x, hh / 2, x + 1, hh};
            HBRUSH b1 = CreateSolidBrush(mescola(c, RGB(255, 255, 255), 0.16 + luce));
            HBRUSH b2 = CreateSolidBrush(mescola(c, RGB(255, 255, 255), luce));
            FillRect(dc, &su, b1); FillRect(dc, &giu, b2);
            DeleteObject(b1); DeleteObject(b2);
        }
        SelectClipRgn(dc, NULL); DeleteObject(rg);
        // la scritta: bianca sopra il pieno, scura sopra la pista
        wchar_t txt[256], gb[32], tot[32];
        double byte = (double)G.carica_byte;
        if (G.carica_ok) { swprintf(gb, 32, L"%.1f", G.carica_fine - G.carica_t0); virgola(gb); swprintf(txt, 256, TR(L"%ls pronto in %ls s", L"%ls ready in %ls s"), G.carica_nome, gb); }
        else if (contesti) swprintf(txt, 256, TR(L"%ls · pesi letti, preparo i contesti…", L"%ls · weights read, setting up contexts…"), G.carica_nome);
        else if (byte <= 0) swprintf(txt, 256, TR(L"Carico %ls…", L"Loading %ls…"), G.carica_nome);
        else {
            double x = av / 1000.0;
            swprintf(gb, 32, L"%.1f", byte * x / 1e9); swprintf(tot, 32, L"%.1f", byte / 1e9); virgola(gb); virgola(tot);
            int n = swprintf(txt, 256, TR(L"Carico %ls · %ls di %ls GB · %d%%", L"Loading %ls · %ls of %ls GB · %d%%"), G.carica_nome, gb, tot, (int)(x * 100));
            if (t > 1.0 && x > 0.03 && x < 0.995) {
                double resta = t * (1 - x) / x;
                if (resta >= 1) swprintf(txt + n, 256 - n, TR(L" · ancora ~%.0f s", L" · ~%.0f s left"), resta);
            }
        }
        SetBkMode(dc, TRANSPARENT); SelectObject(dc, G.font_b);
        int sd = SaveDC(dc);
        IntersectClipRect(dc, 0, 0, fw, hh); SetTextColor(dc, RGB(255, 255, 255));
        DrawTextW(dc, txt, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        RestoreDC(dc, sd); sd = SaveDC(dc);
        ExcludeClipRect(dc, 0, 0, fw, hh); SetTextColor(dc, RGB(52, 48, 70));
        DrawTextW(dc, txt, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
        RestoreDC(dc, sd);
        BitBlt(dc0, 0, 0, w, hh, dc, 0, 0, SRCCOPY);
        SelectObject(dc, bm0); DeleteObject(bm); DeleteDC(dc);
        EndPaint(h, &ps);
        static int fotografata;   // prova 8: foto a meta' caricamento, poi si chiude quando ha finito
        if (G.prova == 8 && !fotografata && !G.carica_ok && av >= 500 && G.carica_vista > 0.45) { fotografata = 1; scatta_foto(); }
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

// La casella della frase: se e' vuota ci scrive dentro, in grigio, cosa va messo li'.
// (EM_SETCUEBANNER non funziona sugli EDIT a piu' righe, quindi lo disegniamo noi.)
static LRESULT CALLBACK proc_casella_frase(HWND h, UINT msg, WPARAM wp, LPARAM lp, UINT_PTR id, DWORD_PTR dato) {
    (void)id; (void)dato;
    LRESULT r = DefSubclassProc(h, msg, wp, lp);
    if (msg == WM_PAINT && GetWindowTextLengthW(h) == 0) {
        HDC dc = GetDC(h);
        RECT rc; SendMessageW(h, EM_GETRECT, 0, (LPARAM)&rc);
        SelectObject(dc, (HFONT)SendMessageW(h, WM_GETFONT, 0, 0));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(84, 96, 123));
        DrawTextW(dc, TR(L"Scrivi qui la frase da analizzare, poi premi «Analizza».", L"Type the sentence to analyze here, then press «Analyze»."), -1, &rc, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX);
        ReleaseDC(h, dc);
    }
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) InvalidateRect(h, NULL, TRUE);
    return r;
}

static LRESULT CALLBACK proc_calore(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc0 = BeginPaint(h, &ps);
        RECT rc; GetClientRect(h, &rc);
        HDC dc = CreateCompatibleDC(dc0); HBITMAP bm = CreateCompatibleBitmap(dc0, rc.right, rc.bottom);
        HGDIOBJ bitmap_precedente = SelectObject(dc, bm);
        FillRect(dc, &rc, GetSysColorBrush(COLOR_WINDOW));
        SetBkMode(dc, TRANSPARENT);
        SelectObject(dc, G.font);
        SetTextColor(dc, RGB(76,88,114));
        wchar_t testa[512];
        if (!G.an) swprintf(testa, 512, TR(L"Qui compaiono i token della frase, colorati in rosa secondo la feature scelta.", L"The sentence's tokens show up here, tinted pink by the chosen feature."));
        else {
            const char *e = etichetta_di(G.an->strato, G.feat_sel);
            wchar_t *we = W(e ? e : "");
            if (G.tok_sel >= 0) swprintf(testa, 512, TR(L"Token «%ls» · Feature %d selezionata. Clicca di nuovo il token per tornare alla frase.", L"Token «%ls» · feature %d selected. Click the token again to go back to the sentence."), G.an->pezzi[G.tok_sel], G.feat_sel);
            else if (G.feat_sel < 0) swprintf(testa, 512, TR(L"Clicca un token per vedere tutte le sue attivazioni.", L"Click a token to see all its activations."));
            else swprintf(testa, 512, TR(L"Clicca un token per vedere tutte le sue attivazioni. Il rosa indica l'intensità della feature %d%ls%ls.", L"Click a token to see all its activations. Pink shows how strongly feature %d%ls%ls fires."), G.feat_sel, e ? L" · " : L"", we);
            free(we);
        }
        RECT rt = {px(8), px(4), rc.right - px(8), px(4) + px(20)};
        DrawTextW(dc, testa, -1, &rt, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
        if (G.an) {
            int alto=px(28), basso=rc.bottom-(rc.bottom>px(98)?px(22):0);
            disponi_token(dc, rc.right-px(12), alto);
            int passo=n_scatole?scatole[0].r.bottom-alto+px(4):px(30);
            int righe=n_scatole?1+(scatole[n_scatole-1].r.top-alto)/passo:0;
            int visibili=(basso-alto+px(4))/passo;
            if(visibili<1) visibili=1;
            max_riga_token=righe>visibili?righe-visibili:0;
            if(riga_token>max_riga_token) riga_token=max_riga_token;
            if(max_riga_token) {
                int pista=basso-alto, cursore=(int)fmax(px(9),pista*visibili/righe);
                int y=alto+riga_token*(pista-cursore)/max_riga_token;
                RECT traccia={rc.right-px(7),alto,rc.right-px(2),basso};
                SetDCBrushColor(dc,RGB(227,230,242)); FillRect(dc,&traccia,GetStockObject(DC_BRUSH));
                traccia.top=y; traccia.bottom=y+cursore;
                SetDCBrushColor(dc,RGB(98,86,199)); FillRect(dc,&traccia,GetStockObject(DC_BRUSH));
            }
            int prima=SaveDC(dc);
            IntersectClipRect(dc,0,alto,rc.right,basso);
            for (int i=0;i<n_scatole;i++) {
                RECT *r=&scatole[i].r;
                OffsetRect(r,0,-riga_token*passo);
                if(r->top<alto || r->top>=alto+visibili*passo) SetRectEmpty(r);
            }
            float m = 0;
            for (int i = 1; i < G.an->n; i++) { float v = valore_di(G.an, i, G.feat_sel); if (v > m) m = v; }
            if (m <= 0) m = 1;
            for (int i = 0; i < G.an->n; i++) {
                if(IsRectEmpty(&scatole[i].r)) continue;
                float v = valore_di(G.an, i, G.feat_sel);
                double a = i == 0 ? 0 : fmin(1.0, fmax(0.0, v / m));
                COLORREF fondo = i == 0 ? RGB(236, 236, 236) : mescola(RGB(246, 246, 248), ROSA, a);
                HBRUSH br = CreateSolidBrush(fondo);
                HPEN pen = CreatePen(PS_SOLID, i == G.tok_sel ? px(2) : 1, i == G.tok_sel ? RGB(20, 20, 20) : fondo);
                HGDIOBJ br0 = SelectObject(dc, br), pen0 = SelectObject(dc, pen);
                RECT r = scatole[i].r;
                RoundRect(dc, r.left, r.top, r.right, r.bottom, px(6), px(6));
                SelectObject(dc, br0); SelectObject(dc, pen0);
                DeleteObject(br); DeleteObject(pen);
                SelectObject(dc, a > 0.55 ? G.font_mono_b : G.font_mono);
                SetTextColor(dc, i == 0 ? RGB(150, 150, 150) : a > 0.55 ? RGB(255, 255, 255) : RGB(30, 30, 30));
                DrawTextW(dc, G.an->pezzi[i], -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
            }
            RestoreDC(dc,prima);
            if (rc.bottom>px(98) && G.tok_sopra >= 0 && G.tok_sopra < G.an->n) {
                wchar_t b[256], v[32];
                swprintf(v, 32, L"%.2f", valore_di(G.an, G.tok_sopra, G.feat_sel)); virgola(v);
                if (G.tok_sopra == 0) swprintf(b, 256, TR(L"«%ls» primo token: pozzo dell'attenzione, escluso", L"«%ls» first token: attention sink, left out"), G.an->pezzi[0]);
                else swprintf(b, 256, L"«%ls» → %ls", G.an->pezzi[G.tok_sopra], v);
                SelectObject(dc, G.font_b); SetTextColor(dc, ROSA);
                RECT rb = {px(8), rc.bottom - px(22), rc.right - px(8), rc.bottom - px(2)};
                DrawTextW(dc, b, -1, &rb, DT_RIGHT | DT_SINGLELINE);
            }
        }
        BitBlt(dc0, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, bitmap_precedente);
        DeleteObject(bm); DeleteDC(dc);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp), t = -1;
        for (int i = 0; i < n_scatole; i++) if (x >= scatole[i].r.left && x < scatole[i].r.right && y >= scatole[i].r.top && y < scatole[i].r.bottom) t = i;
        if (t != G.tok_sopra) { G.tok_sopra = t; InvalidateRect(h, NULL, FALSE); }
        TRACKMOUSEEVENT te = {sizeof te, TME_LEAVE, h, 0}; TrackMouseEvent(&te);
        return 0;
    }
    case WM_MOUSEWHEEL:
        if(G.an && max_riga_token) {
            riga_token+=GET_WHEEL_DELTA_WPARAM(wp)>0?-1:1;
            if(riga_token<0) riga_token=0;
            if(riga_token>max_riga_token) riga_token=max_riga_token;
            G.tok_sopra=-1; InvalidateRect(h,NULL,FALSE);
        }
        return 0;
    case WM_MOUSELEAVE: G.tok_sopra = -1; InvalidateRect(h, NULL, FALSE); return 0;
    case WM_LBUTTONDOWN: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        for (int i = 1; i < n_scatole; i++)
            if (x >= scatole[i].r.left && x < scatole[i].r.right && y >= scatole[i].r.top && y < scatole[i].r.bottom) {
                PostMessageW(G.win, WM_COMMAND, MAKEWPARAM(ID_CALORE, 0), i);
                return 0;
            }
        return 0;
    }
    case WM_SIZE: InvalidateRect(h, NULL, FALSE); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static void esempi_libera(Esempi *e) {
    for (int i = 0; i < e->n; i++) { for (int j = 0; j < e->r[i].n; j++) free(e->r[i].pezzi[j]); free(e->r[i].pezzi); }
    free(e->r); e->r = NULL; e->n = 0; e->scroll = 0;
}

static LRESULT CALLBACK proc_esempi(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    Esempi *e = (Esempi *)GetWindowLongPtrW(h, GWLP_USERDATA);
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc0 = BeginPaint(h, &ps);
        RECT rc; GetClientRect(h, &rc);
        HDC dc = CreateCompatibleDC(dc0); HBITMAP bm = CreateCompatibleBitmap(dc0, rc.right, rc.bottom);
        SelectObject(dc, bm);
        FillRect(dc, &rc, GetSysColorBrush(COLOR_WINDOW));
        SetBkMode(dc, TRANSPARENT);
        if (e) {
            SelectObject(dc, G.font); SetTextColor(dc, RGB(76,88,114));
            RECT rt = {px(8), px(4), rc.right - px(8), px(50)};
            const wchar_t *titolo=e->titolo[0]?e->titolo:
                TR(L"Seleziona una feature per vedere in quali frasi si attiva.", L"Select a feature to see which sentences activate it.");
            DrawTextW(dc, titolo, -1, &rt, DT_LEFT | DT_WORDBREAK | DT_END_ELLIPSIS | DT_NOPREFIX);
            SelectObject(dc, G.font_mono);
            TEXTMETRICW tm; GetTextMetricsW(dc, &tm);
            int rh = tm.tmHeight + px(10), y = px(51) - e->scroll * rh;
            for (int i = 0; i < e->n; i++, y += rh) {
                if (y < px(51)) continue;
                if (y > rc.bottom) break;
                RigaEsempio *r = &e->r[i];
                HPEN pen = CreatePen(PS_SOLID, 1, RGB(232, 232, 236)); HGDIOBJ prev=SelectObject(dc, pen);
                MoveToEx(dc, 0, y + rh - 1, NULL); LineTo(dc, rc.right, y + rh - 1); SelectObject(dc,prev); DeleteObject(pen);
                wchar_t v[32]; swprintf(v, 32, L"%.1f", r->v); virgola(v);
                SelectObject(dc, G.font_mono_b); SetTextColor(dc, ROSA);
                RECT rv = {px(8), y, px(64), y + rh}; DrawTextW(dc, v, -1, &rv, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                int x = px(66), primo = r->hit, spazio = rc.right - x - px(130);
                // Nei testi lunghi lascia sempre spazio al token evidenziato.
                while (primo > 0) {
                    SIZE sz; const wchar_t *s = r->pezzi[primo - 1];
                    GetTextExtentPoint32W(dc, s, (int)wcslen(s), &sz);
                    if ((spazio -= sz.cx + px(4)) < 0) break;
                    primo--;
                }
                for (int j = primo; j < r->n && x < rc.right; j++) {
                    SIZE sz; GetTextExtentPoint32W(dc, r->pezzi[j], (int)wcslen(r->pezzi[j]), &sz);
                    RECT rp = {x, y + px(3), x + sz.cx + px(4), y + rh - px(3)};
                    if (j == r->hit) {
                        HBRUSH br = CreateSolidBrush(ROSA); HPEN p2 = CreatePen(PS_SOLID, 1, ROSA);
                        HGDIOBJ prebr=SelectObject(dc, br), prepen=SelectObject(dc, p2);
                        RoundRect(dc, rp.left, rp.top, rp.right, rp.bottom, px(5), px(5));
                        SelectObject(dc,prebr); SelectObject(dc,prepen); DeleteObject(br); DeleteObject(p2);
                        SelectObject(dc, G.font_mono_b); SetTextColor(dc, RGB(255, 255, 255));
                    } else { SelectObject(dc, G.font_mono); SetTextColor(dc, RGB(40, 40, 40)); }
                    DrawTextW(dc, r->pezzi[j], -1, &rp, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
                    x = rp.right;
                }
            }
        }
        BitBlt(dc0, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
        DeleteDC(dc); DeleteObject(bm);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEWHEEL:
        if (e) {
            int d = GET_WHEEL_DELTA_WPARAM(wp) > 0 ? -2 : 2;
            e->scroll += d;
            if (e->scroll > e->n - 3) e->scroll = e->n - 3;
            if (e->scroll < 0) e->scroll = 0;
            InvalidateRect(h, NULL, FALSE);
        }
        return 0;
    case WM_SIZE: InvalidateRect(h, NULL, FALSE); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

// Riempie un pannello esempi con le occorrenze piu' forti della feature f (dall'indice).
static void carica_indice_se_serve(int strato) {
    if (G.modello_caricato < 0 || G.modello != G.modello_caricato) {
        indice_libera(G.ix); G.ix = NULL; return;
    }
    if (G.ix && G.ix_modello == G.modello_caricato && G.ix_strato == strato) return;
    indice_libera(G.ix); G.ix = NULL;
    char p[PERCORSO]; percorso_indice(G.modello_caricato, strato, p, sizeof p);
    G.ix = indice_carica(p);
    G.ix_modello = G.modello_caricato; G.ix_strato = strato;
}
static void riempi_esempi(Esempi *e, HWND pannello, int strato, int f, int quanti) {
    esempi_libera(e);
    carica_indice_se_serve(strato);
    const char *et = etichetta_di(strato, f);
    wchar_t *we = W(et ? et : "");
    if (!G.ix) {
        swprintf(e->titolo, 512, TR(L"Feature %d%ls%.180ls · l'indice dello strato %d non c'è ancora (scheda «Esplora feature» → «Costruisci indice»).", L"Feature %d%ls%.180ls · there is no index for layer %d yet («Explore features» tab → «Build index»)."),
                 f, et ? L" · " : L"", we, strato);
    } else if (f < 0 || f >= G.ix->d_sae) {
        swprintf(e->titolo, 512, TR(L"La feature va da 0 a %d.", L"Features go from 0 to %d."), G.ix->d_sae - 1);
    } else {
        int c = G.ix->conteggi[f];
        swprintf(e->titolo, 512, TR(L"Feature %d%ls%.180ls · strato %d · attivazioni su %d token · corpus di %d %ls%ls", L"Feature %d%ls%.180ls · layer %d · fires on %d tokens · corpus of %d %ls%ls"),
                 f, et ? L" · " : L"", we, strato, c, G.ix->n_frasi, G.ix->n_frasi == 1 ? TR(L"testo", L"text") : TR(L"testi", L"texts"),
                 c ? L"" : TR(L". Prova un altro corpus o strato.", L". Try another corpus or layer."));
        Occorrenza *o = G.ix->occ + (size_t)f * INDICE_TOP;
        EnterCriticalSection(&G.cs_m);
        if (G.m) {
            e->r = calloc(INDICE_TOP, sizeof(RigaEsempio));
            for (int i = 0; i < INDICE_TOP && i < quanti && o[i].v > 0; i++) {
                int32_t tok[MAX_TOK]; int nt = motore_tokenizza(G.m, G.ix->frasi[o[i].frase], tok, MAX_TOK);
                int p = o[i].pos; if (p >= nt) continue;
                int lo = p - 14 < 1 ? 1 : p - 14, hi = p + 8 < nt ? p + 8 : nt;
                RigaEsempio *r = &e->r[e->n++];
                r->v = o[i].v; r->n = hi - lo; r->hit = p - lo;
                r->pezzi = malloc(sizeof(wchar_t *) * r->n);
                for (int j = lo; j < hi; j++) r->pezzi[j - lo] = pezzo_w(G.m, tok[j]);
            }
        }
        LeaveCriticalSection(&G.cs_m);
    }
    free(we);
    InvalidateRect(pannello, NULL, FALSE);
}

// ================================================================== liste
static void lv_colonne(HWND lv, const wchar_t **titoli, const int *larg, int n) {
    for (int i = 0; i < n; i++) {
        LVCOLUMNW c = {LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM | LVCF_FMT};
        c.pszText = (wchar_t *)titoli[i]; c.cx = px(larg[i]); c.iSubItem = i;
        c.fmt = (i == 0 || larg[i] < 0) ? LVCFMT_LEFT : LVCFMT_LEFT;
        SendMessageW(lv, LVM_INSERTCOLUMNW, i, (LPARAM)&c);
    }
    SendMessageW(lv, LVM_SETEXTENDEDLISTVIEWSTYLE, 0, LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES);
}
static void lv_riga(HWND lv, int riga, LPARAM dato, int n, ...) {
    va_list a; va_start(a, n);
    for (int i = 0; i < n; i++) {
        const wchar_t *t = va_arg(a, const wchar_t *);
        LVITEMW it = {LVIF_TEXT}; it.iItem = riga; it.iSubItem = i; it.pszText = (wchar_t *)t;
        if (i == 0) { it.mask |= LVIF_PARAM; it.lParam = dato; SendMessageW(lv, LVM_INSERTITEMW, 0, (LPARAM)&it); }
        else SendMessageW(lv, LVM_SETITEMTEXTW, riga, (LPARAM)&it);
    }
    va_end(a);
}
static void aggiorna_etichette_tutte(void) {
    SendMessageW(G.tutte, LVM_DELETEALLITEMS, 0, 0);
    int mod = G.modello_caricato >= 0 ? G.modello_caricato : G.modello;
    const char *pref = CAT[mod].pref;
    int r = 0;
    for (int i = 0; i < G.et.n; i++) {
        const char *k = G.et.chiavi[i];
        if (*pref) { if (strncmp(k, pref, strlen(pref))) continue; k += strlen(pref); }
        else if (k[0] != 'L') continue;
        int s, f; if (sscanf(k, "L%d/%d", &s, &f) != 2) continue;
        wchar_t a[16], b[16]; swprintf(a, 16, L"%d", s); swprintf(b, 16, L"%d", f);
        wchar_t *v = W(G.et.valori[i]);
        lv_riga(G.tutte, r++, MAKELPARAM(f, s), 3, a, b, v);
        free(v);
    }
}

// Calcola una volta sola il riepilogo, indipendentemente dal numero di righe mostrate.
static void riepilogo_frase(Analisi *an) {
    free(G.righe1); G.n_righe1 = 0;
    G.righe1 = malloc(sizeof(RigaF) * (an->n * an->k + 1));
    int inizio = an->n > 1 ? 1 : 0;
    for (int t = inizio; t < an->n; t++)
        for (int j = 0; j < an->k; j++) {
            int f = an->idx[t * an->k + j]; float v = an->val[t * an->k + j];
            if (v <= 0) continue;
            int q = 0; while (q < G.n_righe1 && G.righe1[q].f != f) q++;
            if (q == G.n_righe1) G.righe1[G.n_righe1++] = (RigaF){f, t, 0, v};
            G.righe1[q].conta++;
            if (v > G.righe1[q].picco) { G.righe1[q].picco = v; G.righe1[q].pos = t; }
        }
    // ordina per picco
    for (int i = 1; i < G.n_righe1; i++) { RigaF x = G.righe1[i]; int j = i; while (j > 0 && G.righe1[j - 1].picco < x.picco) { G.righe1[j] = G.righe1[j - 1]; j--; } G.righe1[j] = x; }
}

// La casella «Cerca» sopra la lista: solo cifre = id che comincia cosi', altrimenti un pezzo del nome.
static int riga_cercata(int strato, int f, const wchar_t *q) {
    if (!q[0]) return 1;
    int cifre = 1; for (const wchar_t *c = q; *c; c++) if (*c < L'0' || *c > L'9') { cifre = 0; break; }
    if (cifre) { wchar_t id[16]; swprintf(id, 16, L"%d", f); return !wcsncmp(id, q, wcslen(q)); }
    const char *e = etichetta_di(strato, f);
    if (!e) return 0;
    wchar_t *we = W(e); CharLowerW(we);
    int si = wcsstr(we, q) != NULL;
    free(we);
    return si;
}

static void riempi_lista1(int seleziona) {
    Analisi *an = G.an;
    if (!an) return;
    int limite = GetDlgItemInt(G.win, ID_QUANTE, NULL, FALSE);
    if (limite <= 0) limite = 50;
    wchar_t q[64]; GetWindowTextW(G.cerca1, q, 64);
    { wchar_t *a = q; while (*a == L' ') a++; memmove(q, a, (wcslen(a) + 1) * sizeof *q);
      size_t n = wcslen(q); while (n && q[n - 1] == L' ') q[--n] = 0; CharLowerW(q); }
    int token = G.tok_sel, scelta = 0;
    // tutte le righe possibili (della frase o del token scelto), poi il filtro, poi il limite
    int tot = token >= 0 ? 0 : G.n_righe1;
    if (token >= 0) while (tot < an->k && an->val[token * an->k + tot] > 0) tot++;
    RigaF *righe = malloc(sizeof(RigaF) * (tot + 1)); int n = 0;
    for (int i = 0; i < tot; i++) {
        RigaF r;
        if (token >= 0) {
            int j = token * an->k + i;
            r = (RigaF){an->idx[j], token, 0, an->val[j]};
            for (int t = an->n > 1 ? 1 : 0; t < an->n; t++) r.conta += valore_di(an, t, r.f) > 0;
        } else r = G.righe1[i];
        if (riga_cercata(an->strato, r.f, q)) righe[n++] = r;
    }
    int trovate = n;
    if (token < 0 && !q[0] && !G.frase_intera && n > limite) n = limite;
    wchar_t titolo[256], pulsante[48];
    if (q[0]) {
        if (token >= 0) swprintf(titolo, 256, TR(L"Token «%ls» · %d su %d con «%ls»", L"Token «%ls» · %d of %d match «%ls»"), an->pezzi[token], trovate, tot, q);
        else if (trovate) swprintf(titolo, 256, TR(L"Frase · %d su %d feature con «%ls»", L"Sentence · %d of %d features match «%ls»"), trovate, tot, q);
        else swprintf(titolo, 256, TR(L"Nessuna feature «%ls» in questa frase", L"No feature «%ls» in this sentence"), q);
    } else if (token >= 0) swprintf(titolo, 256, TR(L"Token «%ls» · %d attivazioni, dalla più forte", L"Token «%ls» · %d activations, strongest first"), an->pezzi[token], tot);
    else swprintf(titolo, 256, TR(L"Frase · %d di %d feature attive, ordinate per picco", L"Sentence · %d of %d active features, by peak"), n, tot);
    if (token >= 0) wcscpy(pulsante, TR(L"Torna alla frase", L"Back to sentence"));
    else if (G.frase_intera) swprintf(pulsante, 48, TR(L"Prime %d", L"Top %d"), limite);
    else wcscpy(pulsante, TR(L"Mostra tutte", L"Show all"));
    SetWindowTextW(G.titolo1, titolo);
    SetWindowTextW(G.estendi, pulsante);
    EnableWindow(G.estendi, token >= 0 || G.frase_intera || (!q[0] && n < tot));
    EnableWindow(G.quante, token < 0 && !G.frase_intera && !q[0]);
    SendMessageW(G.lista1, WM_SETREDRAW, FALSE, 0);
    SendMessageW(G.lista1, LVM_DELETEALLITEMS, 0, 0);
    for (int i = 0; i < n; i++) {
        RigaF *r = &righe[i];
        if (r->f == G.feat_sel) scelta = i;
        wchar_t a[16], b[32], c[16]; swprintf(a, 16, L"%d", r->f); swprintf(b, 32, L"%.2f", r->picco); virgola(b); swprintf(c, 16, L"%d", r->conta);
        const char *e = etichetta_di(an->strato, r->f); wchar_t *we = W(e ? e : "");
        lv_riga(G.lista1, i, r->f, 5, a, b, an->pezzi[r->pos], c, we);
        free(we);
    }
    SendMessageW(G.lista1, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(G.lista1, NULL, TRUE);
    // cercando, la prima trovata si sceglie da sola: si vede subito sulla frase
    if ((seleziona || q[0]) && n) {
        if (q[0] && righe[scelta].f != G.feat_sel) scelta = 0;
        ListView_SetItemState(G.lista1, scelta, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
        ListView_EnsureVisible(G.lista1, scelta, FALSE);
    }
    free(righe);
    InvalidateRect(G.calore, NULL, FALSE);
}

static void scegli_feature(int f) {
    G.feat_sel = f;
    wchar_t b[16]; swprintf(b, 16, L"%d", f);
    SetWindowTextW(G.feat3, b); SetWindowTextW(G.feat4, b);
    InvalidateRect(G.calore, NULL, FALSE);
    if (G.an) riempi_esempi(&G.es1, G.esempi1, G.an->strato, f, 12);
}

// ================================================================== schede colorate
// Navigazione comune alle cinque viste.
static const wchar_t *NOMI_SCHEDE_IT[] = {L"Cosa si accende", L"Confronta", L"Directional steering", L"Esplora feature", L"Token Explorer"};
static const wchar_t *NOMI_SCHEDE_EN[] = {L"What lights up", L"Compare", L"Directional steering", L"Explore features", L"Token Explorer"};
#define NOMI_SCHEDE (pt_inglese ? NOMI_SCHEDE_EN : NOMI_SCHEDE_IT)

#define N_SCHEDE ((int)(sizeof NOMI_SCHEDE_IT / sizeof NOMI_SCHEDE_IT[0]))
static RECT rett_schede[N_SCHEDE];
static int scheda_sopra = -1;
static void mostra_pagina(int p);

// Il riquadro ha uno spazio riservato sulla destra della striscia delle schede.
static wchar_t testo_modello[80], testo_sae[48];
static void aggiorna_dispositivi(void) {
    const wchar_t *nomi[] = {TR(L"In attesa", L"Idle"), TR(L"Caricamento…", L"Loading…"), L"CPU", L"GPU (CUDA)", L"CPU + GPU"};
    if (G.disp_modello == MISTO)
        swprintf(testo_modello, 80, TR(L"CPU + GPU  ·  %d/%d strati su GPU", L"CPU + GPU  ·  %d/%d layers on GPU"), G.blocchi_gpu, G.strati_totali);
    else wcscpy(testo_modello, nomi[G.disp_modello]);
    wcscpy(testo_sae, nomi[G.disp_sae]);
    wchar_t testo[180];
    swprintf(testo, 180, TR(L"Modello · %ls   |   SAE · %ls", L"Model · %ls   |   SAE · %ls"), testo_modello, testo_sae);
    SetWindowTextW(G.tab, testo);
    InvalidateRect(G.win,NULL,FALSE);
    InvalidateRect(G.tab, NULL, FALSE);

    wchar_t titolo[512]; wcscpy(titolo, TR(L"Sonda · dentro i modelli Qwen", L"Sonda · inside Qwen models"));
    if (G.disp_modello >= SU_CPU) {
        wchar_t *tipo = W(motore_calcolo(G.m));
        swprintf(titolo, 512, L"Sonda · %ls%ls", tipo,
                 G.disp_sae == SU_GPU ? TR(L" · SAE su CUDA", L" · SAE on CUDA") : G.disp_sae == SU_CPU ? TR(L" · SAE su CPU", L" · SAE on CPU") : L"");
        free(tipo);
    }
    SetWindowTextW(G.win, titolo);
}

// Legge il motore solo a caricamento terminato, mai durante WM_PAINT.
static void sincronizza_dispositivi(void) {
    G.disp_modello = G.disp_sae = IN_ATTESA;
    if (G.m && G.modello == G.modello_caricato) {
        G.blocchi_gpu = motore_blocchi_gpu(G.m);
        G.strati_totali = motore_n_strati(G.m);
        G.disp_modello = !G.blocchi_gpu ? SU_CPU : G.blocchi_gpu > G.strati_totali ? SU_GPU : MISTO;
        if (G.sae_strato == G.strato) G.disp_sae = G.sae.gpu ? SU_GPU : SU_CPU;
    }
    aggiorna_dispositivi();
}

#include "tema.h"

static void disegna_dispositivo(HDC dc, RECT r, const wchar_t *nome, const wchar_t *valore, Dispositivo tipo) {
    static const COLORREF colori[] = {
        RGB(80, 93, 110), RGB(149, 83, 6), RGB(19, 83, 166), RGB(0, 112, 71), RGB(106, 57, 175)
    };
    COLORREF c = colori[tipo];
    int salvataggio = SaveDC(dc);
    SetBkMode(dc,TRANSPARENT);
    SelectObject(dc, GetStockObject(DC_BRUSH));
    SelectObject(dc, GetStockObject(DC_PEN));
    SetDCBrushColor(dc, mescola(c, RGB(255,255,255), 0.91));
    SetDCPenColor(dc, mescola(c, RGB(255,255,255), 0.57));
    RoundRect(dc, r.left, r.top, r.right, r.bottom, px(10), px(10));
    r.left += px(12);
    int y = (r.top + r.bottom) / 2;
    SelectObject(dc, GetStockObject(NULL_PEN));
    SetDCBrushColor(dc, c);
    Ellipse(dc, r.left, y-px(4), r.left+px(9), y+px(5));
    r.left += px(17);
    SelectObject(dc, G.font);
    SetTextColor(dc, RGB(44,55,70));
    DrawTextW(dc, nome, -1, &r, DT_VCENTER | DT_SINGLELINE);
    SIZE sz; GetTextExtentPoint32W(dc, nome, (int)wcslen(nome), &sz);
    r.left += sz.cx + px(10);
    r.right -= px(8);
    SelectObject(dc, G.font_titolo);
    SetTextColor(dc, c);
    DrawTextW(dc, valore, -1, &r, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    RestoreDC(dc, salvataggio);
}

static LRESULT CALLBACK proc_schede(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_SIZE: InvalidateRect(h, NULL, FALSE); return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc0 = BeginPaint(h, &ps);
        RECT rc; GetClientRect(h, &rc);
        HDC dc = CreateCompatibleDC(dc0); HBITMAP bm = CreateCompatibleBitmap(dc0, rc.right, rc.bottom);
        HGDIOBJ vecchia = SelectObject(dc, bm);
        FillRect(dc, &rc, GetSysColorBrush(COLOR_WINDOW));
        navigazione(dc,rc);
        BitBlt(dc0, 0, 0, rc.right, rc.bottom, dc, 0, 0, SRCCOPY);
        SelectObject(dc, vecchia);
        DeleteObject(bm); DeleteDC(dc);
        EndPaint(h, &ps);
        return 0;
    }
    case WM_MOUSEMOVE: {
        POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)}; int s = -1;
        for (int i = 0; i < N_SCHEDE; i++) if (PtInRect(&rett_schede[i], p)) s = i;
        if (s != scheda_sopra) { scheda_sopra = s; InvalidateRect(h, NULL, FALSE); }
        TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, h, 0}; TrackMouseEvent(&t);
        return 0;
    }
    case WM_MOUSELEAVE: scheda_sopra = -1; InvalidateRect(h, NULL, FALSE); return 0;
    case WM_SETCURSOR: SetCursor(LoadCursorW(NULL, (LPCWSTR)(scheda_sopra >= 0 ? IDC_HAND : IDC_ARROW))); return TRUE;
    case WM_LBUTTONDOWN: {
        POINT p = {(short)LOWORD(lp), (short)HIWORD(lp)};
        for (int i = 0; i < N_SCHEDE; i++) if (PtInRect(&rett_schede[i], p) && i != G.pagina) { mostra_pagina(i); InvalidateRect(h, NULL, FALSE); }
        return 0;
    }
    }
    return DefWindowProcW(h, msg, wp, lp);
}

// ================================================================== finestra
static void riempi_strati(void) {
    SendMessageW(G.cb_strato, CB_RESETCONTENT, 0, 0);
    if (!G.modello_scelto) return;
    const Voce *v = &CAT[G.modello];
    for (int s = 0; s < v->strati; s++) {
        char p[MAX_PATH]; int ok; percorso_sae(G.modello, s, p, sizeof p, &ok);
        wchar_t b[96];
        if (ok) swprintf(b, 96, TR(L"Strato %d · pronto", L"Layer %d · ready"), s);
        if (v->np_modello && s == v->np_strato) {
            if (ok) swprintf(b, 96, TR(L"Strato %d · pronto · con i nomi", L"Layer %d · ready · with names"), s);
            else swprintf(b, 96, TR(L"Strato %d · con i nomi · da scaricare", L"Layer %d · with names · to download"), s);
            SendMessageW(G.cb_strato, CB_ADDSTRING, 0, (LPARAM)b); continue;
        }
        else if (ok) { /* "pronto", scritto sopra */ }
        else if (v->gb_strato < 1) swprintf(b, 96, TR(L"Strato %d · da scaricare (%.0f MB)", L"Layer %d · to download (%.0f MB)"), s, v->gb_strato * 1000);
        else { swprintf(b, 96, TR(L"Strato %d · da scaricare (%.2f GB)", L"Layer %d · to download (%.2f GB)"), s, v->gb_strato); virgola(b); }
        SendMessageW(G.cb_strato, CB_ADDSTRING, 0, (LPARAM)b);
    }
    SendMessageW(G.cb_strato, CB_SETCURSEL, G.strato, 0);
}
static void x_elenca(void);
static void riempi_modelli(void) {
    SendMessageW(G.cb_modello, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < N_CAT; i++) {
        char p[MAX_PATH]; int ok = percorso_modello(i, p, sizeof p);
        wchar_t b[160];
        if (ok) { swprintf(b, 160, L"%hs · %.1f GB", CAT[i].nome, dimensione(p) / 1e9); virgola(b); }
        else if (CAT[i].dl_url) { swprintf(b, 160, TR(L"%hs · da scaricare (%.1f GB)", L"%hs · to download (%.1f GB)"), CAT[i].nome, CAT[i].dl_byte / 1e9); virgola(b); }
        else swprintf(b, 160, TR(L"%hs · manca il file", L"%hs · file missing"), CAT[i].nome);
        SendMessageW(G.cb_modello, CB_ADDSTRING, 0, (LPARAM)b);
    }
    int selezione = G.modello_in_coda >= 0 ? G.modello_in_coda : G.modello_scelto ? G.modello : -1;
    SendMessageW(G.cb_modello, CB_SETCURSEL, selezione, 0);
    x_elenca();
}

static void disponi(void);
static void x_tasti(int pronto);
static int x_remoto(void);
static void aggiorna_tasti(void) {
    int occ = G.occupato != 0, dl = G.scaricando != 0;
    int in_coda = G.modello_in_coda >= 0;
    char percorso[MAX_PATH];
    int locale = G.modello_scelto && percorso_modello(G.modello, percorso, sizeof percorso);
    int pronto = G.modello_scelto && !occ && G.m && G.modello == G.modello_caricato;
    x_tasti(pronto);
    EnableWindow(G.analizza, pronto);
    EnableWindow(G.confronta, pronto); EnableWindow(G.genera, x_remoto() ? !occ && !G.classico : pronto);
    EnableWindow(G.pulisci_st, !occ && (GetWindowTextLengthW(G.orig) || GetWindowTextLengthW(G.mod)));
    EnableWindow(G.indice_bt, pronto);
    int fermabile = occ && (lavoro_attivo == lav_confronta || lavoro_attivo == lav_genera ||
                            lavoro_attivo == lav_indice || lavoro_attivo == lav_nome || lavoro_attivo == lav_web || lavoro_attivo == lav_importa);
    ShowWindow(G.ferma, fermabile ? SW_SHOW : SW_HIDE);
    EnableWindow(G.ferma, fermabile && !G.ferma_lavoro);
    EnableWindow(G.cb_corpus, !occ && !dl);
    EnableWindow(G.suggerisci, pronto); EnableWindow(G.mostra, pronto);
    EnableWindow(G.cb_strato, G.modello_scelto && !occ); EnableWindow(G.tutte, pronto);
    EnableWindow(G.salva, pronto); EnableWindow(G.etichetta, pronto); EnableWindow(G.nomina, pronto);
    EnableWindow(G.bt_tutti, G.modello_scelto && !dl && !in_coda); EnableWindow(G.bt_annulla, dl);
    SetWindowTextW(G.bt_modello, in_coda ? TR(L"Cambio in coda", L"Switch queued") :
                   lavoro_attivo == lav_carica ? TR(L"Caricamento…", L"Loading…") :
                   G.disp_modello >= SU_CPU ? TR(L"Caricato", L"Loaded") :
                   locale || !G.modello_scelto ? TR(L"Carica modello", L"Load model") : TR(L"Scarica il modello", L"Download model"));
    EnableWindow(G.bt_modello, G.modello_scelto && !occ && !pronto && !dl && (locale || CAT[G.modello].dl_url));
    ShowWindow(G.barra, dl ? SW_SHOW : SW_HIDE);
    disponi();
}

static HWND crea(const wchar_t *cls, const wchar_t *t, DWORD stile, DWORD ex, int id, int pagina) {
    if (!lstrcmpiW(cls,WC_COMBOBOXW)) stile |= CBS_OWNERDRAWFIXED|CBS_HASSTRINGS;   // vedi ui_voce
    if (!lstrcmpiW(cls,WC_LISTVIEWW)) stile |= LVS_SHAREIMAGELISTS;
    HWND h = CreateWindowExW(ex & ~WS_EX_CLIENTEDGE, cls, t, WS_CHILD | stile, 0, 0, 10, 10, G.win, (HMENU)(intptr_t)id, G.ist, NULL);
    G.ctl[G.n_ctl++] = (Ctl){h, pagina};
    return h;
}
static HWND etichetta_statica(const wchar_t *t, int pagina) { return crea(L"STATIC", t, SS_LEFT | SS_CENTERIMAGE, 0, -1, pagina); }

static HWND lbl_quante, lbl_a, lbl_b, lbl_q2, lbl_prompt, lbl_feat3, lbl_forza, lbl_durata, lbl_strati, lbl_trattino, lbl_inizio, lbl_ntok, lbl_temp, lbl_seme, lbl_orig, lbl_mod,
            lbl_feat4, lbl_et, lbl_sugg, lbl_tutte, lbl_modello, lbl_strato, lbl_corpus;

static void cambia_modello(int mod);
#include "esplora_token.h"
#include "steering_remoto.h"

#define ESEMPIO_A TR(L"Sono frustrato, non funziona niente.\r\nHo provato mille volte e continua a darmi errore, basta!\r\nChe nervi, ancora questa stampante bloccata.\r\nI'm so frustrated, nothing works and I've tried everything.\r\nUgh, it crashed again for the third time today.", L"I'm so frustrated, nothing works and I've tried everything.\r\nI tried a thousand times and it keeps failing, enough!\r\nUgh, the printer is jammed again.\r\nThis is driving me crazy, it never works.\r\nUgh, it crashed again for the third time today.")
#define ESEMPIO_B TR(L"Sono tranquillo, funziona tutto.\r\nHo provato una volta ed e' andato subito, perfetto.\r\nChe bello, la stampante ha stampato al primo colpo.\r\nI'm calm, everything works and I'm happy with it.\r\nIt ran smoothly again for the third time today.", L"I'm calm, everything works and I'm happy with it.\r\nI tried once and it worked right away, perfect.\r\nGreat, the printer printed on the first try.\r\nThis is so relaxing, it always works.\r\nIt ran smoothly again for the third time today.")

static void crea_controlli(void) {
    G.tab = CreateWindowExW(0, L"SondaSchede", L"", WS_CHILD | WS_VISIBLE, 0, 0, 10, 10, G.win, (HMENU)ID_TAB, G.ist, NULL);

    lbl_modello = etichetta_statica(TR(L"Modello", L"Model"), -1);
    G.cb_modello = crea(WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, ID_MODELLO, -1);
    SendMessageW(G.cb_modello, CB_SETCUEBANNER, 0, (LPARAM)TR(L"Scegli un modello…", L"Choose a model…"));
    lbl_strato = etichetta_statica(TR(L"Strato", L"Layer"), -1);
    G.cb_strato = crea(WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, ID_STRATO, -1);
    G.bt_modello = crea(L"BUTTON", TR(L"Scarica il modello", L"Download model"), BS_PUSHBUTTON | WS_TABSTOP, 0, ID_SCARICA_MODELLO, -1);
    G.bt_tutti = crea(L"BUTTON", TR(L"Scarica tutti gli strati", L"Download all layers"), BS_PUSHBUTTON | WS_TABSTOP, 0, ID_SCARICA_TUTTI, -1);
    G.bt_annulla = crea(L"BUTTON", TR(L"Annulla", L"Cancel"), BS_PUSHBUTTON | WS_TABSTOP, 0, ID_ANNULLA, -1);
    G.barra = crea(PROGRESS_CLASSW, L"", 0, 0, ID_BARRA, -1);
    SendMessageW(G.barra, PBM_SETRANGE32, 0, 1000);
    G.stato = crea(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS | SS_CENTERIMAGE, 0, ID_STATO, -1);
    G.carica = CreateWindowExW(0, L"SondaCarica", L"", WS_CHILD, 0, 0, 10, 10, G.win, NULL, G.ist, NULL);   // fuori da G.ctl: la mostra solo il caricamento

    // 1. cosa si accende
    G.testo = crea(L"EDIT", L"",
                   ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, ID_TESTO, 0);
    SetWindowSubclass(G.testo, proc_casella_frase, 1, 0);
    lbl_quante = etichetta_statica(TR(L"Max feature", L"Max features"), 0);
    G.quante = crea(L"EDIT", L"50", ES_NUMBER | WS_TABSTOP | ES_CENTER, WS_EX_CLIENTEDGE, ID_QUANTE, 0);
    SendMessageW(G.quante, EM_SETLIMITTEXT, 5, 0);
    G.analizza = crea(L"BUTTON", TR(L"Analizza", L"Analyze"), BS_DEFPUSHBUTTON | WS_TABSTOP, 0, ID_ANALIZZA, 0);
    G.calore = crea(L"SondaCalore", L"", 0, WS_EX_CLIENTEDGE, ID_CALORE, 0);
    G.titolo1 = crea(L"STATIC", TR(L"Feature più forti nella frase", L"Strongest features in the sentence"), SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX | SS_ENDELLIPSIS, 0, ID_TITOLO1, 0);
    G.estendi = crea(L"BUTTON", TR(L"Mostra tutte", L"Show all"), BS_PUSHBUTTON | WS_TABSTOP, 0, ID_ESTENDI, 0);
    G.cerca1 = crea(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, ID_CERCA1, 0);
    SendMessageW(G.cerca1, EM_SETLIMITTEXT, 60, 0);
    SendMessageW(G.cerca1, EM_SETCUEBANNER, TRUE, (LPARAM)TR(L"Cerca: id o nome", L"Search: id or name"));
    EnableWindow(G.estendi, FALSE);
    G.lista1 = crea(WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP, WS_EX_CLIENTEDGE, ID_LISTA1, 0);
    G.esempi1 = crea(L"SondaEsempi", L"", 0, WS_EX_CLIENTEDGE, ID_ESEMPI1, 0);
    SetWindowLongPtrW(G.esempi1, GWLP_USERDATA, (LONG_PTR)&G.es1);
    { const wchar_t *t[] = {L"feature", TR(L"picco", L"peak"), TR(L"sul token", L"on token"), TR(L"token accesi", L"tokens lit"), TR(L"etichetta", L"label")}; int l[] = {70, 60, 90, 90, 260}; lv_colonne(G.lista1, t, l, 5); }

    // 2. confronta
    lbl_a = etichetta_statica(TR(L"Gruppo A (una frase per riga)", L"Group A (one sentence per line)"), 1);
    lbl_b = etichetta_statica(TR(L"Gruppo B", L"Group B"), 1);
    G.gruppo_a = crea(L"EDIT", ESEMPIO_A, ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL | ES_WANTRETURN | WS_TABSTOP, WS_EX_CLIENTEDGE, ID_GRUPPO_A, 1);
    G.gruppo_b = crea(L"EDIT", ESEMPIO_B, ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL | ES_WANTRETURN | WS_TABSTOP, WS_EX_CLIENTEDGE, ID_GRUPPO_B, 1);
    lbl_q2 = etichetta_statica(TR(L"Quante per lato", L"How many per side"), 1);
    G.quante2 = crea(L"EDIT", L"10", ES_NUMBER | WS_TABSTOP | ES_CENTER, WS_EX_CLIENTEDGE, ID_QUANTE2, 1);
    G.confronta = crea(L"BUTTON", TR(L"Confronta", L"Compare"), BS_PUSHBUTTON | WS_TABSTOP, 0, ID_CONFRONTA, 1);
    G.lista2 = crea(WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP, WS_EX_CLIENTEDGE, ID_LISTA2, 1);
    { const wchar_t *t[] = {L"feature", TR(L"lato", L"side"), TR(L"differenza", L"difference"), TR(L"media A", L"mean A"), TR(L"media B", L"mean B"), TR(L"etichetta", L"label")}; int l[] = {70, 80, 80, 70, 70, 300}; lv_colonne(G.lista2, t, l, 6); }

    // 3. steering
    lbl_prompt = etichetta_statica(L"Prompt", 2);
    G.prompt = crea(L"EDIT", TR(L"Oggi in pescheria ho visto", L"Today at the fish market I saw"), ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, ID_PROMPT, 2);
    lbl_inizio = etichetta_statica(L"Inject", 2);
    G.inizio = crea(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, ID_INIZIO, 2);
    SendMessageW(G.inizio, EM_SETCUEBANNER, TRUE, (LPARAM)TR(L"Come comincia la risposta (facoltativo)", L"How the answer starts (optional)"));
    SendMessageW(G.inizio, EM_SETLIMITTEXT, 500, 0);
    lbl_strati = etichetta_statica(TR(L"Strati", L"Layers"), 2);
    G.strato_da = crea(L"EDIT", L"", ES_NUMBER | WS_TABSTOP | ES_CENTER, WS_EX_CLIENTEDGE, ID_STRATO_DA, 2);
    lbl_trattino = etichetta_statica(L"–", 2);
    G.strato_a = crea(L"EDIT", L"", ES_NUMBER | WS_TABSTOP | ES_CENTER, WS_EX_CLIENTEDGE, ID_STRATO_A, 2);
    SendMessageW(G.strato_da, EM_SETLIMITTEXT, 3, 0); SendMessageW(G.strato_a, EM_SETLIMITTEXT, 3, 0);
    lbl_feat3 = etichetta_statica(L"Feature", 2);
    G.feat3 = crea(L"EDIT", L"1790", ES_NUMBER | WS_TABSTOP | ES_CENTER, WS_EX_CLIENTEDGE, ID_FEAT3, 2);
    G.da_gruppi = crea(L"BUTTON", TR(L"Gruppi A−B", L"Groups A−B"), BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 0, ID_DA_GRUPPI, 2);
    G.da_feature = crea(L"BUTTON", L"Feature", BS_AUTORADIOBUTTON, 0, ID_DA_FEATURE, 2);
    SendMessageW(G.da_gruppi, BM_SETCHECK, BST_CHECKED, 0);
    G.aggiungi_st = crea(L"BUTTON", TR(L"Aggiungi", L"Add"), BS_AUTORADIOBUTTON | WS_GROUP | WS_TABSTOP, 0, ID_AGGIUNGI_ST, 2);
    G.attenua_st = crea(L"BUTTON", TR(L"Attenua", L"Reduce"), BS_AUTORADIOBUTTON, 0, ID_ATTENUA_ST, 2);
    SendMessageW(G.aggiungi_st, BM_SETCHECK, BST_CHECKED, 0);
    wcscpy(G.forze_st[ST_AGGIUNGI], TR(L"0,5", L"0.5"));
    wcscpy(G.forze_st[ST_ATTENUA], L"65");
    wcscpy(G.forze_st[ST_CONTINUA], TR(L"0,3", L"0.3"));
    wcscpy(G.forze_st[ST_FASCIA], TR(L"0,65", L"0.65"));
    lbl_forza = etichetta_statica(TR(L"Forza", L"Strength"), 2);
    G.forza = crea(L"EDIT", G.forze_st[ST_AGGIUNGI], WS_GROUP | WS_TABSTOP | ES_CENTER, WS_EX_CLIENTEDGE, ID_FORZA, 2);
    SendMessageW(G.forza, EM_SETLIMITTEXT, 15, 0);
    G.guida_st = crea(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS | SS_CENTERIMAGE, 0, -1, 2);
    { wchar_t d[8]; swprintf(d, 8, L"%d", DURATA_ST);
      G.durata = crea(L"EDIT", d, ES_NUMBER | WS_TABSTOP | ES_CENTER, WS_EX_CLIENTEDGE, ID_DURATA, 2); }
    SendMessageW(G.durata, EM_SETLIMITTEXT, 3, 0);
    lbl_durata = etichetta_statica(TR(L"token", L"tokens"), 2);
    G.opzioni_bt = crea(L"BUTTON", TR(L"Opzioni  ▾", L"Options  ▾"), BS_PUSHBUTTON | WS_TABSTOP, 0, ID_OPZIONI_ST, 2);
    G.tipo_st = crea(WC_COMBOBOXW, L"", CBS_DROPDOWNLIST | WS_TABSTOP, 0, ID_TIPO_ST, 2);
    SendMessageW(G.tipo_st, CB_ADDSTRING, 0, (LPARAM)TR(L"Steering iniziale", L"Initial steering"));
    SendMessageW(G.tipo_st, CB_ADDSTRING, 0, (LPARAM)TR(L"Aggiunta continua", L"Constant addition"));
    SendMessageW(G.tipo_st, CB_ADDSTRING, 0, (LPARAM)TR(L"Spegni la feature", L"Switch off feature"));
    SendMessageW(G.tipo_st, CB_ADDSTRING, 0, (LPARAM)L"DwarfStar");
    SendMessageW(G.tipo_st, CB_SETCURSEL, ST_DWARFSTAR, 0);   // gli altri modi restano solo da riga di comando
    G.modo_ab = crea(L"BUTTON", TR(L"Usa A−B da Confronta", L"Use A−B from Compare"), BS_AUTOCHECKBOX | WS_TABSTOP, 0, ID_MODO_AB, 2);
    lbl_ntok = etichetta_statica(TR(L"Token", L"Tokens"), 2);
    G.ntok = crea(L"EDIT", L"200", ES_NUMBER | WS_TABSTOP | ES_CENTER, WS_EX_CLIENTEDGE, ID_NTOK, 2);
    lbl_temp = etichetta_statica(TR(L"Temperatura", L"Temperature"), 2);
    G.temp = crea(L"EDIT", L"0", WS_TABSTOP | ES_CENTER, WS_EX_CLIENTEDGE, ID_TEMP, 2);
    lbl_seme = etichetta_statica(TR(L"Seme", L"Seed"), 2);
    G.seme = crea(L"EDIT", L"0", ES_NUMBER | WS_TABSTOP | ES_CENTER, WS_EX_CLIENTEDGE, ID_SEME, 2);
    G.genera = crea(L"BUTTON", TR(L"Genera", L"Generate"), BS_PUSHBUTTON | WS_TABSTOP, 0, ID_GENERA, 2);
    G.pulisci_st = crea(L"BUTTON", TR(L"Pulisci risultati", L"Clear results"), BS_PUSHBUTTON | WS_TABSTOP | WS_DISABLED, 0, ID_PULISCI_ST, 2);
    G.ferma = crea(L"BUTTON", TR(L"Ferma", L"Stop"), BS_PUSHBUTTON | WS_TABSTOP, 0, ID_FERMA, -1);
    G.impostazioni = crea(L"BUTTON", TR(L"Impostazioni", L"Settings"), BS_PUSHBUTTON | WS_TABSTOP, 0, ID_IMPOSTAZIONI, -1);
    G.info3 = crea(L"STATIC", L"", SS_LEFT | SS_ENDELLIPSIS | SS_CENTERIMAGE, 0, ID_INFO3, 2);
    lbl_orig = etichetta_statica(TR(L"Originale", L"Original"), 2);
    lbl_mod = etichetta_statica(TR(L"Con steering", L"With steering"), 2);
    G.orig = crea(L"EDIT", L"", ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL | ES_READONLY, WS_EX_CLIENTEDGE, ID_ORIG, 2);
    G.mod = crea(L"EDIT", L"", ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL | ES_READONLY, WS_EX_CLIENTEDGE, ID_MOD, 2);

    // 4. esplora
    lbl_corpus = etichetta_statica(L"Corpus", 3);
    G.cb_corpus = crea(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 0, ID_CORPUS, 3);
    G.indice_bt = crea(L"BUTTON", TR(L"Costruisci indice", L"Build index"), BS_PUSHBUTTON | WS_TABSTOP, 0, ID_INDICE, 3);
    G.suggerisci = crea(L"BUTTON", TR(L"Suggerisci feature", L"Suggest features"), BS_PUSHBUTTON | WS_TABSTOP, 0, ID_SUGGERISCI, 3);
    lbl_feat4 = etichetta_statica(L"Feature", 3);
    G.feat4 = crea(L"EDIT", L"0", ES_NUMBER | WS_TABSTOP | ES_CENTER, WS_EX_CLIENTEDGE, ID_FEAT4, 3);
    G.mostra = crea(L"BUTTON", TR(L"Mostra esempi", L"Show examples"), BS_PUSHBUTTON | WS_TABSTOP, 0, ID_MOSTRA, 3);
    G.esempi4 = crea(L"SondaEsempi", L"", 0, WS_EX_CLIENTEDGE, ID_ESEMPI4, 3);
    SetWindowLongPtrW(G.esempi4, GWLP_USERDATA, (LONG_PTR)&G.es4);
    lbl_et = etichetta_statica(TR(L"La tua etichetta per questa feature", L"Your label for this feature"), 3);
    G.etichetta = crea(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, ID_ETICHETTA, 3);
    G.salva = crea(L"BUTTON", TR(L"Salva etichetta", L"Save label"), BS_PUSHBUTTON | WS_TABSTOP, 0, ID_SALVA, 3);
    G.nomina = crea(L"BUTTON", TR(L"Proponi un nome", L"Suggest a name"), BS_PUSHBUTTON | WS_TABSTOP, 0, ID_NOMINA, 3);
    lbl_sugg = etichetta_statica(TR(L"Feature selettive", L"Selective features"), 3);
    G.sugg = crea(WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP, WS_EX_CLIENTEDGE, ID_SUGG, 3);
    { const wchar_t *t[] = {L"feature", TR(L"token accesi", L"tokens lit"), TR(L"picco", L"peak"), TR(L"etichetta", L"label")}; int l[] = {70, 85, 60, 200}; lv_colonne(G.sugg, t, l, 4); }
    lbl_tutte = etichetta_statica(TR(L"Etichette salvate per questo modello", L"Labels saved for this model"), 3);
    G.tutte = crea(WC_LISTVIEWW, L"", LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP, WS_EX_CLIENTEDGE, ID_TUTTE, 3);
    { const wchar_t *t[] = {TR(L"strato", L"layer"), L"feature", TR(L"etichetta", L"label")}; int l[] = {55, 70, 300}; lv_colonne(G.tutte, t, l, 3); }
    x_crea();
}

static void metti(HWND h, int x, int y, int w, int hh) {
    if (w < 0) w = 0;
    if (hh < 0) hh = 0;
    RECT r; GetWindowRect(h, &r); MapWindowPoints(NULL, G.win, (POINT *)&r, 2);
    if (r.left == x && r.top == y && r.right - r.left == w && r.bottom - r.top == hh) return;
    // Senza NOCOPYBITS Windows ricopia i vecchi pixel: allo zoom restavano pezzi di scritte.
    SetWindowPos(h, NULL, x, y, w, hh, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
}

static int durata_visibile(void);
#include "server_ui.h"
#include "interfaccia.h"

static void aggiorna_esplora(void);
static void mostra_pagina(int p) {
    if (p == 4) x_elenca();
    if (p != 4) { x_ferma(); if(G.pagina==4) SetWindowTextW(G.win,L"Sonda"); }
    G.pagina = p;
    if (G.tab) InvalidateRect(G.tab, NULL, FALSE);
    disponi();
    for (int i = 0; i < G.n_ctl; i++) {
        Ctl *c = &G.ctl[i];
        if (c->h == G.barra || c->h == G.ferma) continue;
        if (c->h == G.stato && G.carica_vis) continue;
        ShowWindow(c->h, c->pagina < 0 || c->pagina == p ? SW_SHOW : SW_HIDE);
    }
    if (p == 3 && !G.occupato && !G.prova && !G.es4.titolo[0]) aggiorna_esplora();
    aggiorna_tasti();
    disponi();   // il giro qui sopra rimostra anche i comandi che la scheda tiene nascosti
}

// ------------------------------------------------------------------ azioni
static void azione_analizza(void) {
    if (!GetWindowTextLengthW(G.testo)) {
        stato(TR(L"Scrivi una frase da analizzare.", L"Write a sentence to analyze."));
        SetFocus(G.testo);
        if (G.prova) SetTimer(G.win, 1, 600, NULL);
        return;
    }
    ArgAnalisi *a = malloc(sizeof *a);
    a->testo = testo_u8(G.testo); a->strato = G.strato;
    if (!avvia(lav_analizza, a)) { free(a->testo); free(a); }
}
static void azione_confronta(void) {
    ArgConfronto *a = calloc(1, sizeof *a);
    char *ta = testo_u8(G.gruppo_a), *tb = testo_u8(G.gruppo_b);
    a->a = righe_di(ta, &a->na); a->b = righe_di(tb, &a->nb); free(ta); free(tb);
    a->strato = G.strato; a->quante = (int)numero(G.quante2, 10);
    if (a->quante < 1) a->quante = 1;
    if (a->quante > 50) a->quante = 50;
    if (!a->na || !a->nb) { stato(TR(L"Servono frasi in tutti e due i gruppi (una per riga).", L"Both groups need sentences (one per line).")); free(a->a); free(a->b); free(a); return; }
    if (!avvia(lav_confronta, a)) { for (int i = 0; i < a->na; i++) free(a->a[i]); for (int i = 0; i < a->nb; i++) free(a->b[i]); free(a->a); free(a->b); free(a); }
}
static int tipo_steering(void) { return (int)SendMessageW(G.tipo_st, CB_GETCURSEL, 0, 0); }

static int operazione_st(void) {
    int tipo = tipo_steering();
    if (tipo == ST_SPEGNI) return ST_SPENTA;
    if (tipo == ST_SOMMA) return ST_CONTINUA;
    if (tipo == ST_DWARFSTAR) return ST_FASCIA;
    return IsDlgButtonChecked(G.win, ID_ATTENUA_ST) == BST_CHECKED ? ST_ATTENUA : ST_AGGIUNGI;
}

// La casella dei token del decadimento sta dentro la frase: «A zero in [12] token».
static int durata_visibile(void) {
    int tipo = tipo_steering();
    return (tipo == ST_INIZIALE || tipo == ST_DWARFSTAR) && numero(G.forza, 0) != 0;
}
// La fascia del vettore pubblicato da antirez (16-23 su 40), in proporzione agli strati del modello.
static void fascia_predefinita(void) {
    if (x_remoto()) return;   // la larghezza del modello la dice il server
    int n = CAT[G.modello].strati;
    if (G.strati_fascia == n) return;
    G.strati_fascia = n;
    wchar_t b[8];
    swprintf(b, 8, L"%d", (int)lround(n * 16 / 40.0)); SetWindowTextW(G.strato_da, b);
    swprintf(b, 8, L"%d", (int)lround(n * 23 / 40.0)); SetWindowTextW(G.strato_a, b);
}
static int durata_steering(void) {
    int d = (int)numero(G.durata, DURATA_ST);
    // 0 = forza costante, come senza --dir-steering-fade
    return d < 0 ? 0 : d > DURATA_MAX ? DURATA_MAX : d;
}

static void guida_steering(void) {
    if (!G.guida_st || !G.durata) return;
    int tipo = tipo_steering();
    double f = numero(G.forza, 0);
    SetWindowTextW(lbl_durata, numero(G.durata, 1) == 0 ? TR(L"= costante", L"= constant") : TR(L"token", L"tokens"));
    if (durata_visibile())
        SetWindowTextW(G.guida_st, operazione_st() == ST_ATTENUA && f < 0 ?
            TR(L"Amplifica per", L"Boost for") : !G.classico ? L"Fade" : TR(L"A zero in", L"Fades over"));
    else SetWindowTextW(G.guida_st, tipo == ST_SPEGNI ? TR(L"Spegne la feature solo quando è attiva.", L"Switches off the feature only where it fires.") :
        tipo == ST_SOMMA ? TR(L"Aggiunge il vettore a ogni token.", L"Adds the vector to every token.") :
        TR(L"Nessun intervento", L"No intervention"));
}

// Prima di generare, la riga del riepilogo dice da dove viene la direzione.
static int info_suggerita;
static void suggerimento_steering(void) {
    if (G.classico || (GetWindowTextLengthW(G.info3) && !info_suggerita)) return;
    info_suggerita = 1;
    SetWindowTextW(G.info3, x_remoto() && !X.collegato ?
        TR(L"Genera collega il server da solo. La prima volta carica il modello e servono alcuni minuti.",
           L"Generate connects to the server by itself. The first time it loads the model and takes a few minutes.") :
        tipo_steering() == ST_DWARFSTAR ?
        TR(L"Toglie dal modello ciò che distingue il gruppo A dal gruppo B della scheda Confronta.",
           L"Removes from the model what sets group A apart from group B in the Compare tab.") :
        TR(L"Aggiunge al modello una feature dello SAE, allo strato scelto in alto.",
           L"Adds one SAE feature to the model, at the layer chosen above."));
}
// I due tasti della scheda: gruppi A−B (toglie, su una fascia) o una feature dello SAE (aggiunge, su uno strato).
static void scegli_direzione(int feature) {
    CheckRadioButton(G.win, ID_DA_GRUPPI, ID_DA_FEATURE, feature ? ID_DA_FEATURE : ID_DA_GRUPPI);
    if (feature) {
        CheckRadioButton(G.win, ID_AGGIUNGI_ST, ID_ATTENUA_ST, ID_AGGIUNGI_ST);
        SendMessageW(G.modo_ab, BM_SETCHECK, BST_UNCHECKED, 0);
    }
    SendMessageW(G.tipo_st, CB_SETCURSEL, feature ? ST_INIZIALE : ST_DWARFSTAR, 0);
}

static void opzioni_steering(int cambio_tipo);
// Cambio fra modello sul PC e Pod: sul server non c'è uno SAE, quindi restano i gruppi A−B.
static void steering_sorgente(void) {
    if (G.classico || !G.da_feature) return;
    if (x_remoto()) scegli_direzione(0);
    EnableWindow(G.da_feature, !x_remoto());
    G.strati_fascia = 0;
    if (x_remoto()) { SetWindowTextW(G.strato_da, L""); SetWindowTextW(G.strato_a, L""); }
    opzioni_steering(1);
}
static void opzioni_steering(int cambio_tipo) {
    int tipo = tipo_steering(), sp = tipo == ST_SPEGNI, ds = tipo == ST_DWARFSTAR;
    if (sp) SendMessageW(G.modo_ab, BM_SETCHECK, BST_UNCHECKED, 0);
    if (ds) { SendMessageW(G.modo_ab, BM_SETCHECK, BST_CHECKED, 0); fascia_predefinita(); }
    suggerimento_steering();
    SetWindowTextW(lbl_ntok, !G.classico ? TR(L"Lunghezza", L"Length") : TR(L"Token", L"Tokens"));
    int ab = SendMessageW(G.modo_ab, BM_GETCHECK, 0, 0) == BST_CHECKED;
    EnableWindow(G.modo_ab, !sp && !ds);
    EnableWindow(G.feat3, !ab);
    EnableWindow(G.forza, !sp);
    int op = operazione_st();
    SetWindowTextW(lbl_forza, op == ST_ATTENUA ? TR(L"Forza (%)", L"Strength (%)") : TR(L"Forza", L"Strength"));
    if (cambio_tipo && op != G.precedente_st) {
        if (G.precedente_st != ST_SPENTA)
            GetWindowTextW(G.forza, G.forze_st[G.precedente_st], 16);
        G.precedente_st = op;
        SetWindowTextW(G.forza, sp ? L"" : G.forze_st[op]);
    }
    SetWindowTextW(G.opzioni_bt, G.opzioni_st ? TR(L"Opzioni  ▴", L"Options  ▴") : TR(L"Opzioni  ▾", L"Options  ▾"));
    guida_steering();
    disponi();
}

static int leggi_forza(float *valore) {
    wchar_t b[32], *fine;
    GetWindowTextW(G.forza, b, 32);
    for (wchar_t *p = b; *p; p++) if (*p == L',') *p = L'.';
    double x = wcstod(b, &fine);
    if (fine == b || !isfinite(x) || !isfinite((float)x)) return 0;
    while (iswspace(*fine)) fine++;
    if (*fine || (operazione_st() == ST_ATTENUA && fabs(x) > 100)) return 0;
    if (operazione_st() == ST_AGGIUNGI && (x < 0 || x > 1)) return 0;
    if (operazione_st() == ST_FASCIA && (x < -0.5 || x > 1)) return 0;   // sotto lo zero la fascia si moltiplica strato dopo strato
    *valore = (float)x;
    return 1;
}

static void pulisci_risultati_steering(void) {
    SetWindowTextW(G.orig, L"");
    SetWindowTextW(G.mod, L"");
    SetWindowTextW(G.info3, L"");
    SetWindowTextW(lbl_mod, TR(L"Con steering", L"With steering"));
    SetWindowTextW(lbl_orig, TR(L"Originale", L"Original"));
    suggerimento_steering();
    EnableWindow(G.pulisci_st, FALSE);
}

static void azione_genera(void) {
    ArgGenera *a = calloc(1, sizeof *a);
    a->prompt = testo_u8(G.prompt);
    if (!*a->prompt) { stato(TR(L"Scrivi un prompt.", L"Write a prompt.")); free(a->prompt); free(a); return; }
    a->strato = G.strato; a->modo_ab = SendMessageW(G.modo_ab, BM_GETCHECK, 0, 0) == BST_CHECKED;
    a->spegni = tipo_steering() == ST_SPEGNI;
    a->iniziale = tipo_steering() == ST_INIZIALE;
    a->aggiungi = operazione_st() == ST_AGGIUNGI;
    a->feature = (int)numero(G.feat3, 0);
    if (!a->spegni && !leggi_forza(&a->forza)) {
        stato(a->aggiungi ? TR(L"Per aggiungere usa una forza tra 0 e 1, per esempio 0,5.",
                               L"To add, use a strength between 0 and 1, for example 0.5.")
              : operazione_st() == ST_FASCIA ? TR(L"Forza da −0,5 a 1, per esempio 0,65. Positiva toglie la direzione, negativa la rinforza.",
                                                  L"Strength from −0.5 to 1, for example 0.65. Positive removes the direction, negative boosts it.")
              : a->iniziale ? TR(L"Forza da −100 a 100. Un valore positivo attenua, uno negativo amplifica.",
                               L"Strength from −100 to 100. Positive reduces, negative boosts.")
                          : TR(L"Inserisci un numero per la forza.", L"Enter a number for strength."));
        SetFocus(G.forza); free(a->prompt); free(a);
        if (G.prova) SetTimer(G.win, 1, 600, NULL);
        return;
    }
    a->max_tok = (int)numero(G.ntok, 40); if (a->max_tok < 1) a->max_tok = 1; if (a->max_tok > 500) a->max_tok = 500;
    a->durata = durata_steering();
    if (tipo_steering() == ST_DWARFSTAR) {
        fascia_predefinita();
        int ultimo = x_remoto() ? 511 : motore_n_strati(G.m) - 1;
        a->dwarfstar = 1; a->da = (int)numero(G.strato_da, -1); a->fino = (int)numero(G.strato_a, -1);
        int automatico = x_remoto() && a->da < 0 && a->fino < 0;   // campi vuoti: la fascia la propone il server
        if (!automatico && (a->da < 0 || a->fino < a->da || a->fino > ultimo)) {
            wchar_t msg[160]; swprintf(msg, 160, TR(L"Strati da 0 a %d, il primo non oltre il secondo.", L"Layers from 0 to %d, the first not above the second."), ultimo);
            stato(msg); SetFocus(G.strato_da); free(a->prompt); free(a);
            if (G.prova) SetTimer(G.win, 1, 600, NULL);
            return;
        }
    }
    if (!G.classico) {
        a->inizio = testo_u8(G.inizio);
        if (!*a->inizio) { free(a->inizio); a->inizio = NULL; }
    }
    a->temp = (float)numero(G.temp, 0); a->seme = (uint32_t)numero(G.seme, 0);
    if (a->modo_ab) {
        char *ta = testo_u8(G.gruppo_a), *tb = testo_u8(G.gruppo_b);
        a->a = righe_di(ta, &a->na); a->b = righe_di(tb, &a->nb); free(ta); free(tb);
    }
    if (a->dwarfstar && a->na != a->nb) {
        stato(TR(L"Gruppi diversi (A %d, B %d). Usa lo stesso numero di frasi per creare le coppie.",
                 L"Different group sizes (A %d, B %d). Use equal numbers of prompts to form pairs."), a->na, a->nb);
        for (int i=0;i<a->na;i++) free(a->a[i]);
        for (int i=0;i<a->nb;i++) free(a->b[i]);
        free(a->a); free(a->b); free(a->inizio); free(a->prompt); free(a);
        if (G.prova) SetTimer(G.win,1,600,NULL);
        return;
    }
    a->remoto = x_remoto() && a->dwarfstar;
    a->server = *server_attivo();
    if (a->remoto && !ssh_valido(&a->server)) {
        stato(TR(L"Controlla il profilo SSH.", L"Check the SSH profile.")); SetFocus(X.host);
        for (int i = 0; i < a->na; i++) free(a->a[i]);
        for (int i = 0; i < a->nb; i++) free(a->b[i]);
        free(a->a); free(a->b); free(a->inizio); free(a->prompt); free(a); return;
    }
    wchar_t *p = W(a->remoto || CAT[G.modello_caricato].chat_qwen3 ? "" : a->prompt);
    EnableWindow(G.pulisci_st, FALSE);
    SetWindowTextW(G.orig, p); SetWindowTextW(G.mod, p); free(p);
    SetWindowTextW(G.info3, L"");
    info_suggerita = 0;
    G.ultimo_spegni = a->spegni;
    SetWindowTextW(lbl_orig, a->inizio ? TR(L"Originale, con lo stesso inject", L"Original, with the same inject") : TR(L"Originale", L"Original"));
    SetWindowTextW(lbl_mod, a->spegni ? TR(L"Con la feature spenta", L"With the feature off") : TR(L"Con steering", L"With steering"));
    if (!avvia(lav_genera, a)) { free(a->inizio); free(a->prompt); free(a->a); free(a->b); free(a); }
}
static void svuota_suggerimenti(void) {
    SendMessageW(G.sugg, LVM_DELETEALLITEMS, 0, 0);
    SetWindowTextW(lbl_sugg, TR(L"Feature selettive", L"Selective features"));
}

static void azione_suggerisci(void) {
    carica_indice_se_serve(G.strato);
    svuota_suggerimenti();
    if (!G.ix) { stato(TR(L"Costruisci l'indice per questo corpus e strato.", L"Build the index for this corpus and layer.")); return; }
    // Riferimento: 5-30 attivazioni sui 7701 token utili delle 544 frasi.
    // Gli indici IX1 non registravano il numero di token.
    double scala = G.ix->n_token ? G.ix->n_token / 7701.0 : 1;
    int minimo = (int)lround(5 * scala), massimo = (int)lround(30 * scala);
    if (minimo < 1) minimo = 1;
    if (massimo < 1) massimo = 1;
    wchar_t titolo[128];
    if (massimo == minimo) swprintf(titolo, 128, TR(L"Feature selettive · su %d token · per picco", L"Selective features · on %d tokens · by peak"), minimo);
    else swprintf(titolo, 128, TR(L"Feature selettive · da %d a %d token accesi · per picco", L"Selective features · %d to %d tokens lit · by peak"), minimo, massimo);
    SetWindowTextW(lbl_sugg, titolo);
    enum { LIMITE = 40 };
    int c[LIMITE], n = 0, vive = 0;
    for (int f = 0; f < G.ix->d_sae; f++) {
        int conta = G.ix->conteggi[f];
        vive += conta > 0;
        if (conta < minimo || conta > massimo) continue;
        int j = n < LIMITE ? n : LIMITE;
        float picco = G.ix->occ[(size_t)f * INDICE_TOP].v;
        while (j && G.ix->occ[(size_t)c[j-1] * INDICE_TOP].v < picco) {
            if (j < LIMITE) c[j] = c[j-1];
            j--;
        }
        if (j < LIMITE) c[j] = f;
        n++;
    }
    for (int i = 0; i < n && i < LIMITE; i++) {
        int f = c[i];
        wchar_t a[16], b[16], v[32]; swprintf(a, 16, L"%d", f); swprintf(b, 16, L"%d", G.ix->conteggi[f]);
        swprintf(v, 32, L"%.1f", G.ix->occ[(size_t)f * INDICE_TOP].v); virgola(v);
        const char *e = etichetta_di(G.strato, f); wchar_t *we = W(e ? e : "");
        lv_riga(G.sugg, i, f, 4, a, b, v, we); free(we);
    }
    wchar_t token[64] = L"";
    if (G.ix->n_token) swprintf(token, 64, L" · %lld token", (long long)G.ix->n_token);
    stato(TR(L"Strato %d · %d %ls%ls · %d feature attive su %d · %d selettive · %d mostrate", L"Layer %d · %d %ls%ls · %d of %d features active · %d selective · %d shown"),
          G.strato, G.ix->n_frasi, G.ix->n_frasi == 1 ? TR(L"testo", L"text") : TR(L"testi", L"texts"), token, vive, G.ix->d_sae, n, n < LIMITE ? n : LIMITE);
}
static void azione_mostra(int f) {
    riempi_esempi(&G.es4, G.esempi4, G.strato, f, 20);
    const char *e = etichetta_utente(G.strato, f);
    wchar_t *we = W(e ? e : ""); SetWindowTextW(G.etichetta, we); free(we);
}
static void azione_nomina(void) {
    int f = (int)numero(G.feat4, -1);
    carica_indice_se_serve(G.strato);
    if (!G.ix) { stato(TR(L"Costruisci l'indice per questo corpus e strato.", L"Build the index for this corpus and layer.")); return; }
    if (f < 0 || f >= G.ix->d_sae) { stato(TR(L"La feature va da 0 a %d.", L"Features go from 0 to %d."), G.ix->d_sae - 1); return; }
    char p[MAX_PATH]; percorso_nominatore(p, sizeof p);
    if (!G.nominatore && !esiste(p) && !G.prova) {
        wchar_t q[600];
        swprintf(q, 600, TR(L"Per proporre i nomi serve un piccolo modello che sa scrivere: Qwen3-4B-Instruct (%.1f GB, da Hugging Face). Si scarica una volta sola.\n\nScaricarlo?",
                            L"Suggesting names needs a small model that can write: Qwen3-4B-Instruct (%.1f GB, from Hugging Face). It is downloaded only once.\n\nDownload it?"), NOMI_BYTE / 1e9);
        virgola(q);
        if (MessageBoxW(G.win, q, TR(L"Proponi un nome", L"Suggest a name"), MB_OKCANCEL | MB_ICONQUESTION) != IDOK) return;
    }
    avvia(lav_nome, (void *)(intptr_t)f);
}

static void azione_salva(void) {
    int f = (int)numero(G.feat4, -1);
    if (f < 0) return;
    char k[128]; chiave_etichetta(G.modello_caricato >= 0 ? G.modello_caricato : G.modello, G.strato, f, k, sizeof k);
    char *t = testo_u8(G.etichetta);
    etichette_metti(&G.et, k, t); free(t);
    if (etichette_salva(&G.et, G.file_etichette)) stato(TR(L"Non riesco a salvare le etichette.", L"Could not save the labels."));
    else { wchar_t *w = W(G.file_etichette); stato(TR(L"Etichetta salvata in %ls", L"Label saved in %ls"), w); free(w); }
    aggiorna_etichette_tutte();
    if (G.an) riempi_lista1(0);
}

// Le prime due voci hanno un nome fisso. Per i testi importati il nome
// nella lista è il nome del file, senza l'estensione.
static void riempi_corpus(void) {
    HWND cb = G.cb_corpus;
    SendMessageW(cb, CB_RESETCONTENT, 0, 0);
    ComboBox_AddString(cb, TR(L"Frasi di esempio", L"Sample sentences"));
    ComboBox_AddString(cb, TR(L"Testo dal web", L"Text from the web"));
    int sel = !strcmp(G.corpus, "web") ? 1 : 0;
    char filtro[PERCORSO]; percorso_corpus("*", filtro);
    wchar_t *w = W(filtro);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(w, &fd); free(w);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
            wchar_t *ext = wcsrchr(fd.cFileName, L'.');
            if (!ext || _wcsicmp(ext, L".txt")) continue;
            *ext = 0;
            if (!*fd.cFileName || !_wcsicmp(fd.cFileName, L"web") || !_wcsicmp(fd.cFileName, L"web.fonti")) continue;
            int i = ComboBox_AddString(cb, fd.cFileName);
            char *id = U8(fd.cFileName);
            if (!strcmp(id, G.corpus)) sel = i;
            free(id);
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    ComboBox_AddString(cb, TR(L"Aggiungi i miei testi…", L"Add my own texts…"));
    ComboBox_SetCurSel(cb, sel);
}

static void aggiorna_esplora(void) {
    svuota_suggerimenti();
    esempi_libera(&G.es4); G.es4.titolo[0] = 0;
    InvalidateRect(G.esempi4, NULL, FALSE);
    if (!G.m || G.modello != G.modello_caricato) return;
    riempi_esempi(&G.es4, G.esempi4, G.strato, (int)numero(G.feat4, 0), INDICE_TOP);
    if (G.ix) azione_suggerisci();
    else stato(TR(L"Premi «Costruisci indice» per esplorare questo corpus allo strato %d.", L"Press «Build index» to explore this corpus at layer %d."), G.strato);
}

static void cambia_corpus(const char *id) {
    snprintf(G.corpus, sizeof G.corpus, "%s", id);
    indice_libera(G.ix); G.ix = NULL;
    riempi_corpus();
    if (G.an && G.m) riempi_esempi(&G.es1, G.esempi1, G.an->strato, G.feat_sel, 12);
    aggiorna_esplora();
    if (!G.m) stato(TR(L"Corpus pronto. Scegli un modello per costruire l'indice.", L"Corpus ready. Choose a model to build the index."));
}

static void scegli_corpus(void) {
    int i = ComboBox_GetCurSel(G.cb_corpus);
    if (i < 0) return;
    if (i == ComboBox_GetCount(G.cb_corpus) - 1) {
        riempi_corpus();
        OPENFILENAMEW of = {sizeof of};
        of.hwndOwner = G.win; of.nMaxFile = 65536;
        of.lpstrFile = calloc(of.nMaxFile, sizeof(wchar_t));
        of.lpstrTitle = TR(L"Scegli uno o più file per il nuovo corpus", L"Choose one or more files for the new corpus");
        of.lpstrFilter = TR(L"File di testo (*.txt)\0*.txt\0", L"Text files (*.txt)\0*.txt\0");
        of.Flags = OFN_EXPLORER | OFN_ALLOWMULTISELECT | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
        if (GetOpenFileNameW(&of)) {
            if (avvia(lav_importa, of.lpstrFile)) return;
        } else if (CommDlgExtendedError()) stato(TR(L"Impossibile aprire la selezione. Prova con meno file.", L"Could not open the selection. Try fewer files."));
        free(of.lpstrFile);
    } else if (i == 1) {
        char p[PERCORSO], fonti[PERCORSO];
        percorso_corpus("web", p); percorso_corpus("web.fonti", fonti);
        if (esiste(p) && esiste(fonti)) cambia_corpus("web");
        else { riempi_corpus(); avvia(lav_web, NULL); }
    } else if (!i) cambia_corpus("");
    else {
        wchar_t nome[MAX_PATH];
        ComboBox_GetLBText(G.cb_corpus, i, nome);
        char *id = U8(nome); cambia_corpus(id); free(id);
    }
}

static void libera_analisi(void) {
    if (!G.an) return;
    for (int i = 0; i < G.an->n; i++) free(G.an->pezzi[i]);
    free(G.an->pezzi); free(G.an->idx); free(G.an->val); free(G.an);
    G.an = NULL;
    riga_token=max_riga_token=n_scatole=0;
    G.tok_sel = G.tok_sopra = -1;
    n_scatole = 0;
}

static void azzera_risultati(void) {
    if (X.sorgente == CATALOGO) x_svuota(1);
    libera_analisi();
    free(G.righe1); G.righe1 = NULL; G.n_righe1 = 0; G.frase_intera = 0;
    esempi_libera(&G.es1); G.es1.titolo[0] = 0;
    InvalidateRect(G.calore, NULL, FALSE);
    InvalidateRect(G.esempi1, NULL, FALSE);
    ListView_DeleteAllItems(G.lista1);
    ListView_DeleteAllItems(G.lista2);
    SetWindowTextW(G.titolo1, TR(L"Feature più forti nella frase", L"Strongest features in the sentence"));
    SetWindowTextW(G.estendi, TR(L"Mostra tutte", L"Show all"));
    EnableWindow(G.estendi, FALSE);
    EnableWindow(G.quante, TRUE);
    pulisci_risultati_steering();
    SetWindowTextW(G.etichetta, L"");
    indice_libera(G.ix); G.ix = NULL;
    aggiorna_esplora();
}

static void cambia_modello(int mod) {
    if (mod < 0 || mod >= N_CAT) return;
    // Il lavoro corrente continua a usare il proprio modello e strato fino a WM_STATO.
    if (G.occupato) {
        int coda = G.modello_scelto && mod == G.modello ? -1 : mod;
        if (coda == G.modello_in_coda) return;
        G.modello_in_coda = coda;
        if (coda < 0) stato(TR(L"Cambio annullato. Continua il lavoro in corso.", L"Switch cancelled. The current job goes on."));
        else stato(TR(L"Al termine del lavoro passerò a %hs.", L"When the current job ends I'll switch to %hs."), CAT[mod].nome);
        aggiorna_tasti();
        return;
    }
    if (G.modello_scelto && mod == G.modello && G.modello_caricato == mod) return;
    int diverso = mod != G.modello;
    if (diverso) { G.strato = CAT[mod].strato_base; strato_in_coda = -1; }
    G.modello_scelto = 1;
    G.modello = mod;
    if (diverso) azzera_risultati();
    riempi_strati();
    wchar_t b[16]; swprintf(b, 16, L"%d", mod); ini_scrivi(L"modello", b);
    swprintf(b, 16, L"%d", G.strato); ini_scrivi(L"strato", b);
    char p[MAX_PATH];
    if (!percorso_modello(mod, p, sizeof p)) {
        stato(G.pagina == 4 ? TR(L"%hs non è sul PC. Premi «Scarica».", L"%hs is not on this PC. Press «Download».")
                            : TR(L"%hs non è sul PC. Premi «Scarica il modello».", L"%hs is not on this PC. Press «Download model»."), CAT[mod].nome);
    } else if (G.m && G.modello_caricato == mod) {
        stato(TR(L"%hs pronto.", L"%hs ready."), CAT[mod].nome);
    } else if (avvia(lav_carica, (void *)(intptr_t)mod)) return;
    sincronizza_dispositivi();
    aggiorna_etichette_tutte();
    aggiorna_tasti();
}

// ------------------------------------------------------------------ prova automatica
// Sonda.exe --prova N --foto file.bmp [--modello M] [--strato S] [--testo T] [--feature F] [--forza X]: la finestra sta fuori dallo schermo,
// fa l'azione della scheda N, si fotografa e si chiude. Serve per controllarla senza disturbare.
static void scatta_foto(void) {
    RECT rc; GetWindowRect(G.win, &rc);
    int w = rc.right - rc.left, hh = rc.bottom - rc.top;
    HDC dc0 = GetDC(G.win), dc = CreateCompatibleDC(dc0);
    HBITMAP bm = CreateCompatibleBitmap(dc0, w, hh);
    SelectObject(dc, bm);
    PrintWindow(G.win, dc, 2 /* PW_RENDERFULLCONTENT */);
    BITMAPINFOHEADER bi = {sizeof bi, w, -hh, 1, 24, BI_RGB};
    int riga = (w * 3 + 3) & ~3;
    char *px_ = malloc((size_t)riga * hh);
    GetDIBits(dc, bm, 0, hh, px_, (BITMAPINFO *)&bi, DIB_RGB_COLORS);
    FILE *f = _wfopen(G.foto, L"wb");
    if (f) {
        BITMAPFILEHEADER fh = {0x4D42, (DWORD)(sizeof fh + sizeof bi + (size_t)riga * hh), 0, 0, sizeof fh + sizeof bi};
        fwrite(&fh, sizeof fh, 1, f); fwrite(&bi, sizeof bi, 1, f); fwrite(px_, 1, (size_t)riga * hh, f); fclose(f);
    }
    free(px_); DeleteObject(bm); DeleteDC(dc); ReleaseDC(G.win, dc0);
    // anche il testo, perche' la foto di una finestra fuori schermo a volte non ridisegna un riquadro
    wchar_t nome[MAX_PATH + 8]; swprintf(nome, MAX_PATH + 8, L"%ls.txt", G.foto);
    FILE *t = _wfopen(nome, L"wb");
    if (t) {
        if (G.prova == 9) {
            char *u = testo_u8(X.info); fprintf(t, "%s\n", u); free(u);
            for (int j = 0, k = 0; j < X.nr && k < 20; j++) {
                if (!x_token_valido(j)) continue;
                k++;
                Candidato c = X.c[X.righe[j]]; u = U8(X.voc.v[c.id].titolo);
                fprintf(t, "%d\t%s\t%.9g\n", c.id, u, c.peso / X.dist.somma); free(u);
            }
        }
        HWND campi[] = {G.stato, G.info3, G.orig, G.mod, G.cb_corpus, lbl_sugg};
        for (int i = 0; i < (G.prova == 4 ? 6 : 4); i++) { char *u = testo_u8(campi[i]); fprintf(t, "%s\n---\n", u); free(u); }
        if (G.prova == 4) {
            char *u = U8(G.es4.titolo); fprintf(t, "%s\n", u); free(u);
        }
        char *titolo = testo_u8(G.win); fprintf(t, "%s\n", titolo); free(titolo);
        char *dispositivi = testo_u8(G.tab); fprintf(t, "%s\n", dispositivi); free(dispositivi);
        fclose(t);
    }
}
static void azione_analizza(void); static void azione_confronta(void); static void azione_genera(void);
static void azione_mostra(int f); static void azione_suggerisci(void); static void avvia_download_modello(void); static void scarica_se_manca(void); static void prova_fine(void);
static void prova_feature(void) {
    if (G.prova_feature) azione_mostra((int)numero(G.feat4, 0));
    else if (ListView_GetItemCount(G.sugg) > 0)
        ListView_SetItemState(G.sugg, 0, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
}
static void prova_avvia(void) {
    if (G.prova == 9) {
        mostra_pagina(4);
        if (G.prova_testo) SetWindowTextW(X.prompt, G.prova_testo);
        if (G.prova_cerca) SetWindowTextW(X.cerca, G.prova_cerca);
        if (!x_avvia()) prova_fine();
        return;
    }
    int p = G.prova - 1;
    if (p == 4) { avvia_download_modello(); return; }
    if (p == 5) { scarica_se_manca(); if (!G.scaricando) prova_fine(); return; }   // come scegliere lo strato dal menu
    if (p == 6) { mostra_pagina(3); prova_feature(); azione_nomina(); return; }   // "Proponi un nome": scrive il nome in --foto
    mostra_pagina(p);
    if (p == 0) azione_analizza();
    else if (p == 1) azione_confronta();
    else if (p == 2) azione_genera();
    else {
        char pi[PERCORSO]; percorso_indice(G.modello_caricato, G.strato, pi, sizeof pi);
        if (!esiste(pi)) { avvia(lav_indice, (void *)(intptr_t)G.strato); return; }
        azione_suggerisci();
        prova_feature();
        SetTimer(G.win, 1, 800, NULL);
    }
}
static void prova_fine(void) { if (G.prova) SetTimer(G.win, 1, 600, NULL); }

// ------------------------------------------------------------------ messaggi
static void cambia_lingua(void) {
    if (G.occupato || G.scaricando) {
        stato(TR(L"Aspetta che finisca il lavoro in corso, poi cambia lingua.", L"Wait for the current job to finish, then switch language."));
        return;
    }
    if(MessageBoxW(G.win,TR(L"Riavviare Sonda in inglese? Il testo e i rami della sessione saranno persi.",
        L"Restart Sonda in Italian? Session text and branches will be lost."),
        TR(L"Lingua",L"Language"),MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)!=IDYES) return;
    ini_scrivi(L"lingua", pt_inglese ? L"it" : L"en");
    wchar_t exe[MAX_PATH]; GetModuleFileNameW(NULL, exe, MAX_PATH);
    STARTUPINFOW si = {sizeof si}; PROCESS_INFORMATION pi;
    wchar_t cmd[MAX_PATH+96];
    swprintf(cmd,MAX_PATH+96,L"\"%ls\" %ls",exe,G.pagina==2?x_remoto()?L"--steering --pod":L"--steering":G.pagina!=4?L"":x_remoto()?L"--mistral":L"--token-explorer");
    if (CreateProcessW(exe, cmd, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        DestroyWindow(G.win);
    }
}

static LRESULT CALLBACK proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_CREATE: G.win = h; return 0;
    case WM_SIZE: disponi(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc=BeginPaint(h,&ps);
        RECT rc; GetClientRect(h,&rc);
        if (V.pronto) ui_sfondo(dc,rc);
        else pieno(dc,rc,TELA);
        EndPaint(h,&ps); return 0;
    }
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mi=(MINMAXINFO *)lp;
        mi->ptMinTrackSize.x=1100; mi->ptMinTrackSize.y=625;
        return 0;
    }
    case WM_DPICHANGED: {
        V.dpi=HIWORD(wp)/96.;
        RECT *r=(RECT*)lp;
        SetWindowPos(h,NULL,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);
        disponi(); return 0;
    }
    case WM_CTLCOLOREDIT: case WM_CTLCOLORSTATIC: {
        HWND c=(HWND)lp; HDC dc=(HDC)wp;
        wchar_t cls[64]; GetClassNameW(c,cls,64);
        int edit=!lstrcmpiW(cls,L"Edit");
        COLORREF fond=edit?CAMPO:c==G.stato?TELA:CARTA;
        COLORREF fg=INCHIOSTRO;
        if(c==G.stato||c==G.info3||c==G.guida_st||c==X.guida||c==lbl_strato||c==lbl_modello) fg=SECONDARIO;
        if(c==lbl_a||c==lbl_orig||c==X.valore[MIN_A]) fg=INDACO;
        if(c==X.live||c==lbl_b||c==lbl_mod||c==X.valore[MIN_B]) fg=MENTA;
        SetTextColor(dc,fg); SetBkColor(dc,fond);
        return (LRESULT)(edit?V.campo:c==G.stato?V.fondo:GetStockObject(WHITE_BRUSH));
    }
    case WM_DRAWITEM:
        if (((DRAWITEMSTRUCT *)lp)->CtlType == ODT_COMBOBOX) { ui_voce((DRAWITEMSTRUCT *)lp); return TRUE; }
        break;
    case WM_HSCROLL:
        if (G.pagina == 4 && lp) {
            for(int i=0;i<N_SLIDER;i++) if((HWND)lp==X.slider[i]) {
                x_da_cursore(i); x_calcola(); break;
            }
        }
        return 0;
    case WM_NOTIFY: {
        NMHDR *n = (NMHDR *)lp;
        if (n->idFrom == XT_LISTA) return x_lista(n);
        if (n->code==NM_CUSTOMDRAW && (n->hwndFrom==G.lista1 || n->hwndFrom==G.lista2 ||
            n->hwndFrom==G.sugg || n->hwndFrom==G.tutte)) {
            NMLVCUSTOMDRAW *cd=(NMLVCUSTOMDRAW*)lp;
            if(cd->nmcd.dwDrawStage==CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
            if(cd->nmcd.dwDrawStage==CDDS_ITEMPREPAINT) { riga_scelta(cd); return CDRF_NOTIFYSUBITEMDRAW; }
            if(cd->nmcd.dwDrawStage==(CDDS_ITEMPREPAINT|CDDS_SUBITEM)) {
                cd->clrTextBk=(cd->nmcd.dwItemSpec%2)?CAMPO:CARTA;
                cd->clrText=cd->iSubItem?INCHIOSTRO:INDACO;
                if(n->hwndFrom==G.lista2 && (cd->iSubItem==3 || cd->iSubItem==4)) {
                    cd->clrText=cd->iSubItem==3?INDACO:MENTA;
                    cd->clrTextBk=cd->iSubItem==3?LILLA:ACQUA;
                }
                if(riga_scelta(cd)) cd->clrTextBk=SCELTA;
            }
            return CDRF_DODEFAULT;
        }
        if (n->idFrom == XT_ALBERO && (n->code == NM_DBLCLK || n->code == NM_RETURN)) {
            TVITEMW item = {.mask = TVIF_PARAM, .hItem = TreeView_GetSelection(X.albero)};
            if (item.hItem && TreeView_GetItem(X.albero, &item)) x_vai_nodo((int)item.lParam);
            return TRUE;
        }
        if (n->code == LVN_ITEMCHANGED) {
            NMLISTVIEW *l = (NMLISTVIEW *)lp;
            if (!(l->uNewState & LVIS_SELECTED) || (l->uOldState & LVIS_SELECTED)) return 0;
            int f = (int)l->lParam;
            if (n->idFrom == ID_LISTA1) scegli_feature(f);
            if (n->idFrom == ID_LISTA2) { scegli_feature(f); }
            if (n->idFrom == ID_SUGG) { scegli_feature(f); azione_mostra(f); }
            if (n->idFrom == ID_TUTTE) {
                int fe = LOWORD(l->lParam), st = HIWORD(l->lParam);
                if (st != G.strato && st < CAT[G.modello].strati) {
                    G.strato = st; SendMessageW(G.cb_strato, CB_SETCURSEL, st, 0);
                    sincronizza_dispositivi(); aggiorna_esplora();
                }
                scegli_feature(fe); azione_mostra(fe);
            }
            return 0;
        }
        return 0;
    }
    case WM_COMMAND: {
        int id = LOWORD(wp), cod = HIWORD(wp);
        if(id>=XT_NUMERO && id<XT_NUMERO+N_SLIDER) { x_numero(id-XT_NUMERO,cod); return 0; }
        if(id==ID_IMPOSTAZIONI && cod==BN_CLICKED) { ui_impostazioni(); return 0; }
        if (id >= XT_PROMPT && id < XT_ULTIMO) { x_comando(id, cod); return 0; }
        if (id == ID_QUANTE && cod == EN_KILLFOCUS && !GetDlgItemInt(h, ID_QUANTE, NULL, FALSE)) {
            SetWindowTextW(G.quante, L"50");
            return 0;
        }
        if (id == ID_CERCA1 && cod == EN_CHANGE) { if (G.an) riempi_lista1(0); return 0; }
        if (id == ID_QUANTE && cod == EN_CHANGE && G.an && G.tok_sel < 0 && !G.frase_intera) {
            riempi_lista1(1);
            return 0;
        }
        if (id == ID_CORPUS && cod == CBN_SELCHANGE) { scegli_corpus(); return 0; }
        if (id == ID_MODELLO && (cod == CBN_SELENDOK ||
            (cod == CBN_SELCHANGE && !ComboBox_GetDroppedState(G.cb_modello)))) {
            cambia_modello(ComboBox_GetCurSel(G.cb_modello));
            return 0;
        }
        if (id == ID_STRATO && cod == CBN_SELCHANGE) {
            G.strato = (int)SendMessageW(G.cb_strato, CB_GETCURSEL, 0, 0);
            sincronizza_dispositivi();
            wchar_t b[16]; swprintf(b, 16, L"%d", G.strato); ini_scrivi(L"strato", b);
            SetWindowTextW(G.etichetta, L"");
            if (G.pagina == 3) aggiorna_esplora();
            else { svuota_suggerimenti(); G.es4.titolo[0] = 0; }
            scarica_se_manca();
            return 0;
        }
        switch (id) {
        case ID_SCARICA_MODELLO: {
            char p[MAX_PATH];
            if (percorso_modello(G.modello, p, sizeof p)) cambia_modello(G.modello);
            else avvia_download_modello();
            return 0;
        }
        case ID_SCARICA_TUTTI: {
            const Voce *v = &CAT[G.modello];
            int mancano = 0; for (int s = 0; s < v->strati; s++) { char p[MAX_PATH]; int ok; percorso_sae(G.modello, s, p, sizeof p, &ok); mancano += !ok; }
            if (!mancano) { stato(TR(L"Tutti gli strati di %hs sono già scaricati.", L"All layers of %hs are already downloaded."), v->nome); return 0; }
            wchar_t q[400]; swprintf(q, 400, TR(L"Scaricare lo SAE di %d strati di %hs? Sono circa %.1f GB (il modello non serve riscaricarlo).", L"Download the SAE for %d layers of %hs? About %.1f GB (the model itself is not downloaded again)."), mancano, v->nome, mancano * v->gb_strato);
            virgola(q);
            if (MessageBoxW(h, q, TR(L"Scarica tutti", L"Download all"), MB_OKCANCEL | MB_ICONQUESTION) == IDOK) avvia_download(1);
            return 0;
        }
        case ID_ANNULLA: G.ferma_download = 1; return 0;
        case ID_LINGUA: cambia_lingua(); return 0;
        case ID_FERMA:
            G.ferma_lavoro = 1;
            if (pod_in_collegamento) InterlockedExchange(&X.ds.annulla, 1);
            EnableWindow(G.ferma, FALSE);
            stato(TR(L"Interruzione in corso…", L"Stopping…"));
            return 0;
        case ID_ANALIZZA: azione_analizza(); return 0;
        case ID_CONFRONTA: azione_confronta(); return 0;
        case ID_GENERA: azione_genera(); return 0;
        case ID_PULISCI_ST:
            if (cod == BN_CLICKED && !G.occupato) {
                SetFocus(G.prompt);
                pulisci_risultati_steering();
                stato(TR(L"Risultati cancellati.", L"Results cleared."));
            }
            return 0;
        case ID_INDICE: {
            if (!avvia(lav_indice, (void *)(intptr_t)G.strato)) return 0;
            return 0;
        }
        case ID_SUGGERISCI: azione_suggerisci(); return 0;
        case ID_MOSTRA: { int f = (int)numero(G.feat4, 0); G.feat_sel = f; azione_mostra(f); return 0; }
        case ID_SALVA: azione_salva(); return 0;
        case ID_NOMINA: azione_nomina(); return 0;
        case ID_OPZIONI_ST:
            if (cod == BN_CLICKED) { G.opzioni_st = !G.opzioni_st; opzioni_steering(0); }
            return 0;
        case ID_DA_GRUPPI: case ID_DA_FEATURE:
            if (cod == BN_CLICKED) { scegli_direzione(id == ID_DA_FEATURE); opzioni_steering(1); }
            return 0;
        case ID_AGGIUNGI_ST: case ID_ATTENUA_ST:
            if (cod == BN_CLICKED) opzioni_steering(1);
            return 0;
        case ID_TIPO_ST:
            if (cod == CBN_SELCHANGE) opzioni_steering(1);
            return 0;
        case ID_MODO_AB:
            if (cod == BN_CLICKED) opzioni_steering(0);
            return 0;
        case ID_FORZA:
            if (cod == EN_CHANGE) { guida_steering(); if (G.pagina == 2) disponi(); }
            return 0;
        case ID_DURATA:
            if (cod == EN_CHANGE) guida_steering();
            // fuori dai limiti: uscendo dalla casella si vede il valore usato davvero
            if (cod == EN_KILLFOCUS) {
                wchar_t d[8]; swprintf(d, 8, L"%d", durata_steering());
                SetWindowTextW(G.durata, d);
            }
            return 0;
        case ID_ESTENDI:
            if (G.tok_sel >= 0) G.tok_sel = -1;
            else G.frase_intera = !G.frase_intera;
            riempi_lista1(1);
            return 0;
        case ID_CALORE: {
            int t = (int)lp;
            if (!G.an || t < 1 || t >= G.an->n) return 0;
            G.tok_sel = G.tok_sel == t ? -1 : t;
            riempi_lista1(1);
            return 0;
        }
        }
        return 0;
    }
    case WM_SAE_CALCOLO:
        if ((int)lp == G.strato) {
            G.disp_sae = (Dispositivo)wp;
            aggiorna_dispositivi();
        }
        return 0;
    case WM_STATO:
        if (wp == 1) {
            lavoro_attivo = NULL;
            InterlockedExchange(&G.occupato, 0);
            if (X.job) { x_finito(); if (G.occupato) return 0; }
            if (G.modello_in_coda >= 0) {
                int prossimo = G.modello_in_coda;
                G.modello_in_coda = -1;
                if (!G.modello_scelto || prossimo != G.modello || G.modello_caricato != prossimo) {
                    cambia_modello(prossimo);
                    return 0;
                }
            }
            sincronizza_dispositivi();
            aggiorna_tasti();
            if (G.prova_in_coda) { G.prova_in_coda = 0; prova_avvia(); }
            else if (X.caricato) x_prevedi();
            X.caricato = 0;
            return 0;
        }
        SetWindowTextW(G.stato, (wchar_t *)lp); free((void *)lp);
        return 0;
    case WM_ERRORE:
        SetWindowTextW(G.stato, (wchar_t *)lp); free((void *)lp);
        MessageBeep(MB_ICONWARNING);
        prova_fine();
        return 0;
    case WM_NOMI_FINE:
        if (lp) { SetWindowTextW(G.stato, (wchar_t *)lp); free((void *)lp); return 0; }
        prepara_nomi();
        if (G.nomi_mod >= 0) {
            int k = 0; for (int i = 0; i < G.nomi.n; i++) k += G.nomi.nome[i] != NULL;
            stato(TR(L"Nomi di Neuronpedia pronti: %d feature dello strato %d hanno un nome (segnato [NP]).", L"Neuronpedia names ready: %d features of layer %d have a name (marked [NP])."), k, CAT[G.nomi_mod].np_strato);
            if (G.an) riempi_lista1(0);                   // la tabella di "Cosa si accende" prende i nomi
            if (G.pagina == 3 && !G.occupato) aggiorna_esplora();
        }
        return 0;
    case WM_FINE_CARICA:
        barra_carica_finisce(lp >= 0);
        if (G.prova == 8) { DestroyWindow(h); return 0; }
        if (lp >= 0) prepara_nomi();
        X.caricato = lp >= 0;
        aggiorna_tasti(); aggiorna_etichette_tutte();
        if (G.prova && (lp >= 0 || G.prova == 5)) G.prova_in_coda = 1;
        if (!G.prova && G.pagina == 3 && lp >= 0) aggiorna_esplora();
        return 0;
    case WM_TIMER:
        if (wp == TIMER_X) { x_timer(); return 0; }
        if (wp == 1 && G.scaricando_nomi) return 0;   // prova: la foto aspetta i nomi di Neuronpedia
        if (wp == 1) { KillTimer(h, 1); scatta_foto(); DestroyWindow(h); }
        return 0;
    case WM_FINE_ANALISI: {
        Analisi *an = (Analisi *)lp;
        libera_analisi();
        G.an = an; G.tok_sel = -1; G.feat_sel = -1;
        riepilogo_frase(an);
        riempi_lista1(1);
        wchar_t a[32], b[32], c[32];
        swprintf(a, 32, L"%.2f", an->s_modello); virgola(a); swprintf(b, 32, L"%.2f", an->s_sae); virgola(b);
        swprintf(c, 32, L"%.1f%%", an->materia_oscura * 100); virgola(c);
        stato(TR(L"%d token · modello %ls s · SAE %ls s · materia oscura (varianza che lo SAE non spiega) %ls", L"%d tokens · model %ls s · SAE %ls s · dark matter (variance the SAE does not explain) %ls"), an->n, a, b, c);
        prova_fine();
        return 0;
    }
    case WM_FINE_CONFRONTO: {
        Confronto *c = (Confronto *)lp;
        SendMessageW(G.lista2, LVM_DELETEALLITEMS, 0, 0);
        for (int i = 0; i < c->n; i++) {
            RigaC *r = &c->r[i];
            wchar_t a[16], d[32], x[32], y[32];
            swprintf(a, 16, L"%d", r->f); swprintf(d, 32, L"%.3f", r->diff); swprintf(x, 32, L"%.3f", r->ma); swprintf(y, 32, L"%.3f", r->mb);
            virgola(d); virgola(x); virgola(y);
            const char *e = etichetta_di(c->strato, r->f); wchar_t *we = W(e ? e : "");
            lv_riga(G.lista2, i, r->f, 6, a, r->lato ? TR(L"più in B", L"more in B") : TR(L"più in A", L"more in A"), d, x, y, we); free(we);
        }
        if (CAT[G.modello_caricato].chat_qwen3)
            stato(TR(L"Strato %d · Ultima posizione prima della risposta · SAE del modello Base.",
                     L"Layer %d · Last position before the reply · Base model SAE."), c->strato);
        else stato(TR(L"Confronto fatto allo strato %d: in alto le feature più accese in A, sotto quelle più accese in B.", L"Comparison done at layer %d: on top the features that fire more in A, below those that fire more in B."), c->strato);
        free(c->r); free(c);
        prova_fine();
        return 0;
    }
    case WM_PEZZO: {
        HWND e = wp ? G.mod : G.orig;
        wchar_t *t = (wchar_t *)lp;
        // l'EDIT vuole \r\n per andare a capo
        size_t n = wcslen(t); wchar_t *u = malloc(sizeof(wchar_t) * (2 * n + 1)), *q = u;
        for (size_t i = 0; i < n; i++) { if (t[i] == L'\n') *q++ = L'\r'; *q++ = t[i]; }
        *q = 0;
        int l = GetWindowTextLengthW(e);
        SendMessageW(e, EM_SETSEL, l, l); SendMessageW(e, EM_REPLACESEL, FALSE, (LPARAM)u);
        free(u); free(t);
        return 0;
    }
    case WM_POD: pod_messaggio((int)wp, lp); return 0;
    case WM_FINE_GENERA:
        SetWindowTextW(G.info3, (wchar_t *)lp); free((void *)lp);
        stato(G.ferma_lavoro ? TR(L"Generazione fermata.", L"Generation stopped.") :
              G.ultimo_spegni ? TR(L"Fatto: a sinistra il modello com'è, a destra con la feature spenta.", L"Done: on the left the model as it is, on the right with the feature switched off.")
                              : TR(L"Fatto: a sinistra il modello com'è, a destra con lo steering.", L"Done: on the left the model as it is, on the right with steering."));
        prova_fine();
        return 0;
    case WM_NOME: {
        char *pacco = (char *)lp; int f = atoi(pacco); char *nome = strchr(pacco, '\t') + 1;
        if (f == (int)numero(G.feat4, -1)) {
            wchar_t *w = W(nome); SetWindowTextW(G.etichetta, w); free(w);
            stato(TR(L"Nome proposto dal modello: controllalo, correggilo se serve e premi «Salva etichetta».",
                     L"Name suggested by the model: check it, fix it if needed and press «Save label»."));
        }
        if (G.prova == 7) { FILE *t = _wfopen(G.foto, L"wb"); if (t) { fprintf(t, "%d\t%s\n", f, nome); fclose(t); } }
        free(pacco);
        if (G.prova == 7) PostMessageW(G.win, WM_CLOSE, 0, 0);
        return 0;
    }
    case WM_CORPUS:
        cambia_corpus((char *)lp); free((void *)lp); return 0;
    case WM_FINE_INDICE: {
        Indice *ix = (Indice *)lp;
        indice_libera(G.ix); G.ix = ix; G.ix_modello = G.modello_caricato; G.ix_strato = (int)wp;
        if (G.an && G.an->strato == G.strato) riempi_esempi(&G.es1, G.esempi1, G.strato, G.feat_sel, 12);
        aggiorna_esplora();
        if (G.prova) prova_feature();
        prova_fine();
        return 0;
    }
    case WM_DL_PROGRESSO:
        SendMessageW(G.barra, PBM_SETPOS, wp, 0);
        SetWindowTextW(G.stato, (wchar_t *)lp); free((void *)lp);
        return 0;
    case WM_DL_FINE:
        if (wp == 1) { riempi_strati(); return 0; }   // uno strato in piu' e' pronto
        if (wp == 3) {                                 // modello pronto: se e' quello scelto, si carica
            riempi_modelli();
            if (G.prova == 5) { G.prova = 1; }         // prova: poi analizza col modello appena scaricato
            if ((int)lp == G.modello && G.modello_in_coda < 0) {
                if (G.occupato) G.modello_in_coda = G.modello;
                else avvia(lav_carica, (void *)(intptr_t)G.modello);
            }
            return 0;
        }
        riempi_strati(); aggiorna_tasti();
        SetWindowTextW(G.stato, (wchar_t *)lp); free((void *)lp);
        if ((G.prova == 5 && wp != 2) || G.prova == 6) prova_fine();
        if (strato_in_coda >= 0 && !G.ferma_download && strato_in_coda == G.strato) scarica_se_manca();
        return 0;
    case WM_CLOSE:
        if (!X.busy && !G.occupato) { ds_chiudi(&X.ds); motore_chiudi(X.extra); X.extra = NULL; }
        G.ferma_download = 1; G.ferma_lavoro = 1;
        DestroyWindow(h);
        return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

int WINAPI wWinMain(HINSTANCE ist, HINSTANCE prec, PWSTR cmd, int mostra) {
    (void)prec; (void)cmd;
    G.ist = ist; G.modello_caricato = -1; G.nomi_mod = -1; G.sae_strato = -1; G.tok_sel = -1; G.tok_sopra = -1; G.ix_strato = -1;
    InitializeCriticalSection(&G.cs_m);
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    INITCOMMONCONTROLSEX ic = {sizeof ic, ICC_TREEVIEW_CLASSES | ICC_BAR_CLASSES | ICC_TAB_CLASSES | ICC_LISTVIEW_CLASSES | ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&ic);
    int argc; wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    for (int i = 1; i + 1 < argc; i++)
        if (!wcscmp(argv[i], L"--lingua")) { G.lingua_forzata = 1; pt_inglese = !wcscmp(argv[i + 1], L"en"); }
    configura();
    wchar_t file_ssh[MAX_PATH];
    ssh_predefiniti(&profili_ssh);
    if(ssh_file(file_ssh))ssh_carica(&profili_ssh,file_ssh);
    int carica_subito = 0, apri_token = 0, apri_mistral = 0, apri_steering = 0;
    int prova_w = 0, prova_h = 0, attenua = 0, pod = 0;
    const wchar_t *limite_token = NULL, *decadimento = NULL, *strati = NULL, *inizio = NULL, *gruppi[2] = {NULL,NULL};
    for (int i = 1; i < argc; i++)
        if (!wcscmp(argv[i], L"--token-explorer")) apri_token = 1;
        else if (!wcscmp(argv[i], L"--steering")) apri_steering = 1;
        else if (!wcscmp(argv[i], L"--attenua")) attenua = 1;
        else if (!wcscmp(argv[i], L"--classico")) G.classico = 1;
        else if (!wcscmp(argv[i], L"--pod")) pod = apri_steering = 1;
        else if (!wcscmp(argv[i], L"--mistral")) apri_mistral = apri_token = 1;
    for (int i = 1; i + 1 < argc; i++) {
        if (!wcscmp(argv[i], L"--prova")) G.prova = _wtoi(argv[++i]);
        else if (!wcscmp(argv[i], L"--dimensioni")) {
            int w=0, h=0;
            if(swscanf(argv[++i],L"%dx%d",&w,&h)==2 && w>=1100 && w<=5120 && h>=625 && h<=2880) {prova_w=w;prova_h=h;}
        }
        else if (!wcscmp(argv[i], L"--foto")) wcsncpy(G.foto, argv[++i], MAX_PATH - 1);
        else if (!wcscmp(argv[i], L"--modello")) { carica_subito = 1; G.modello = _wtoi(argv[++i]); if (G.modello < 0 || G.modello >= N_CAT) G.modello = 0; }
        else if (!wcscmp(argv[i], L"--strato")) G.strato = _wtoi(argv[++i]);
        else if (!wcscmp(argv[i], L"--corpus")) {
            const wchar_t *nome = argv[++i];
            if (wcspbrk(nome, L"\\/:*?\"<>|") || wcslen(nome) > 250) return 2;
            char *u = U8(nome);
            if (strcmp(u, "esempi")) snprintf(G.corpus, sizeof G.corpus, "%s", u);
            free(u);
        }
        else if (!wcscmp(argv[i], L"--lingua")) i++;
        else if (!wcscmp(argv[i], L"--spegni")) { G.prova_spegni = 1; i++; }
        else if (!wcscmp(argv[i], L"--testo")) { G.prova_testo = argv[++i]; }
        else if (!wcscmp(argv[i], L"--cerca")) { G.prova_cerca = argv[++i]; }
        else if (!wcscmp(argv[i], L"--feature")) { G.prova_feature = argv[++i]; }
        else if (!wcscmp(argv[i], L"--gruppo-a")) gruppi[0] = argv[++i];
        else if (!wcscmp(argv[i], L"--gruppo-b")) gruppi[1] = argv[++i];
        else if (!wcscmp(argv[i], L"--token-generati")) limite_token = argv[++i];
        else if (!wcscmp(argv[i], L"--decadimento")) decadimento = argv[++i];
        else if (!wcscmp(argv[i], L"--strati")) strati = argv[++i];
        else if (!wcscmp(argv[i], L"--inizio")) inizio = argv[++i];
        else if (!wcscmp(argv[i], L"--forza")) { G.prova_forza = argv[++i]; }
        else if (!wcscmp(argv[i], L"--modelli")) { char *u = U8(argv[++i]); snprintf(G.dir_modelli, MAX_PATH, "%s", u); free(u); }
    }
    if (G.strato < 0 || G.strato >= CAT[G.modello].strati) G.strato = CAT[G.modello].strato_base;

    if (G.prova && !apri_mistral && !pod) carica_subito = 1;
    if (carica_subito) G.modello_scelto = 1;
    WNDCLASSEXW wc = {sizeof wc};
    wc.lpfnWndProc = proc; wc.hInstance = ist; wc.lpszClassName = L"Sonda";
    wc.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW); wc.hbrBackground = NULL;
    wc.hIcon = LoadIconW(ist, MAKEINTRESOURCEW(1)); wc.hIconSm = wc.hIcon;
    RegisterClassExW(&wc);
    WNDCLASSEXW w2 = {sizeof w2};
    w2.lpfnWndProc = proc_calore; w2.hInstance = ist; w2.lpszClassName = L"SondaCalore"; w2.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_HAND);
    RegisterClassExW(&w2);
    w2.lpfnWndProc = proc_esempi; w2.lpszClassName = L"SondaEsempi"; w2.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    RegisterClassExW(&w2);
    w2.lpfnWndProc = proc_schede; w2.lpszClassName = L"SondaSchede"; w2.hCursor = NULL;
    RegisterClassExW(&w2);
    w2.lpfnWndProc = proc_carica; w2.lpszClassName = L"SondaCarica"; w2.hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW);
    RegisterClassExW(&w2);

    HDC dc = GetDC(NULL); G.S = GetDeviceCaps(dc, LOGPIXELSX) / 96.0; ReleaseDC(NULL, dc);
    HWND h = CreateWindowExW(G.prova ? WS_EX_TOOLWINDOW : 0, L"Sonda", TR(L"Sonda · dentro i modelli Qwen", L"Sonda · inside Qwen models"), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                             G.prova ? -6000 : CW_USEDEFAULT, G.prova ? 0 : CW_USEDEFAULT, px(1320), px(820), NULL, NULL, ist, NULL);
    V.dpi=G.S=GetDpiForWindow(h)/96.;
    crea_controlli();
    ui_crea(); V.pronto=1;
    disponi();
    aggiorna_dispositivi();
    riempi_modelli(); riempi_strati(); riempi_corpus();
    if (apri_mistral) {
        x_usa_remoto(1);
        SetWindowTextW(X.prompt,TR(L"Dimmi ciò che sai su Salvatore Sanfilippo",L"Tell me what you know about Salvatore Sanfilippo"));
        SetWindowTextW(X.risposta,L"Salvatore Sanfilippo (1");
    }
    // L'ultimo modello usato in Token Explorer, se non era del catalogo e c'è ancora.
    if (!apri_mistral && !pod && !carica_subito) {
        char gguf[MAX_PATH]; ini_leggi(L"gguf", "", gguf, sizeof gguf);
        for (int i = 0; i < X.n_voci; i++) if (X.voci[i].mod < 0 && !_stricmp(X.voci[i].file, gguf)) { x_apri_file(gguf); break; }
    }
    mostra_pagina(apri_token ? 4 : apri_steering ? 2 : 0);
    disponi();
    if (G.prova && prova_w && prova_h)
        SetWindowPos(h,NULL,0,0,prova_w,prova_h,SWP_NOMOVE|SWP_NOZORDER);
    if (G.prova_cerca) SetWindowTextW(G.cerca1, G.prova_cerca);
    if (G.prova_testo) { SetWindowTextW(G.testo, G.prova_testo); SetWindowTextW(G.prompt, G.prova_testo); }
    else if (G.prova) SetWindowTextW(G.testo, TR(L"Oggi al mercato il tonno rosso costava 38 euro al chilo, una follia.", L"Today at the market bluefin tuna cost 38 euros a kilo, crazy."));
    // Coppie di esempio facoltative per un collegamento riproducibile, una frase per riga.
    for (int j = 0; j < 2; j++) if (gruppi[j]) {
        size_t n = wcslen(gruppi[j]);
        wchar_t *testo = malloc((2*n+1)*sizeof *testo);
        if (!testo) return 1;
        size_t k = 0;
        for (size_t i = 0; i < n; i++) {
            if (gruppi[j][i] == L'|') { testo[k++] = L'\r'; testo[k++] = L'\n'; }
            else testo[k++] = gruppi[j][i];
        }
        testo[k] = 0; SetWindowTextW(j ? G.gruppo_b : G.gruppo_a, testo); free(testo);
    }
    if (gruppi[0] && gruppi[1] && !G.prova_spegni)
        SendMessageW(G.modo_ab, BM_SETCHECK, BST_CHECKED, 0);
    if (G.prova_spegni) SendMessageW(G.tipo_st, CB_SETCURSEL, ST_SPEGNI, 0);
    // Lo steering di prima (una feature, un solo strato) si apre solo chiedendolo per nome.
    if (G.classico) SendMessageW(G.tipo_st, CB_SETCURSEL, ST_INIZIALE, 0);
    else if (!G.prova_spegni) scegli_direzione(G.prova_feature != NULL);
    if (pod) x_usa_remoto(1);
    if (attenua) CheckRadioButton(G.win, ID_AGGIUNGI_ST, ID_ATTENUA_ST, ID_ATTENUA_ST);
    opzioni_steering(1);
    if (limite_token) SetWindowTextW(G.ntok, limite_token);
    if (decadimento) SetWindowTextW(G.durata, decadimento);
    if (inizio) SetWindowTextW(G.inizio, inizio);
    int da, fino;
    if (strati && swscanf(strati, L"%d-%d", &da, &fino) == 2) {
        wchar_t n[16]; swprintf(n, 16, L"%d", da); SetWindowTextW(G.strato_da, n);
        swprintf(n, 16, L"%d", fino); SetWindowTextW(G.strato_a, n);
        G.strati_fascia = CAT[G.modello].strati;
    }
    if (G.modello == 0 && G.strato == 14 && !G.prova_feature) SetWindowTextW(G.feat3, L"25536");
    if (G.prova_feature) { SetWindowTextW(G.feat3, G.prova_feature); SetWindowTextW(G.feat4, G.prova_feature); }
    if (G.prova_forza) SetWindowTextW(G.forza, G.prova_forza);
    ShowWindow(h, G.prova ? SW_SHOWNOACTIVATE : (mostra==SW_SHOWMINIMIZED || mostra==SW_HIDE) ? mostra : SW_SHOWMAXIMIZED);
    UpdateWindow(h);
    char p[MAX_PATH];
    if (apri_mistral) {
        if(G.prova) prova_fine();
        SetWindowTextW(G.win,L"Sonda  /  Predict  ·  DwarfStar");
        stato(TR(L"Verifica il profilo SSH e premi Collega quando il server è pronto.",L"Check your SSH profile and click Connect when the server is ready."));
        SetFocus(X.risposta); SendMessageW(X.risposta,EM_SETSEL,-1,-1);
    }
    else if (pod) {
        stato(TR(L"Premi Genera quando il server è acceso.", L"Press Generate when the server is on."));
        if (G.prova == 3) prova_avvia(); else SetFocus(G.prompt);
    }
    else if (apri_token && x_locale()) {
        if (G.prova == 9) prova_avvia();
        else SetFocus(X.vai);
    }
    else if (!G.modello_scelto) {
        stato(TR(L"Scegli un modello dal menu in alto per iniziare.", L"Choose a model from the menu at the top to start."));
        SetFocus(G.cb_modello);
    }
    else if (!carica_subito) {
        stato(percorso_modello(G.modello, p, sizeof p)
              ? TR(L"Premi «Carica modello» per usare l'ultima scelta oppure scegli un altro modello.", L"Press «Load model» to use your last choice, or choose another model.")
              : TR(L"Premi «Scarica il modello» oppure scegli un altro modello.", L"Press «Download model» or choose another model."));
        SetFocus(G.bt_modello);
    }
    else if (percorso_modello(G.modello, p, sizeof p)) avvia(lav_carica, (void *)(intptr_t)G.modello);
    else if (G.prova == 5) prova_avvia();
    else stato(TR(L"Scegli un modello. I file .gguf vanno nella cartella dei modelli (impostata in sonda.ini).", L"Choose a model. The .gguf files go in the models folder (set in sonda.ini)."));

    MSG m;
    while (GetMessageW(&m, NULL, 0, 0)) {
        if ((m.message==WM_KEYDOWN || m.message==WM_MOUSEWHEEL) && (GetKeyState(VK_CONTROL)&0x8000)) {
            if(m.message==WM_MOUSEWHEEL) { ui_zoom(GET_WHEEL_DELTA_WPARAM(m.wParam)>0?10:-10); continue; }
            if(m.wParam==VK_OEM_PLUS || m.wParam==VK_ADD) {ui_zoom(10);continue;}
            if(m.wParam==VK_OEM_MINUS || m.wParam==VK_SUBTRACT) {ui_zoom(-10);continue;}
            if(m.wParam=='0' || m.wParam==VK_NUMPAD0) {ui_zoom(0);continue;}
        }
        if(m.message==WM_KEYDOWN && (m.wParam==VK_RETURN || m.wParam==VK_ESCAPE)
            && x_tasto_numero(m.hwnd,m.wParam)) continue;
        if (!IsDialogMessageW(h, &m)) { TranslateMessage(&m); DispatchMessageW(&m); }
    }
    return 0;
}
