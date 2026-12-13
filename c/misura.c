// Legge piu' strati su piu' frasi in un colpo solo e salva tutto in un file.
// Serve a confrontare lo stesso modello in versioni diverse (bf16 contro compresso).
// Uso: misura.exe modello.gguf frasi.txt uscita.bin 12 24 36
#include "llama.h"
#include "ggml.h"
#include "ggml-backend.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#define MAXL 8
typedef struct { int strati[MAXL], n_strati, n_embd, n_tok; float *dati[MAXL]; } Cattura;

static bool gancio(struct ggml_tensor *t, bool ask, void *ud) {
    Cattura *c = ud;
    int l = -1;
    if (strncmp(t->name, "l_out-", 6) == 0) { int s = atoi(t->name + 6); for (int i = 0; i < c->n_strati; i++) if (c->strati[i] == s) l = i; }
    if (ask) return l >= 0;
    if (l >= 0) ggml_backend_tensor_get(t, c->dati[l], 0, (size_t)t->ne[1] * c->n_embd * sizeof(float));
    return true;
}
static void zitto(enum ggml_log_level l, const char *s, void *u) { (void)u; if (l >= GGML_LOG_LEVEL_ERROR) fputs(s, stderr); }

int main(int argc, char **argv) {
    llama_log_set(zitto, NULL); llama_backend_init();
    LARGE_INTEGER fq, t0, t1; QueryPerformanceFrequency(&fq); QueryPerformanceCounter(&t0);
    struct llama_model *m = llama_model_load_from_file(argv[1], llama_model_default_params());
    if (!m) return 1;
    const struct llama_vocab *v = llama_model_get_vocab(m);
    Cattura c = {0}; c.n_embd = llama_model_n_embd(m);
    for (int i = 4; i < argc && c.n_strati < MAXL; i++) c.strati[c.n_strati++] = atoi(argv[i]);
    struct llama_context_params cp = llama_context_default_params();
    cp.n_ctx = 512; cp.n_batch = 512; cp.n_ubatch = 512; cp.cb_eval = gancio; cp.cb_eval_user_data = &c;
    struct llama_context *ctx = llama_init_from_model(m, cp);
    FILE *fi = fopen(argv[2], "rb"), *fo = fopen(argv[3], "wb");
    fwrite(&c.n_strati, 4, 1, fo); fwrite(c.strati, 4, c.n_strati, fo); fwrite(&c.n_embd, 4, 1, fo);
    char riga[2048]; int nf = 0;
    while (fgets(riga, sizeof riga, fi)) {
        riga[strcspn(riga, "\r\n")] = 0;
        if (!riga[0]) continue;
        llama_token tok[512]; int n = llama_tokenize(v, riga, (int)strlen(riga), tok, 512, true, false);
        for (int l = 0; l < c.n_strati; l++) c.dati[l] = calloc((size_t)n * c.n_embd, sizeof(float));
        llama_memory_clear(llama_get_memory(ctx), true);
        LARGE_INTEGER a, b; QueryPerformanceCounter(&a);
        llama_decode(ctx, llama_batch_get_one(tok, n));
        QueryPerformanceCounter(&b);
        fprintf(stderr, "frase %d: %d token in %.2f s\n", ++nf, n, (double)(b.QuadPart - a.QuadPart) / fq.QuadPart);
        fwrite(&n, 4, 1, fo); fwrite(tok, 4, n, fo);
        for (int l = 0; l < c.n_strati; l++) { fwrite(c.dati[l], sizeof(float), (size_t)n * c.n_embd, fo); free(c.dati[l]); }
    }
    fclose(fo); fclose(fi);
    QueryPerformanceCounter(&t1);
    fprintf(stderr, "totale %.1f s\n", (double)(t1.QuadPart - t0.QuadPart) / fq.QuadPart);
    return 0;
}
