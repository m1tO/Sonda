// Dati che restano tra una sessione e l'altra: l'indice degli esempi e le etichette.
#pragma once
#include <stdint.h>
#include <stddef.h>

// ------------------------------------------------------------------ indice
// Per ogni feature: le TOP occorrenze piu' forti nel corpus (frase, posizione, valore)
// e su quanti token in tutto si accende. E' il modo base per capire cosa "significa".
#define INDICE_TOP 12

typedef struct { float v; int32_t frase, pos; } Occorrenza;

typedef struct {
    int d_sae, n_frasi;
    int64_t n_token;         // token letti in tutto (0 = indice vecchio, non si sa)
    char **frasi;            // UTF-8
    int32_t *conteggi;       // d_sae
    Occorrenza *occ;         // d_sae x INDICE_TOP, dal piu' forte; v = 0 = vuoto
} Indice;

Indice *indice_nuovo(int d_sae, int n_frasi, char **frasi);   // prende possesso di frasi
// Aggiunge le feature accese di un token (k coppie idx/val).
void    indice_aggiungi(Indice *ix, int frase, int pos, int k, const int *idx, const float *val);
int     indice_salva(const Indice *ix, const char *percorso);
Indice *indice_carica(const char *percorso);
void    indice_libera(Indice *ix);

// ---------------------------------------------------------------- etichette
// File JSON piatto { "L14/1248": "testo", ... } (lo stesso della app Python).
typedef struct { char **chiavi, **valori; int n; } Etichette;

void        etichette_carica(Etichette *e, const char *percorso);
int         etichette_salva(const Etichette *e, const char *percorso);
const char *etichette_trova(const Etichette *e, const char *chiave);
void        etichette_metti(Etichette *e, const char *chiave, const char *valore);  // "" = togli
void        etichette_libera(Etichette *e);

// Stringa JSON (p punta alla " di apertura) -> UTF-8 in *out. Restituisce dove finisce, o NULL.
const char *json_stringa(const char *p, char **out);

// Utilita': legge un file di testo intero (UTF-8). NULL se non c'e'.
char *leggi_file(const char *percorso, size_t *n);
