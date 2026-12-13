#include "nomi.h"
#include "dati.h"
#include "piattaforma.h"
#include "puff.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

unsigned char *gunzip(const unsigned char *g, size_t n, size_t *n_out) {
    if (n < 18 || g[0] != 0x1f || g[1] != 0x8b || g[2] != 8) return NULL;
    int fl = g[3]; size_t p = 10;
    if (fl & 4) { if (p + 2 > n) return NULL; p += 2 + (g[p] | g[p + 1] << 8); }      // FEXTRA
    if (fl & 8) { while (p < n && g[p]) p++; p++; }                                     // FNAME
    if (fl & 16) { while (p < n && g[p]) p++; p++; }                                    // FCOMMENT
    if (fl & 2) p += 2;                                                                 // FHCRC
    if (p >= n - 8) return NULL;
    unsigned long dim = g[n - 4] | g[n - 3] << 8 | g[n - 2] << 16 | (unsigned long)g[n - 1] << 24;
    if (dim > 512ul << 20) return NULL;
    unsigned char *out = malloc(dim + 1);
    if (!out) return NULL;
    unsigned long dlen = dim, slen = (unsigned long)(n - 8 - p);
    if (puff(out, &dlen, g + p, &slen) != 0 || dlen != dim) { free(out); return NULL; }
    out[dim] = 0; *n_out = dim;
    return out;
}

// "index":"123" e "description":"..." su una riga JSON
static int leggi_riga(const char *r, int *indice, char **testo) {
    const char *i = strstr(r, "\"index\":"); const char *d = strstr(r, "\"description\":");
    if (!i || !d) return 0;
    i += 8; while (*i == ' ' || *i == '"') i++;
    *indice = atoi(i);
    d += 14; while (*d == ' ') d++;
    if (*d != '"' || !json_stringa(d, testo)) return 0;
    return 1;
}

int nomi_scarica_neuronpedia(const char *modello_np, const char *sae_np, int n_lotti, const char *destinazione,
                             const char *cartella_tmp, NomiProgresso prog, void *ud, char *errore, int n_errore) {
    char tmp[1200], part[1200];
    snprintf(tmp, sizeof tmp, "%s" PT_SEP_S "np_lotto.gz", cartella_tmp);
    snprintf(part, sizeof part, "%s.part", destinazione);
    char tmp_part[1210]; snprintf(tmp_part, sizeof tmp_part, "%s.part", tmp);
    FILE *o = pt_fopen(part, "wb");
    if (!o) { snprintf(errore, n_errore, TR("non riesco a scrivere %s", "cannot write %s"), part); return -1; }
    // l'elenco dei lotti: l'archivio (S3) lo pubblica in XML, fino a 1000 nomi di file per pagina
    (void)n_lotti;
    char base[256], elenco[1200], url[600], err[256];
    snprintf(base, sizeof base, "https://neuronpedia-datasets.s3.us-east-1.amazonaws.com");
    snprintf(elenco, sizeof elenco, "%s" PT_SEP_S "np_elenco.xml", cartella_tmp);
    snprintf(url, sizeof url, "%s/?list-type=2&prefix=v1/%s/%s/explanations/", base, modello_np, sae_np);
    pt_cancella(elenco);
    if (scarica_file(url, elenco, NULL, NULL, err, sizeof err)) { fclose(o); pt_cancella(part); snprintf(errore, n_errore, "Neuronpedia: %s", err); return -1; }
    char *x = leggi_file(elenco, NULL); pt_cancella(elenco);
    char **chiavi = NULL; int nk = 0;
    for (char *c = x; c && (c = strstr(c, "<Key>")); ) {
        c += 5; char *f = strstr(c, "</Key>"); if (!f) break;
        if (f - c > 4 && !strncmp(f - 3, ".gz", 3)) { chiavi = realloc(chiavi, sizeof(char *) * (nk + 1)); char *k = malloc(f - c + 1); memcpy(k, c, f - c); k[f - c] = 0; chiavi[nk++] = k; }
        c = f;
    }
    free(x);
    if (!nk) { fclose(o); pt_cancella(part); snprintf(errore, n_errore, TR("Neuronpedia non ha nomi per questo SAE", "Neuronpedia has no names for this SAE")); return -1; }
    int esito = 0, scritti = 0;
    n_lotti = nk;
    for (int b = 0; b < n_lotti && !esito; b++) {
        if (prog && prog(b, n_lotti, ud)) { esito = 1; break; }
        snprintf(url, sizeof url, "%s/%s", base, chiavi[b]);
        pt_cancella(tmp); pt_cancella(tmp_part);   // mai riprendere il lotto di prima
        int r = scarica_file(url, tmp, NULL, NULL, err, sizeof err);
        if (r) { esito = -1; snprintf(errore, n_errore, "Neuronpedia, %d/%d: %s", b + 1, n_lotti, err); break; }
        size_t ng; char *g = leggi_file(tmp, &ng); pt_cancella(tmp);
        size_t nd; unsigned char *d = g ? gunzip((unsigned char *)g, ng, &nd) : NULL; free(g);
        if (!d) { esito = -1; snprintf(errore, n_errore, TR("Neuronpedia: lotto %d non leggibile", "Neuronpedia: batch %d unreadable"), b); break; }
        for (char *r0 = (char *)d; *r0; ) {
            char *fine = strchr(r0, '\n'); if (fine) *fine = 0;
            int idx; char *t = NULL;
            if (leggi_riga(r0, &idx, &t)) {
                for (char *c = t; *c; c++) if (*c == '\t' || *c == '\n' || *c == '\r') *c = ' ';
                fprintf(o, "%d\t%s\n", idx, t); scritti++;
            }
            free(t);
            if (!fine) break;
            r0 = fine + 1;
        }
        free(d);
    }
    for (int i = 0; i < nk; i++) free(chiavi[i]);
    free(chiavi);
    int chiuso = fclose(o);
    if (!esito && (chiuso || !scritti)) { esito = -1; snprintf(errore, n_errore, TR("nessun nome scaricato", "no names downloaded")); }
    if (esito) { pt_cancella(part); return esito; }
    if (pt_rinomina(part, destinazione)) { pt_cancella(part); snprintf(errore, n_errore, TR("non riesco a rinominare il file", "cannot rename the file")); return -1; }
    if (prog) prog(n_lotti, n_lotti, ud);
    return 0;
}

int nomi_carica(Nomi *n, const char *percorso, int d_sae) {
    memset(n, 0, sizeof *n);
    size_t l; char *t = leggi_file(percorso, &l);
    if (!t) return -1;
    n->n = d_sae; n->nome = calloc(d_sae, sizeof(char *));
    for (char *r = t; *r; ) {
        char *fine = strchr(r, '\n'); if (fine) *fine = 0;
        char *tab = strchr(r, '\t');
        if (tab) { int f = atoi(r); if (f >= 0 && f < d_sae && !n->nome[f] && tab[1]) n->nome[f] = strdup(tab + 1); }
        if (!fine) break;
        r = fine + 1;
    }
    free(t);
    return 0;
}
const char *nomi_trova(const Nomi *n, int f) { return n->nome && f >= 0 && f < n->n ? n->nome[f] : NULL; }
void nomi_libera(Nomi *n) {
    if (n->nome) for (int i = 0; i < n->n; i++) free(n->nome[i]);
    free(n->nome); memset(n, 0, sizeof *n);
}
