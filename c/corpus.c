#include "corpus.h"
#include "dati.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

// ------------------------------------------------------------------ pezzi
static void aggiungi(char ***v, int *n, int *cap, const char *a, size_t l) {
    if (*n == *cap) { *cap = *cap ? *cap * 2 : 256; *v = realloc(*v, sizeof(char *) * *cap); }
    char *s = malloc(l + 1); memcpy(s, a, l); s[l] = 0;
    (*v)[(*n)++] = s;
}

// Taglio "gentile": l'ultimo a capo prima del limite, se no l'ultima fine di frase, se no l'ultimo spazio.
static size_t taglio(const char *a, size_t l, size_t max) {
    if (l <= max) return l;
    size_t best = 0;
    for (size_t i = max; i > max / 2; i--) if (a[i - 1] == '\n') { best = i; break; }
    if (!best)
        for (size_t i = max; i > max / 2; i--)
            if ((a[i - 1] == '.' || a[i - 1] == '?' || a[i - 1] == '!' || a[i - 1] == ';') && a[i] == ' ') { best = i; break; }
    if (!best) for (size_t i = max; i > max / 2; i--) if (a[i - 1] == ' ') { best = i; break; }
    if (!best) { best = max; while (best > 0 && ((unsigned char)a[best] & 0xC0) == 0x80) best--; }   // non a meta' di una lettera
    return best;
}

static void aggiungi_blocco(char ***v, int *n, int *cap, const char *a, size_t l) {
    while (l > 0) {
        while (l > 0 && (*a == ' ' || *a == '\n' || *a == '\t')) { a++; l--; }
        size_t t = taglio(a, l, CORPUS_MAX_PEZZO);
        size_t e = t;
        while (e > 0 && (a[e - 1] == ' ' || a[e - 1] == '\n' || a[e - 1] == '\t')) e--;
        if (e >= 2) aggiungi(v, n, cap, a, e);
        a += t; l -= t;
    }
}

char **corpus_pezzi(const char *testo, int *n) {
    *n = 0;
    int cap = 0; char **v = NULL;
    if (!strncmp(testo, "\xEF\xBB\xBF", 3)) testo += 3;
    // senza \r, e con le righe di soli spazi rese vuote
    size_t L = strlen(testo);
    char *t = malloc(L + 1); size_t m = 0;
    for (size_t i = 0; i < L; i++) if (testo[i] != '\r') t[m++] = testo[i];
    t[m] = 0;
    int blocchi = 0;
    for (size_t i = 0; i < m; i++) {
        if (t[i] != '\n') continue;
        size_t j = i + 1; while (j < m && (t[j] == ' ' || t[j] == '\t')) j++;
        if (j < m && t[j] == '\n') { blocchi = 1; break; }
    }
    const char *p = t, *fine = t + m;
    while (p < fine) {
        const char *e;
        if (blocchi) {   // fino alla prossima riga vuota
            e = p;
            for (;;) {
                const char *nl = memchr(e, '\n', fine - e);
                if (!nl) { e = fine; break; }
                const char *q = nl + 1; while (q < fine && (*q == ' ' || *q == '\t')) q++;
                if (q >= fine || *q == '\n') { e = nl; break; }
                e = nl + 1;
            }
        } else {
            e = memchr(p, '\n', fine - p); if (!e) e = fine;
        }
        aggiungi_blocco(&v, n, &cap, p, e - p);
        p = e < fine ? e + 1 : fine;
    }
    free(t);
    return v;
}

void corpus_libera(char **pezzi, int n) {
    for (int i = 0; i < n; i++) free(pezzi[i]);
    free(pezzi);
}

