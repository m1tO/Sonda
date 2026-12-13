// Nomi delle feature gia' scritti da altri: per ora quelli di Neuronpedia (scritti da un modello
// guardando gli esempi), per gli SAE Qwen-Scope dei Qwen3.5. Sono separati dalle etichette dell'utente.
#pragma once
#include <stddef.h>
#include "scarica.h"

typedef struct { int n; char **nome; } Nomi;   // nome[f] = NULL se la feature non ha nome

// Scarica le spiegazioni di Neuronpedia (n_lotti file batch-i.jsonl.gz) e scrive un file semplice
// "indice<TAB>nome" per riga. prog(fatti, totale) ogni lotto; restituisce non 0 per fermare.
// 0 = ok, 1 = fermato, -1 = errore (in errore).
typedef int (*NomiProgresso)(int fatti, int totale, void *ud);
int  nomi_scarica_neuronpedia(const char *modello_np, const char *sae_np, int n_lotti, const char *destinazione,
                              const char *cartella_tmp, NomiProgresso prog, void *ud, char *errore, int n_errore);
int  nomi_carica(Nomi *n, const char *percorso, int d_sae);     // 0 = ok
const char *nomi_trova(const Nomi *n, int f);
void nomi_libera(Nomi *n);

// gzip in memoria -> dati (da liberare con free). NULL se il file non e' un gzip valido.
unsigned char *gunzip(const unsigned char *g, size_t n, size_t *n_out);
