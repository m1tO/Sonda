#include "dati.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

static FILE *apri(const char *percorso, const wchar_t *modo) {
    wchar_t w[1024];
    MultiByteToWideChar(CP_UTF8, 0, percorso, -1, w, 1024);
    return _wfopen(w, modo);
}

char *leggi_file(const char *percorso, size_t *n) {
    FILE *f = apri(percorso, L"rb");
    if (!f) return NULL;
    if (fseek(f, 0, SEEK_END)) { fclose(f); return NULL; }
    long l = ftell(f);
    if (l < 0 || fseek(f, 0, SEEK_SET)) { fclose(f); return NULL; }
    char *b = malloc((size_t)l + 1);
    if (!b) { fclose(f); return NULL; }
    size_t r = fread(b, 1, l, f);
    fclose(f);
    if (r != (size_t)l) { free(b); return NULL; }
    b[r] = 0;
    if (n) *n = r;
    return b;
}

// ------------------------------------------------------------------ indice
Indice *indice_nuovo(int d_sae, int n_frasi, char **frasi) {
    Indice *ix = calloc(1, sizeof *ix);
    ix->d_sae = d_sae; ix->n_frasi = n_frasi; ix->frasi = frasi;
    ix->conteggi = calloc(d_sae, sizeof(int32_t));
    ix->occ = calloc((size_t)d_sae * INDICE_TOP, sizeof(Occorrenza));
    return ix;
}

void indice_aggiungi(Indice *ix, int frase, int pos, int k, const int *idx, const float *val) {
    for (int j = 0; j < k; j++) {
        float v = val[j];
        if (v <= 0) continue;
        int f = idx[j];
        ix->conteggi[f]++;
        Occorrenza *o = ix->occ + (size_t)f * INDICE_TOP;
        if (v <= o[INDICE_TOP - 1].v) continue;
        int i = INDICE_TOP - 1;
        while (i > 0 && o[i - 1].v < v) { o[i] = o[i - 1]; i--; }
        o[i].v = v; o[i].frase = frase; o[i].pos = pos;
    }
}

static const char MAGIA[8] = {'S', 'O', 'N', 'D', 'A', 'I', 'X', '2'};   // 2: c'e' anche n_token
static const char MAGIA1[8] = {'S', 'O', 'N', 'D', 'A', 'I', 'X', '1'};

int indice_salva(const Indice *ix, const char *percorso) {
    // Il vecchio indice rimane valido anche se l'app viene chiusa durante la scrittura.
    wchar_t dest[1024], tmp[1060];
    if (!MultiByteToWideChar(CP_UTF8, 0, percorso, -1, dest, 1024)) return -1;
    swprintf(tmp, 1060, L"%ls.%lu.tmp", dest, GetCurrentProcessId());
    FILE *f = _wfopen(tmp, L"wb");
    if (!f) return -1;
    int top = INDICE_TOP;
    fwrite(MAGIA, 1, 8, f);
    fwrite(&ix->d_sae, 4, 1, f); fwrite(&top, 4, 1, f); fwrite(&ix->n_frasi, 4, 1, f); fwrite(&ix->n_token, 8, 1, f);
    for (int i = 0; i < ix->n_frasi; i++) {
        int32_t l = (int32_t)strlen(ix->frasi[i]);
        fwrite(&l, 4, 1, f); fwrite(ix->frasi[i], 1, l, f);
    }
    fwrite(ix->conteggi, 4, ix->d_sae, f);
    fwrite(ix->occ, sizeof(Occorrenza), (size_t)ix->d_sae * top, f);
    int ok = !ferror(f);
    if (fclose(f) == 0 && ok && MoveFileExW(tmp, dest, MOVEFILE_REPLACE_EXISTING)) return 0;
    DeleteFileW(tmp);
    return -1;
}

