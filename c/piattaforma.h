// Tutto quello che cambia fra Windows e Linux, in un posto solo.
// Il motore (motore.c, sae.c, dati.c, corpus.c, scarica.c) passa da qui e non include windows.h.
// I percorsi sono sempre UTF-8, su tutti e due i sistemi.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stddef.h>

#ifdef _WIN32
#define PT_SEP '\\'
#define PT_SEP_S "\\"
#else
#define PT_SEP '/'
#define PT_SEP_S "/"
#endif

FILE   *pt_fopen(const char *percorso, const char *modo);
int     pt_rinomina(const char *da, const char *a);     // sostituisce a se c'e' gia'. 0 = ok
int     pt_cancella(const char *percorso);               // 0 = ok
int     pt_esiste(const char *percorso);
int64_t pt_dimensione(const char *percorso);              // -1 se non c'e'
int     pt_crea_cartella(const char *percorso);          // anche se c'e' gia'. 0 = ok

void    pt_dormi(int ms);
double  pt_adesso(void);                                  // secondi, orologio monotono
int     pt_core_fisici(void);
int     pt_cartella_exe(char *out, size_t n);             // dove sta il programma. 1 = ok
void    pt_oggi(int *giorno, int *mese, int *anno);
void    pt_debug(const char *s);                          // messaggi per il debugger (Windows) o stderr

// Lingua dell'interfaccia: 0 = italiano, 1 = inglese. La sceglie chi avvia (lingua del sistema
// o impostazione salvata); TR/TRc scelgono la scritta giusta tra le due scritte accanto nel codice.
extern int pt_inglese;
int     pt_sistema_italiano(void);                       // 1 se il sistema e' in italiano
#define TR(it, en)  (pt_inglese ? (en) : (it))

// File aperto in sola lettura e mappato in memoria (per gli SAE da centinaia di MB).
typedef struct { const uint8_t *dati; uint64_t dim; void *h1_, *h2_; } PtMappa;
int     pt_mappa(const char *percorso, PtMappa *m);       // 0 = ok
void    pt_smappa(PtMappa *m);

// CUDA: c'e' il driver NVIDIA? E aiuta llama.cpp a trovare il modulo CUDA nella cartella cuda/.
void   *pt_driver_nvidia(void);                           // NULL = niente driver
void   *pt_precarica_cuda(const char *cartella_cuda);
void    pt_libera_libreria(void *h);

// Impronta SHA-256 (64 caratteri esadecimali). prog: fatto/totale in byte, 1 = annulla.
typedef int (*PtProgresso)(uint64_t fatto, uint64_t totale, void *ud);
int     pt_sha256_file(const char *percorso, char hex[65], PtProgresso prog, void *ud);   // 0 ok, 1 annullato, -1 errore
void    pt_sha256(const void *dati, size_t n, uint8_t out[32]);