// ------------------------------------------------------------------ i testi dell'utente
static char *in_utf8(const char *b, size_t n) {
    if (n >= 3 && !memcmp(b, "\xEF\xBB\xBF", 3)) { b += 3; n -= 3; }
    if (n >= 2 && (unsigned char)b[0] == 0xFF && (unsigned char)b[1] == 0xFE) {   // UTF-16 (Blocco note "Unicode")
        int nw = (int)((n - 2) / 2);
        int k = WideCharToMultiByte(CP_UTF8, 0, (const wchar_t *)(b + 2), nw, NULL, 0, NULL, NULL);
        char *o = malloc(k + 1); WideCharToMultiByte(CP_UTF8, 0, (const wchar_t *)(b + 2), nw, o, k, NULL, NULL); o[k] = 0;
        return o;
    }
    if (n == 0 || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, b, (int)n, NULL, 0) > 0) {
        char *o = malloc(n + 1); memcpy(o, b, n); o[n] = 0; return o;
    }
    int nw = MultiByteToWideChar(1252, 0, b, (int)n, NULL, 0);
    wchar_t *w = malloc(sizeof(wchar_t) * nw); MultiByteToWideChar(1252, 0, b, (int)n, w, nw);
    int k = WideCharToMultiByte(CP_UTF8, 0, w, nw, NULL, 0, NULL, NULL);
    char *o = malloc(k + 1); WideCharToMultiByte(CP_UTF8, 0, w, nw, o, k, NULL, NULL); o[k] = 0;
    free(w);
    return o;
}

int corpus_importa(const wchar_t **file, int n_file, const char *destinazione, const volatile int *stop,
                   char *errore, int n_errore) {
    wchar_t wd[1024]; MultiByteToWideChar(CP_UTF8, 0, destinazione, -1, wd, 1024);
    wchar_t tmp[1060];
    swprintf(tmp, 1060, L"%ls.%lu.part", wd, GetCurrentProcessId());
    FILE *o = _wfopen(tmp, L"wb");
    if (!o) { snprintf(errore, n_errore, "non riesco a scrivere il corpus"); return -1; }
    int pezzi = 0;
    for (int i = 0; i < n_file; i++) {
        if (stop && *stop) break;
        FILE *f = _wfopen(file[i], L"rb");
        if (!f) { snprintf(errore, n_errore, "non riesco ad aprire il file %d", i+1); goto errore_file; }
        _fseeki64(f, 0, SEEK_END); int64_t l = _ftelli64(f); rewind(f);
        if (!l) { fclose(f); continue; }
        if (l < 0 || l > (200LL << 20)) {
            fclose(f); snprintf(errore, n_errore, "file %d non leggibile o oltre 200 MiB", i+1); goto errore_file;
        }
        char *b = malloc(l); size_t r = b ? fread(b, 1, l, f) : 0; fclose(f);
        if (r != (size_t)l) {
            free(b); snprintf(errore, n_errore, "lettura incompleta del file %d", i+1); goto errore_file;
        }
        char *u = in_utf8(b, r); free(b);
        int n; char **v = corpus_pezzi(u, &n); free(u);
        for (int j = 0; j < n; j++) { fputs(v[j], o); fputs("\n\n", o); }
        pezzi += n;
        corpus_libera(v, n);
    }
    if (stop && *stop) { snprintf(errore, n_errore, "operazione annullata"); goto errore_file; }
    if (!pezzi) { snprintf(errore, n_errore, "nei file scelti non c'è testo"); goto errore_file; }
    int ok = !ferror(o);
    if (!fclose(o) && ok && MoveFileW(tmp, wd)) return 0;
    snprintf(errore, n_errore, "non riesco a salvare il nuovo corpus");
    DeleteFileW(tmp); return -1;
errore_file:
    fclose(o); DeleteFileW(tmp); return -1;
}

// ------------------------------------------------------------------ il testo dal web
typedef struct {
    const char *nome, *dataset, *config, *campo, *licenza;
    long long righe;          // righe della raccolta (per spargere le richieste su tutta la raccolta)
    int richieste, tieni, chiedi;
    int codice;               // 1 = codice: niente tagli a fine frase
} Fonte;

