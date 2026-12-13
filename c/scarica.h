// Scaricare un file da Hugging Face: WinHTTP su Windows, libcurl su Linux.
// Scrive in "destinazione.part" e rinomina alla fine; se il .part c'e' gia', riprende da dove era.
#pragma once
#include <stdint.h>

// fatto/totale in byte; restituire 0 per continuare, 1 per annullare.
typedef int (*ScaricaProgresso)(uint64_t fatto, uint64_t totale, void *ud);

// 0 = ok, 1 = annullato, -1 = errore (spiegato in errore).
int scarica_file(const char *url, const char *destinazione, ScaricaProgresso prog, void *ud,
                 char *errore, int n_errore);

// Impronta SHA-256 di un file (64 caratteri esadecimali). 0 = ok, 1 = annullato, -1 = errore.
int impronta_sha256(const char *percorso, char hex[65], ScaricaProgresso prog, void *ud);
