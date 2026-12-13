#include "corpus.h"
#include "dati.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "piattaforma.h"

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
// Conversioni senza il sistema operativo, cosi' sono uguali su Windows e Linux.
static size_t metti_utf8(char *o, uint32_t cp) {
    if (cp < 0x80) { o[0] = (char)cp; return 1; }
    if (cp < 0x800) { o[0] = (char)(0xC0 | cp >> 6); o[1] = (char)(0x80 | (cp & 63)); return 2; }
    if (cp < 0x10000) { o[0] = (char)(0xE0 | cp >> 12); o[1] = (char)(0x80 | (cp >> 6 & 63)); o[2] = (char)(0x80 | (cp & 63)); return 3; }
    o[0] = (char)(0xF0 | cp >> 18); o[1] = (char)(0x80 | (cp >> 12 & 63)); o[2] = (char)(0x80 | (cp >> 6 & 63)); o[3] = (char)(0x80 | (cp & 63));
    return 4;
}
static int utf8_valido(const unsigned char *p, size_t n) {
    for (size_t i = 0; i < n;) {
        unsigned c = p[i];
        int k = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : -1;
        if (k < 0 || (k == 1 && c < 0xC2) || i + k >= n + (k == 0)) return 0;
        uint32_t cp = k ? c & (0x3F >> k) : c;
        for (int j = 1; j <= k; j++) { if ((p[i + j] & 0xC0) != 0x80) return 0; cp = cp << 6 | (p[i + j] & 63); }
        if ((k == 2 && cp < 0x800) || (k == 3 && (cp < 0x10000 || cp > 0x10FFFF)) || (cp >= 0xD800 && cp < 0xE000)) return 0;
        i += k + 1;
    }
    return 1;
}
// Windows-1252: come Latin-1, tranne 0x80-0x9F
static const uint16_t CP1252[32] = {
    0x20AC, 0xFFFD, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0xFFFD, 0x017D, 0xFFFD,
    0xFFFD, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0xFFFD, 0x017E, 0x0178};

static char *in_utf8(const char *b, size_t n) {
    const unsigned char *u = (const unsigned char *)b;
    if (n >= 3 && !memcmp(b, "\xEF\xBB\xBF", 3)) { u += 3; n -= 3; }
    if (n >= 2 && u[0] == 0xFF && u[1] == 0xFE) {   // UTF-16 (Blocco note "Unicode")
        size_t nw = (n - 2) / 2;
        char *o = malloc(nw * 3 + 1), *q = o;
        for (size_t i = 0; i < nw; i++) {
            uint32_t c = u[2 + 2 * i] | (uint32_t)u[3 + 2 * i] << 8;
            if (c >= 0xD800 && c < 0xDC00 && i + 1 < nw) {
                uint32_t d = u[4 + 2 * i] | (uint32_t)u[5 + 2 * i] << 8;
                if (d >= 0xDC00 && d < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (d - 0xDC00); i++; }
            }
            if (c >= 0xD800 && c < 0xE000) c = 0xFFFD;
            q += metti_utf8(q, c);
        }
        *q = 0;
        return o;
    }
    if (utf8_valido(u, n)) { char *o = malloc(n + 1); memcpy(o, u, n); o[n] = 0; return o; }
    char *o = malloc(n * 3 + 1), *q = o;
    for (size_t i = 0; i < n; i++) q += metti_utf8(q, u[i] >= 0x80 && u[i] < 0xA0 ? CP1252[u[i] - 0x80] : u[i]);
    *q = 0;
    return o;
}