Indice *indice_carica(const char *percorso) {
    FILE *f = apri(percorso, L"rb");
    if (!f) return NULL;
    char m[8]; int d, top, n; int64_t nt = 0;
    if (fread(m, 1, 8, f) != 8 || (memcmp(m, MAGIA, 8) && memcmp(m, MAGIA1, 8)) || fread(&d, 4, 1, f) != 1 || fread(&top, 4, 1, f) != 1 ||
        fread(&n, 4, 1, f) != 1 || top != INDICE_TOP || d <= 0 || n < 0) { fclose(f); return NULL; }
    if (!memcmp(m, MAGIA, 8) && fread(&nt, 8, 1, f) != 1) { fclose(f); return NULL; }
    char **frasi = calloc(n ? n : 1, sizeof(char *));
    for (int i = 0; i < n; i++) {
        int32_t l = 0;
        if (fread(&l, 4, 1, f) != 1 || l < 0 || l > 1 << 20) { fclose(f); return NULL; }
        frasi[i] = malloc(l + 1);
        if (fread(frasi[i], 1, l, f) != (size_t)l) { fclose(f); return NULL; }
        frasi[i][l] = 0;
    }
    Indice *ix = indice_nuovo(d, n, frasi);
    ix->n_token = nt;
    size_t a = fread(ix->conteggi, 4, d, f), b = fread(ix->occ, sizeof(Occorrenza), (size_t)d * top, f);
    fclose(f);
    if (a != (size_t)d || b != (size_t)d * top) { indice_libera(ix); return NULL; }
    return ix;
}

void indice_libera(Indice *ix) {
    if (!ix) return;
    for (int i = 0; i < ix->n_frasi; i++) free(ix->frasi[i]);
    free(ix->frasi); free(ix->conteggi); free(ix->occ); free(ix);
}

// ---------------------------------------------------------------- etichette
// Stringa JSON -> UTF-8 (gestisce \" \\ \n \t \uXXXX anche a coppie).
const char *json_stringa(const char *p, char **out) {
    if (*p != '"') return NULL;
    p++;
    size_t cap = 64, n = 0; char *s = malloc(cap);
    while (*p && *p != '"') {
        if (n + 8 > cap) s = realloc(s, cap *= 2);
        if (*p != '\\') { s[n++] = *p++; continue; }
        p++;
        char c = *p++;
        if (c == 'n') s[n++] = '\n'; else if (c == 't') s[n++] = '\t'; else if (c == 'r') s[n++] = '\r';
        else if (c == 'b') s[n++] = '\b'; else if (c == 'f') s[n++] = '\f';
        else if (c == 'u') {
            unsigned cp = (unsigned)strtoul((char[5]){p[0], p[1], p[2], p[3], 0}, NULL, 16); p += 4;
            if (cp >= 0xD800 && cp < 0xDC00 && p[0] == '\\' && p[1] == 'u') {
                unsigned lo = (unsigned)strtoul((char[5]){p[2], p[3], p[4], p[5], 0}, NULL, 16); p += 6;
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
            }
            if (cp < 0x80) s[n++] = (char)cp;
            else if (cp < 0x800) { s[n++] = (char)(0xC0 | cp >> 6); s[n++] = (char)(0x80 | (cp & 63)); }
            else if (cp < 0x10000) { s[n++] = (char)(0xE0 | cp >> 12); s[n++] = (char)(0x80 | (cp >> 6 & 63)); s[n++] = (char)(0x80 | (cp & 63)); }
            else { s[n++] = (char)(0xF0 | cp >> 18); s[n++] = (char)(0x80 | (cp >> 12 & 63)); s[n++] = (char)(0x80 | (cp >> 6 & 63)); s[n++] = (char)(0x80 | (cp & 63)); }
        } else s[n++] = c;
    }
    s[n] = 0;
    *out = s;
    return *p == '"' ? p + 1 : NULL;
}

static const char *spazi(const char *p) { while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++; return p; }

