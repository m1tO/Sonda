// PROVA DEL NOVE: llama.cpp legge lo stesso vettore che legge PyTorch?
//
// Carica il modello (file .gguf), passa una frase, e si ferma all'uscita dello
// strato scelto ("l_out-N" nel grafo di llama.cpp = resid_post in app.py).
// Salva i vettori di tutti i token in un file binario che Python confronta.
//
// Uso: prova_strato.exe modello.gguf 14 "frase" uscita.bin

#include "llama.h"
#include "ggml.h"
#include "ggml-backend.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct {
    char nome[64];   // "l_out-14"
    float *dati;     // n_embd x n_token
    int n_embd;
    int n_token;     // quanti token abbiamo raccolto finora
} Cattura;

// llama.cpp chiama questa funzione per ogni pezzo del calcolo.
// ask=true : "ti interessa questo tensore?"  ask=false : "eccolo, calcolato".
static bool gancio(struct ggml_tensor *t, bool ask, void *ud) {
    Cattura *c = (Cattura *)ud;
    if (ask) return strcmp(t->name, c->nome) == 0;
    if (strcmp(t->name, c->nome) != 0 || t->type != GGML_TYPE_F32) return true;
    int n = (int)t->ne[1];
    ggml_backend_tensor_get(t, c->dati + (size_t)c->n_token * c->n_embd, 0, ggml_nbytes(t));
    c->n_token += n;
    return true;
}

static void zitto(enum ggml_log_level l, const char *s, void *u) { (void)u; if (l >= GGML_LOG_LEVEL_ERROR) fputs(s, stderr); }

int main(int argc, char **argv) {
    if (argc < 5) { fprintf(stderr, "uso: %s modello.gguf strato \"frase\" uscita.bin\n", argv[0]); return 1; }
    const char *percorso = argv[1];
    int strato = atoi(argv[2]);
    const char *frase = argv[3];

    llama_log_set(zitto, NULL);
    llama_backend_init();

    clock_t t0 = clock();
    struct llama_model_params mp = llama_model_default_params();
    struct llama_model *model = llama_model_load_from_file(percorso, mp);
    if (!model) { fprintf(stderr, "modello non caricato\n"); return 1; }
    const struct llama_vocab *vocab = llama_model_get_vocab(model);
    int n_embd = llama_model_n_embd(model);
    printf("modello: %d strati, vettori da %d numeri (caricato in %.1f s)\n",
           llama_model_n_layer(model), n_embd, (double)(clock() - t0) / CLOCKS_PER_SEC);

    llama_token tok[512];
    int n = llama_tokenize(vocab, frase, (int)strlen(frase), tok, 512, true, false);
    printf("token: %d ->", n);
    for (int i = 0; i < n; i++) {
        char p[64]; int k = llama_token_to_piece(vocab, tok[i], p, 63, 0, true); p[k > 0 ? k : 0] = 0;
        printf(" [%s]", p);
    }
    printf("\n");

    Cattura c = {0};
    snprintf(c.nome, sizeof c.nome, "l_out-%d", strato);
    c.n_embd = n_embd;
    c.dati = calloc((size_t)n * n_embd, sizeof(float));

    struct llama_context_params cp = llama_context_default_params();
    cp.n_ctx = 512; cp.n_batch = 512; cp.n_ubatch = 512;
    cp.cb_eval = gancio; cp.cb_eval_user_data = &c;
    struct llama_context *ctx = llama_init_from_model(model, cp);

    t0 = clock();
    if (llama_decode(ctx, llama_batch_get_one(tok, n)) != 0) { fprintf(stderr, "decode fallito\n"); return 1; }
    printf("passaggio nel modello: %.2f s, catturati %d token dallo strato %d\n",
           (double)(clock() - t0) / CLOCKS_PER_SEC, c.n_token, strato);

    FILE *f = fopen(argv[4], "wb");
    fwrite(&n, 4, 1, f); fwrite(&n_embd, 4, 1, f);
    fwrite(tok, 4, n, f);
    fwrite(c.dati, sizeof(float), (size_t)n * n_embd, f);
    fclose(f);

    llama_free(ctx); llama_model_free(model); llama_backend_free();
    return 0;
}