static const Fonte FONTI[] = {
    {"web in italiano",   "HuggingFaceFW/fineweb-2", "ita_Latn",     "text",    "ODC-By 1.0", 238984437LL, 8, 20, 40, 0},
    {"Wikipedia italiana", "wikimedia/wikipedia",    "20231101.it",  "text",    "CC BY-SA 4.0", 1833639LL, 8, 10, 15, 0},
    {"web in inglese",    "HuggingFaceFW/fineweb",   "sample-10BT",  "text",    "ODC-By 1.0", 14868862LL,  6, 20, 40, 0},
    {"Wikipedia inglese", "wikimedia/wikipedia",     "20231101.en",  "text",    "CC BY-SA 4.0", 6407814LL, 5, 10, 15, 0},
    {"web in francese",   "HuggingFaceFW/fineweb-2", "fra_Latn",     "text",    "ODC-By 1.0", 360058973LL, 2, 15, 30, 0},
    {"web in spagnolo",   "HuggingFaceFW/fineweb-2", "spa_Latn",     "text",    "ODC-By 1.0", 441287261LL, 2, 10, 20, 0},
    {"web in tedesco",    "HuggingFaceFW/fineweb-2", "deu_Latn",     "text",    "ODC-By 1.0", 495964485LL, 2, 10, 20, 0},
    {"codice Python",     "codeparrot/codeparrot-clean-valid", "default", "content", "licenze dei singoli file (MIT, Apache, ...)", 61373LL, 5, 10, 20, 1},
};
#define N_FONTI (int)(sizeof FONTI / sizeof FONTI[0])
#define MIN_TESTO 300

// Ripulisce un documento: niente righe vuote (diventa un solo blocco), al massimo CORPUS_MAX_PEZZO byte.
static char *ripulisci(const char *s, int codice) {
    size_t L = strlen(s);
    char *o = malloc(L + 1); size_t m = 0;
    const char *p = s, *fine = s + L;
    while (p < fine) {
        const char *e = memchr(p, '\n', fine - p); if (!e) e = fine;
        const char *a = p, *b = e;
        while (b > a && (b[-1] == ' ' || b[-1] == '\t' || b[-1] == '\r')) b--;
        const char *aa = a; while (aa < b && (*aa == ' ' || *aa == '\t')) aa++;
        if (aa < b) {   // riga non vuota (nel codice si tiene il rientro)
            if (!codice) a = aa;
            if (m) o[m++] = '\n';
            memcpy(o + m, a, b - a); m += b - a;
        }
        p = e < fine ? e + 1 : fine;
    }
    o[m] = 0;
    if (m < MIN_TESTO) { free(o); return NULL; }
    if (m > CORPUS_MAX_PEZZO) {
        size_t t;
        if (codice) {   // a fine riga
            t = CORPUS_MAX_PEZZO; while (t > 0 && o[t - 1] != '\n') t--;
            if (t > 0) t--;
        } else t = taglio(o, m, CORPUS_MAX_PEZZO);
        while (t > 0 && (o[t - 1] == ' ' || o[t - 1] == '\n')) t--;
        o[t] = 0; m = t;
    }
    if (m < MIN_TESTO) { free(o); return NULL; }
    return o;
}

// Trova `"campo":"` (non dentro un'altra stringa: li' le virgolette sarebbero \").
static const char *trova_campo(const char *p, const char *chiave) {
    while ((p = strstr(p, chiave))) {
        if (p[-1] != '\\') return p + strlen(chiave) - 1;   // punta alla " di apertura del valore
        p++;
    }
    return NULL;
}

