// Lettura degli SAE Qwen-Scope (file layerN.sae.pt) direttamente in C, senza Python.
//
// Il .pt e' uno zip non compresso: un piccolo "data.pkl" dice come si chiamano
// i quattro tensori e la loro forma; i numeri veri stanno in data/0, data/1, ...
// Il file viene mappato in memoria (non copiato): aprirlo e' istantaneo.
#pragma once
#include <stdint.h>
#include <stddef.h>

typedef struct {
    int d_model;          // 2048 (1.7B, 30B-A3B) o 4096 (8B)
    int d_sae;            // numero di feature: 32768, 65536, ...
    const float *W_enc;   // d_sae x d_model  (riga f = "freccia di lettura" della feature f)
    int W_enc_girata;     // 1 = nel file e' salvata d_model x d_sae (succede negli SAE Qwen-Scope)
    const float *b_enc;   // d_sae
    const float *W_dec;   // d_model x d_sae  (colonna f = "freccia di scrittura", norma 1)
    const float *b_dec;   // d_model
    void *mappa_;         // interno: file mappato
    void *h_file_, *h_map_;
    struct SaeGpu *gpu;
    char errore[256];
} Sae;

// 0 = ok; altrimenti Sae.errore spiega cosa non va.
int  sae_apri(Sae *s, const char *percorso);
void sae_chiudi(Sae *s);
struct ggml_backend_device;
// Copia i pesi di lettura sul dispositivo. Se manca memoria resta attivo il calcolo CPU.
int sae_attiva_gpu(Sae *s, struct ggml_backend_device *dev);

// Le k feature piu' forti per un vettore h (d_model numeri), come lab.py:
// pre = W_enc.h + b_enc, si tengono le k piu' alte e i negativi diventano 0.
// idx/val ordinati dal piu' forte. Restituisce quante sono > 0.
int  sae_codifica(const Sae *s, const float *h, int k, int *idx, float *val);

// Stessa cosa per n token insieme (molto piu' veloce: la matrice si legge una volta).
void sae_codifica_molti(Sae *s, const float *H, int n, int k, int *idx, float *val, int *accese);

// Ricostruzione: b_dec + somma(val * colonna di W_dec).
void sae_ricostruisci(const Sae *s, int k, const int *idx, const float *val, float *out);

// Freccia di scrittura della feature f (d_model numeri, norma 1).
void sae_direzione(const Sae *s, int f, float *out);

// Quale versione dei cicli sta usando ("AVX-512", "AVX2", "base").
const char *sae_cicli(void);