void etichette_carica(Etichette *e, const char *percorso) {
    memset(e, 0, sizeof *e);
    char *b = leggi_file(percorso, NULL);
    if (!b) return;
    const char *p = spazi(b);
    if (!strncmp(p, "\xEF\xBB\xBF", 3)) p = spazi(p + 3);
    if (*p == '{') p++;
    for (;;) {
        p = spazi(p);
        char *k = NULL, *v = NULL;
        if (!(p = json_stringa(p, &k))) { free(k); break; }
        p = spazi(p);
        if (*p != ':') { free(k); break; }
        p = spazi(p + 1);
        if (!(p = json_stringa(p, &v))) { free(k); free(v); break; }
        e->chiavi = realloc(e->chiavi, sizeof(char *) * (e->n + 1));
        e->valori = realloc(e->valori, sizeof(char *) * (e->n + 1));
        e->chiavi[e->n] = k; e->valori[e->n] = v; e->n++;
        p = spazi(p);
        if (*p == ',') p++; else break;
    }
    free(b);
}

static void json_scrivi(FILE *f, const char *s) {
    fputc('"', f);
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { fputc('\\', f); fputc(c, f); }
        else if (c == '\n') fputs("\\n", f);
        else if (c == '\t') fputs("\\t", f);
        else if (c < 0x20) fprintf(f, "\\u%04x", c);
        else fputc(c, f);
    }
    fputc('"', f);
}

static int per_chiave(const void *a, const void *b) { return strcmp(**(char ***)a, **(char ***)b); }

int etichette_salva(const Etichette *e, const char *percorso) {
    // ordinate per chiave, come json.dumps(sort_keys=True, indent=1) della app Python
    char ***ord = malloc(sizeof(char **) * (e->n ? e->n : 1));
    for (int i = 0; i < e->n; i++) { ord[i] = malloc(sizeof(char *) * 2); ord[i][0] = e->chiavi[i]; ord[i][1] = e->valori[i]; }
    qsort(ord, e->n, sizeof(char **), per_chiave);
    char tmp[1024]; snprintf(tmp, sizeof tmp, "%s.tmp", percorso);
    FILE *f = apri(tmp, L"wb");
    if (!f) { for (int i = 0; i < e->n; i++) free(ord[i]); free(ord); return -1; }
    fputs(e->n ? "{\n" : "{", f);
    for (int i = 0; i < e->n; i++) {
        fputc(' ', f); json_scrivi(f, ord[i][0]); fputs(": ", f); json_scrivi(f, ord[i][1]);
        fputs(i + 1 < e->n ? ",\n" : "\n", f);
        free(ord[i]);
    }
    fputs("}", f);
    free(ord);
    fclose(f);
    wchar_t a[1024], b[1024];
    MultiByteToWideChar(CP_UTF8, 0, tmp, -1, a, 1024);
    MultiByteToWideChar(CP_UTF8, 0, percorso, -1, b, 1024);
    return MoveFileExW(a, b, MOVEFILE_REPLACE_EXISTING) ? 0 : -1;
}

const char *etichette_trova(const Etichette *e, const char *chiave) {
    for (int i = 0; i < e->n; i++) if (!strcmp(e->chiavi[i], chiave)) return e->valori[i];
    return NULL;
}

void etichette_metti(Etichette *e, const char *chiave, const char *valore) {
    for (int i = 0; i < e->n; i++) {
        if (strcmp(e->chiavi[i], chiave)) continue;
        if (!valore || !*valore) {
            free(e->chiavi[i]); free(e->valori[i]);
            e->chiavi[i] = e->chiavi[e->n - 1]; e->valori[i] = e->valori[e->n - 1]; e->n--;
        } else { free(e->valori[i]); e->valori[i] = _strdup(valore); }
        return;
    }
    if (!valore || !*valore) return;
    e->chiavi = realloc(e->chiavi, sizeof(char *) * (e->n + 1));
    e->valori = realloc(e->valori, sizeof(char *) * (e->n + 1));
    e->chiavi[e->n] = _strdup(chiave); e->valori[e->n] = _strdup(valore); e->n++;
}

void etichette_libera(Etichette *e) {
    for (int i = 0; i < e->n; i++) { free(e->chiavi[i]); free(e->valori[i]); }
    free(e->chiavi); free(e->valori);
    memset(e, 0, sizeof *e);
}