int corpus_importa(const char **file, int n_file, const char *destinazione, const volatile int *stop,
                   char *errore, int n_errore) {
    char tmp[1100];
    snprintf(tmp, sizeof tmp, "%s.%08x.part", destinazione, (unsigned)(pt_adesso() * 1e6));
    FILE *o = pt_fopen(tmp, "wb");
    if (!o) { snprintf(errore, n_errore, TR("non riesco a scrivere il corpus", "cannot write the corpus")); return -1; }
    int pezzi = 0;
    for (int i = 0; i < n_file; i++) {
        if (stop && *stop) break;
        FILE *f = pt_fopen(file[i], "rb");
        if (!f) { snprintf(errore, n_errore, TR("non riesco ad aprire il file %d", "cannot open file %d"), i+1); goto errore_file; }
        int64_t l = pt_dimensione(file[i]);
        if (!l) { fclose(f); continue; }
        if (l < 0 || l > (200LL << 20)) {
            fclose(f); snprintf(errore, n_errore, TR("file %d non leggibile o oltre 200 MiB", "file %d unreadable or over 200 MiB"), i+1); goto errore_file;
        }
        char *b = malloc(l); size_t r = b ? fread(b, 1, l, f) : 0; fclose(f);
        if (r != (size_t)l) {
            free(b); snprintf(errore, n_errore, TR("lettura incompleta del file %d", "file %d was read only in part"), i+1); goto errore_file;
        }
        char *u = in_utf8(b, r); free(b);
        int n; char **v = corpus_pezzi(u, &n); free(u);
        for (int j = 0; j < n; j++) { fputs(v[j], o); fputs("\n\n", o); }
        pezzi += n;
        corpus_libera(v, n);
    }
    if (stop && *stop) { snprintf(errore, n_errore, TR("operazione annullata", "cancelled")); goto errore_file; }
    if (!pezzi) { snprintf(errore, n_errore, TR("nei file scelti non c'è testo", "the chosen files contain no text")); goto errore_file; }
    int ok = !ferror(o);
    // senza sovrascrivere un corpus che c'e' gia'
    if (!fclose(o) && ok && !pt_esiste(destinazione) && pt_rinomina(tmp, destinazione) == 0) return 0;
    snprintf(errore, n_errore, TR("non riesco a salvare il nuovo corpus", "cannot save the new corpus"));
    pt_cancella(tmp); return -1;
errore_file:
    fclose(o); pt_cancella(tmp); return -1;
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
static const char *NOMI_EN[] = {"Italian web", "Italian Wikipedia", "English web", "English Wikipedia",
                                "French web", "Spanish web", "German web", "Python code"};
#define NOME(F) TR((F)->nome, NOMI_EN[(F) - FONTI])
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
    FILE *o = pt_fopen(part, "wb");
    if (!o) { snprintf(errore, n_errore, TR("non riesco a scrivere %s", "cannot write %s"), part); return -1; }
    int fatti = 0, testi = 0, esito = 0;
    int per_fonte[N_FONTI] = {0};
    for (int fi = 0; fi < N_FONTI && !esito; fi++) {
        const Fonte *F = &FONTI[fi];
        char chiave[64]; snprintf(chiave, sizeof chiave, "\"%s\":\"", F->campo);
        for (int r = 0; r < F->richieste && !esito; r++) {
            if (prog && prog(fatti, totale, NOME(F), ud)) { esito = 1; break; }
            long long off = (long long)((r + 0.5) * (double)F->righe / F->richieste);
            if (off + F->chiedi > F->righe) off = F->righe - F->chiedi;
            char url[512];
            snprintf(url, sizeof url, "https://datasets-server.huggingface.co/rows?dataset=%s&config=%s&split=train&offset=%lld&length=%d",
                     F->dataset, F->config, off, F->chiedi);
            char err[256] = ""; int s = -1;
            for (int tentativo = 0; tentativo < 3 && s != 0; tentativo++) {
                pt_cancella(tmp);
                char tmp_part[1100]; snprintf(tmp_part, sizeof tmp_part, "%s.part", tmp);
                pt_cancella(tmp_part);
                s = scarica_file(url, tmp, NULL, NULL, err, sizeof err);
                if (s == 1) break;
                if (s != 0) pt_dormi(1500);
            }
            if (s != 0) { esito = s == 1 ? 1 : -1; snprintf(errore, n_errore, "%s: %s", NOME(F), err); break; }
            char *j = leggi_file(tmp, NULL);
            pt_cancella(tmp);
            if (!j) { esito = -1; snprintf(errore, n_errore, TR("%s: risposta vuota", "%s: empty answer"), NOME(F)); break; }
            if (!strstr(j, "\"rows\"")) { esito = -1; snprintf(errore, n_errore, TR("%s: risposta inattesa dall'API", "%s: unexpected answer from the API"), NOME(F)); free(j); break; }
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
        snprintf(errore, n_errore, TR("corpus vuoto o scrittura incompleta", "empty corpus or incomplete write")); esito = -1;
    }
    if (!esito && prog && prog(totale, totale, "salvataggio", ud)) esito = 1;
    if (esito) { pt_cancella(part); return esito; }
    // da dove viene ogni testo, con le licenze
    if (file_fonti) {
        FILE *f = pt_fopen(file_fonti, "wb");
        int salvato = 0;
        if (f) {
            int g, m, a; pt_oggi(&g, &m, &a);
            fprintf(f, "Testo dal web per Sonda: %d testi, scaricati il %02d/%02d/%04d dall'API pubblica di Hugging Face.\n"
                       "Ogni testo e' tagliato a %d byte. Righe sparse su tutta la raccolta, sempre le stesse.\n\n",
                    testi, g, m, a, CORPUS_MAX_PEZZO);
            for (int i = 0; i < N_FONTI; i++)
                fprintf(f, "- %s: %d testi da %s (%s), licenza %s\n", FONTI[i].nome, per_fonte[i], FONTI[i].dataset, FONTI[i].config, FONTI[i].licenza);
            int ok = !ferror(f);
            salvato = fclose(f) == 0 && ok;
            if (!salvato) pt_cancella(file_fonti);
        }
        if (!salvato) { pt_cancella(part); snprintf(errore, n_errore, TR("non riesco a salvare le fonti", "cannot save the sources")); return -1; }
    }
    if (pt_rinomina(part, destinazione)) { pt_cancella(part); snprintf(errore, n_errore, TR("non riesco a salvare il corpus", "cannot save the corpus")); return -1; }
    if (prog) prog(totale, totale, "fatto", ud);
    return 0;
}