int corpus_scarica_web(const char *destinazione, const char *file_fonti, CorpusProgresso prog, void *ud,
                       char *errore, int n_errore) {
    int totale = 0; for (int i = 0; i < N_FONTI; i++) totale += FONTI[i].richieste;
    char tmp[1024], part[1024];
    snprintf(tmp, sizeof tmp, "%s.json", destinazione);
    snprintf(part, sizeof part, "%s.part", destinazione);
    wchar_t wpart[1024], wtmp[1024];
    MultiByteToWideChar(CP_UTF8, 0, part, -1, wpart, 1024); MultiByteToWideChar(CP_UTF8, 0, tmp, -1, wtmp, 1024);
    FILE *o = _wfopen(wpart, L"wb");
    if (!o) { snprintf(errore, n_errore, "non riesco a scrivere %s", part); return -1; }
    int fatti = 0, testi = 0, esito = 0;
    int per_fonte[N_FONTI] = {0};
    for (int fi = 0; fi < N_FONTI && !esito; fi++) {
        const Fonte *F = &FONTI[fi];
        char chiave[64]; snprintf(chiave, sizeof chiave, "\"%s\":\"", F->campo);
        for (int r = 0; r < F->richieste && !esito; r++) {
            if (prog && prog(fatti, totale, F->nome, ud)) { esito = 1; break; }
            long long off = (long long)((r + 0.5) * (double)F->righe / F->richieste);
            if (off + F->chiedi > F->righe) off = F->righe - F->chiedi;
            char url[512];
            snprintf(url, sizeof url, "https://datasets-server.huggingface.co/rows?dataset=%s&config=%s&split=train&offset=%lld&length=%d",
                     F->dataset, F->config, off, F->chiedi);
            char err[256] = ""; int s = -1;
            for (int tentativo = 0; tentativo < 3 && s != 0; tentativo++) {
                DeleteFileW(wtmp);
                char tmp_part[1100]; snprintf(tmp_part, sizeof tmp_part, "%s.part", tmp);
                wchar_t w2[1100]; MultiByteToWideChar(CP_UTF8, 0, tmp_part, -1, w2, 1100); DeleteFileW(w2);
                s = scarica_file(url, tmp, NULL, NULL, err, sizeof err);
                if (s == 1) break;
                if (s != 0) Sleep(1500);
            }
            if (s != 0) { esito = s == 1 ? 1 : -1; snprintf(errore, n_errore, "%s: %s", F->nome, err); break; }
            char *j = leggi_file(tmp, NULL);
            DeleteFileW(wtmp);
            if (!j) { esito = -1; snprintf(errore, n_errore, "%s: risposta vuota", F->nome); break; }
            if (!strstr(j, "\"rows\"")) { esito = -1; snprintf(errore, n_errore, "%s: risposta inattesa dall'API", F->nome); free(j); break; }
            int presi = 0;
            const char *p = j;
            while (presi < F->tieni && (p = strstr(p, "\"row\":{"))) {
                p += 7;
                const char *q = trova_campo(p, chiave);
                const char *prossima = strstr(p, "\"row\":{");
                if (!q || (prossima && q > prossima)) continue;
                char *s8 = NULL;
                const char *dopo = json_stringa(q, &s8);
                if (!dopo) { free(s8); continue; }
                char *pulito = ripulisci(s8, F->codice);
                free(s8);
                if (pulito) { fputs(pulito, o); fputs("\n\n", o); free(pulito); presi++; testi++; }
                p = dopo;
            }
            per_fonte[fi] += presi;
            free(j);
            fatti++;
        }
    }
    int scritto = !ferror(o);
    if ((fclose(o) || !scritto || !testi) && !esito) {
        snprintf(errore, n_errore, "corpus vuoto o scrittura incompleta"); esito = -1;
    }
    if (!esito && prog && prog(totale, totale, "salvataggio", ud)) esito = 1;
    if (esito) { DeleteFileW(wpart); return esito; }
    wchar_t wd[1024]; MultiByteToWideChar(CP_UTF8, 0, destinazione, -1, wd, 1024);
    // da dove viene ogni testo, con le licenze
    if (file_fonti) {
        wchar_t wf[1024]; MultiByteToWideChar(CP_UTF8, 0, file_fonti, -1, wf, 1024);
        FILE *f = _wfopen(wf, L"wb");
        int salvato = 0;
        if (f) {
            SYSTEMTIME st; GetLocalTime(&st);
            fprintf(f, "Testo dal web per Sonda: %d testi, scaricati il %02d/%02d/%04d dall'API pubblica di Hugging Face.\n"
                       "Ogni testo e' tagliato a %d byte. Righe sparse su tutta la raccolta, sempre le stesse.\n\n",
                    testi, st.wDay, st.wMonth, st.wYear, CORPUS_MAX_PEZZO);
            for (int i = 0; i < N_FONTI; i++)
                fprintf(f, "- %s: %d testi da %s (%s), licenza %s\n", FONTI[i].nome, per_fonte[i], FONTI[i].dataset, FONTI[i].config, FONTI[i].licenza);
            int ok = !ferror(f);
            salvato = fclose(f) == 0 && ok;
            if (!salvato) DeleteFileW(wf);
        }
        if (!salvato) { DeleteFileW(wpart); snprintf(errore, n_errore, "non riesco a salvare le fonti"); return -1; }
    }
    if (!MoveFileExW(wpart, wd, MOVEFILE_REPLACE_EXISTING)) { DeleteFileW(wpart); snprintf(errore, n_errore, "non riesco a salvare il corpus"); return -1; }
    if (prog) prog(totale, totale, "fatto", ud);
    return 0;
}
