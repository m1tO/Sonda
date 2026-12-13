// PASSO 3: lo SAE letto in C. Prende i vettori salvati da prova_strato.exe,
// trova le 50 feature accese per ogni token e misura la "materia oscura".
// Uso: prova_sae.exe layerN.sae.pt vettori.bin
#include "sae.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "uso: %s layerN.sae.pt vettori.bin\n", argv[0]); return 1; }
    clock_t t0 = clock();
    Sae s;
    if (sae_apri(&s, argv[1])) { fprintf(stderr, "SAE: %s\n", s.errore); return 1; }
    printf("SAE aperto in %.3f s: %d feature, vettori da %d\n", (double)(clock() - t0) / CLOCKS_PER_SEC, s.d_sae, s.d_model);

    FILE *f = fopen(argv[2], "rb"); int n, d;
    fread(&n, 4, 1, f); fread(&d, 4, 1, f);
    int *tok = malloc(4 * n); fread(tok, 4, n, f);
    float *h = malloc(sizeof(float) * n * d); fread(h, sizeof(float), (size_t)n * d, f); fclose(f);
    if (d != s.d_model) { fprintf(stderr, "lo SAE e' per vettori da %d, questi sono da %d\n", s.d_model, d); return 1; }

    float *ric = malloc(sizeof(float) * d), *media = calloc(d, sizeof(float));
    for (int i = 1; i < n; i++) for (int j = 0; j < d; j++) media[j] += h[(size_t)i * d + j] / (n - 1);
    double err = 0, tot = 0;
    t0 = clock();
    int *I = malloc(sizeof(int) * n * 50), *acc = malloc(sizeof(int) * n); float *V = malloc(sizeof(float) * n * 50);
    sae_codifica_molti(&s, h, n, 50, I, V, acc);
    for (int i = 1; i < n; i++) {             // primo token escluso (pozzo dell'attenzione)
        const float *hi = h + (size_t)i * d;
        sae_ricostruisci(&s, 50, I + i * 50, V + i * 50, ric);
        for (int j = 0; j < d; j++) { double e = hi[j] - ric[j], m = hi[j] - media[j]; err += e * e; tot += m * m; }
        printf("token %2d (%5d): %2d accese, le piu' forti:", i, tok[i], acc[i]);
        for (int j = 0; j < 6; j++) printf(" %d:%.0f", I[i * 50 + j], V[i * 50 + j]);
        printf("\n");
    }
    printf("SAE su %d token: %.3f s\n", n - 1, (double)(clock() - t0) / CLOCKS_PER_SEC);
    printf("Varianza NON spiegata (materia oscura): %.1f%%\n", 100 * err / tot);
    sae_chiudi(&s);
    return 0;
}
