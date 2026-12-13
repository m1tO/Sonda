// Il corpus: i testi su cui si costruisce l'indice degli esempi.
#pragma once
#include <stdint.h>
#include <wchar.h>
#include "scarica.h"

// Un pezzo non supera questi byte: i testi lunghi si spezzano a fine riga o a fine frase,
// cosi' ogni pezzo sta comodo nel contesto del modello (circa 250-350 token).
#define CORPUS_MAX_PEZZO 1000

// Divide un testo in pezzi. Regola: se ci sono righe vuote, un pezzo = un blocco tra righe
// vuote (paragrafo, documento); se non ce ne sono, un pezzo = una riga (come corpus.txt).
// I blocchi piu' lunghi di CORPUS_MAX_PEZZO vengono spezzati.
char **corpus_pezzi(const char *testo, int *n);
void   corpus_libera(char **pezzi, int n);

// Riunisce dei file di testo dell'utente in un corpus (UTF-8, blocchi separati da righe vuote).
// I file non UTF-8 vengono letti come Windows-1252. 0 = ok.
int corpus_importa(const wchar_t **file, int n_file, const char *destinazione, const volatile int *stop,
                   char *errore, int n_errore);

// Scarica il corpus dal web (Wikipedia, FineWeb, codice Python) dall'API pubblica di Hugging Face.
// Sempre le stesse righe, quindi su ogni PC viene lo stesso corpus. 0 = ok, 1 = annullato, -1 = errore.
typedef int (*CorpusProgresso)(int fatti, int totale, const char *fonte, void *ud);   // 1 = annulla
int corpus_scarica_web(const char *destinazione, const char *file_fonti, CorpusProgresso prog, void *ud,
                       char *errore, int n_errore);
