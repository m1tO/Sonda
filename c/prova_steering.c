// Prova dello steering in C: stessa cosa di vector_steering.py
// Uso: prova_steering.exe modello.gguf layerN.sae.pt strato feature "prompt" forza1 forza2 ...
#include "motore.h"
#include "sae.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "piattaforma.h"
static void stampa(const char *t, void *ud) { (void)ud; fputs(t, stdout); fflush(stdout); }
int main(int argc, char **argv) {
    char err[512];
    Motore *m = motore_apri(argv[1], err, sizeof err);
    if (!m) { puts(err); return 1; }
    Sae s; if (sae_apri(&s, argv[2])) { puts(s.errore); return 1; }
    int strato = atoi(argv[3]), f = atoi(argv[4]);
    float *dir = malloc(sizeof(float) * s.d_model), *v = malloc(sizeof(float) * s.d_model);
    sae_direzione(&s, f, dir);
    for (int a = 6; a < argc; a++) {
        float forza = (float)atof(argv[a]);
        for (int i = 0; i < s.d_model; i++) v[i] = forza * dir[i];
        printf("forza %4.0f:  %s", forza, argv[5]);
        double t0 = pt_adesso();
        int n = motore_genera(m, argv[5], strato, forza ? v : NULL, 35, 0, 0, 1.15f, stampa, NULL, NULL);
        printf("\n   (%d token in %.1f s)\n", n, pt_adesso() - t0);
    }
    return 0;
}
