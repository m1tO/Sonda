// Prova su un GGUF 1.7B e sul relativo SAE dello strato 14.
// Anche senza NVIDIA verifica il grafo dello SAE usando il backend CPU di ggml.
#include "motore.h"
#include "sae.h"
#include "ggml-backend.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc < 3) { fprintf(stderr, "Uso: prova_cuda modello.gguf layer14.sae.pt [--richiedi-cuda]\n"); return 1; }
    char errore[512];
    Motore *m = motore_apri(argv[1], errore, sizeof errore);
    if (!m) { puts(errore); return 1; }
    printf("Modello: %s\n", motore_calcolo(m));
    ggml_backend_dev_t dev = motore_gpu(m);
    if (argc > 3 && !strcmp(argv[3], "--richiedi-cuda") && !dev) return 2;
    if (!dev) dev = ggml_backend_dev_by_type(GGML_BACKEND_DEVICE_TYPE_CPU);
    printf("Grafo SAE: %s\n", ggml_backend_dev_name(dev));
    int tutti = motore_n_strati(m)+1;
    int piccolo = motore_strati_gpu(argv[1], (size_t)1 << 30);
    int medio = motore_strati_gpu(argv[1], (size_t)4 << 30);
    int grande = motore_strati_gpu(argv[1], (size_t)48 << 30);
    printf("Simulazione con 1, 4, 48 GiB liberi (uscita inclusa): %d, %d, %d\n", piccolo, medio, grande);
    if (piccolo || medio <= 0 || medio >= tutti || grande != tutti) return 3;
    Sae s;
    if (sae_apri(&s, argv[2])) { puts(s.errore); return 4; }
    if (s.d_model != motore_n_embd(m)) return 4;
    int32_t tok[512];
    int n = motore_tokenizza(m, "Oggi al mercato il tonno rosso costava 38 euro al chilo, una follia.", tok, 512);
    float *h = motore_leggi(m, tok, n, 14);
    if (!h || n < 3) return 5;
    int cpu[512*50], gpu[512*50];
    float a[512*50], b[512*50];
    sae_codifica_molti(&s, h, n, 50, cpu, a, NULL);
    if (!sae_attiva_gpu(&s, dev)) return 6;
    float *lotto = malloc((size_t)512 * s.d_model * sizeof(float));
    if (!lotto) return 7;
    for (int i = 0; i < 512; i++) memcpy(lotto + i*s.d_model, h + (i%n)*s.d_model, s.d_model*sizeof(float));
    int lunghezze[] = {1, n, 512, 512, n};
    for (int giro = 0; giro < 5; giro++) {
        int nt = lunghezze[giro];
        sae_codifica_molti(&s, lotto, nt, 50, gpu, b, NULL);
        if (!s.gpu) return 7;
        int comuni = 0;
        float peggio = 0;
        for (int t = 0; t < nt; t++) for (int i = 50*(t%n); i < 50*(t%n)+50; i++) {
            for (int j = 50*t; j < 50*t+50; j++) if (cpu[i] == gpu[j]) {
                if (!isfinite(b[j])) return 8;
                comuni++;
                float e = fabsf(a[i]-b[j]) / (1 + fabsf(a[i]));
                if (e > peggio) peggio = e;
                break;
            }
        }
        printf("Lotto %d: %d/%d feature comuni, errore relativo normalizzato massimo %.6f\n", nt, comuni, 50*nt, peggio);
        if (comuni < nt * 49 || peggio > 0.02f) return 9;
    }
    free(lotto); free(h); sae_chiudi(&s); motore_chiudi(m);
    return 0;
}
