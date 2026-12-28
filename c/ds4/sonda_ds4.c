// Collegamento binario via stdin/stdout, su SSH senza pseudo-terminale.
// Piattaforme little endian, float IEEE 754. La diagnostica va su stderr.
#include "ds4.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int contesto = 4096;
#define MAX_TESTO 131072
#define MAX_DIZ (32u << 20)

static int scrivi_dizionario(FILE *out, ds4_engine *e, int n) {
    unsigned char *buf = malloc(MAX_DIZ);
    if (!buf) return 1;
    uint32_t pos = 0;
    for (int i = 0; i < n; i++) {
        size_t len = 0;
        char *p = ds4_token_text(e, i, &len);
        if (!p || len > 65535 || pos + len + 4 > MAX_DIZ) {
            free(p); free(buf); return 1;
        }
        uint32_t info = (uint32_t)len | (ds4_token_is_stop(e, i) ? 65536u : 0u);
        memcpy(buf + pos, &info, 4); pos += 4;
        memcpy(buf + pos, p, len); pos += len;
        free(p);
    }
    const char *nome = ds4_engine_is_mistral5(e) ? ds4_engine_mistral5_model_id(e) : "DS4";
    uint32_t testa[] = {0x32444e53u, (uint32_t)n, pos, (uint32_t)contesto, (uint32_t)strlen(nome)}; // SND2
    int ok = fwrite(testa, sizeof testa, 1, out) == 1 &&
             fwrite(nome, testa[4], 1, out) == 1 &&
             fwrite(buf, pos, 1, out) == 1 && fflush(out) == 0;
    free(buf);
    return !ok;
}

// La domanda nel formato del modello, fino a subito prima della risposta. 1 = tutto bene.
static int domanda_chat(ds4_engine *e, const char *testo, int ragiona, ds4_tokens *t) {
    if (!ds4_engine_is_mistral5(e)) return 0;
    ds4_chat_begin(e, t);
    ds4_chat_append_message(e, t, "user", testo);
    int prima = t->len;
    ds4_tokenize_rendered_chat(e, ragiona ? "[THINK]" : "[THINK][/THINK]", t);
    return t->len == prima + (ragiona ? 1 : 2);
}

// Steering: 3 = misure, 4 = attivazioni di una domanda, 5 = direzioni, 6 = forza. Restituisce 0 se va avanti.
static int steering(FILE *out, ds4_engine *e, ds4_session *s, const uint32_t q[4], char *testo) {
    int32_t misure[2] = {ds4_session_sonda_blocks(s), ds4_engine_embd_dim(e)}, esito = 0;
    size_t n = (size_t)misure[0] * misure[1];
    if (q[2] || misure[0] < 0 || misure[1] < 1) return 1;
    if (q[3] == 3) return fwrite(misure, sizeof misure, 1, out) != 1 || fflush(out);
    if (q[3] == 6) {
        float forza; memcpy(&forza, &q[0], 4);
        if (q[1]) ds4_session_invalidate(s);
        esito = ds4_session_sonda_strength(s, forza);
        return fwrite(&esito, 4, 1, out) != 1 || fflush(out);
    }
    float *v = n ? malloc(n * sizeof *v) : NULL;
    if (!v) return 1;
    int male = 0;
    if (q[3] == 5) {
        male = q[0] != (uint32_t)misure[0] || q[1] != (uint32_t)misure[1] || fread(v, sizeof *v, n, stdin) != n;
        if (!male) esito = ds4_session_sonda_directions(s, v);
        n = 0;
    } else {
        char errore[512] = "";
        ds4_tokens t = {0};
        male = !q[0] || q[0] > MAX_TESTO || fread(testo, 1, q[0], stdin) != q[0] || memchr(testo, 0, q[0]) != NULL;
        if (!male) {
            testo[q[0]] = 0;
            male = !domanda_chat(e, testo, 0, &t);
        }
        if (!male && t.len < contesto) {
            memset(v, 0, n * sizeof *v);
            ds4_session_invalidate(s);
            esito = ds4_session_sonda_strength(s, 0) || ds4_session_sonda_capture(s, v) ||
                    ds4_session_sync(s, &t, errore, sizeof errore) ? -1 : t.len;
            ds4_session_sonda_capture(s, NULL);
            ds4_session_invalidate(s);
            if (esito < 0) fprintf(stderr, "Sonda DS4: %s\n", errore);
        }
        if (esito <= 0) n = 0;
        ds4_tokens_free(&t);
    }
    if (!male) male = fwrite(&esito, 4, 1, out) != 1 || fwrite(v, sizeof *v, n, out) != n || fflush(out);
    free(v);
    return male;
}

static int servi(FILE *out, ds4_engine *e, ds4_session *s, int n, float *logit) {
    if (scrivi_dizionario(out, e, n)) return 1;
    char testo[MAX_TESTO+1], errore[512];
    // Richiesta SND2: byte del prompt, numero di ID, byte della risposta, modalità.
    uint32_t q[4], id;
    while (fread(q, sizeof q, 1, stdin) == 1) {
        if (q[3] >= 3 && q[3] <= 6) {
            if (steering(out, e, s, q, testo)) return 1;
            continue;
        }
        if (q[0] > MAX_TESTO || q[2] > MAX_TESTO-q[0] || q[1] > 4096 || q[3] > 2 ||
            fread(testo, 1, q[0], stdin) != q[0] || memchr(testo, 0, q[0])) return 1;
        testo[q[0]] = 0;
        ds4_tokens t = {0};
        if (q[3] && !domanda_chat(e, testo, q[3] == 2, &t)) { ds4_tokens_free(&t); return 1; }
        // In modalità libera la tokenizzazione può attraversare il confine dei campi.
        char *risposta = testo + (q[3] ? 0 : q[0]);
        if (fread(risposta, 1, q[2], stdin) != q[2] || memchr(risposta, 0, q[2])) {
            ds4_tokens_free(&t); return 1;
        }
        risposta[q[2]] = 0;
        if (*testo) ds4_tokenize_text(e, testo, &t);
        for (uint32_t i = 0; i < q[1]; i++) {
            if (fread(&id, 4, 1, stdin) != 1 || id >= (uint32_t)n) {
                ds4_tokens_free(&t); return 1;
            }
            ds4_tokens_push(&t, (int)id);
        }
        int32_t usati = t.len;
        errore[0] = 0;
        if (usati <= 0 || usati >= contesto) usati = 0;
        else if (ds4_session_sync(s, &t, errore, sizeof errore) != 0 ||
                 ds4_session_copy_logits(s, logit, n) != n) {
            fprintf(stderr, "Sonda DS4: %s\n", errore);
            usati = -1;
        }
        int fallito = fwrite(&usati, 4, 1, out) != 1 ||
            (usati > 0 && fwrite(t.v, 4, usati, out) != (size_t)usati) ||
            (usati > 0 && fwrite(logit, sizeof(float), n, out) != (size_t)n) ||
            fflush(out);
        ds4_tokens_free(&t);
        if (fallito) return 1;
    }
    return ferror(stdin);
}

int main(int argc, char **argv) {
    if (argc != 2 || !strcmp(argv[1], "--help")) {
        fprintf(stderr, "Uso: sonda-ds4 modello.gguf < richieste > risposte\n");
        return argc == 2 ? 0 : 2;
    }
    FILE *out = fdopen(dup(STDOUT_FILENO), "wb");
    if (!out || dup2(STDERR_FILENO, STDOUT_FILENO) < 0) return 1;
    const char *ctx = getenv("SONDA_CTX");
    if (ctx) {
        long v = strtol(ctx, NULL, 10);
        if (v < 4096 || v > 32768) return 2;
        contesto = (int)v;
    }
    ds4_engine_options op = {
        .model_path = argv[1], .context_size = contesto, .placement_ctx_hint = contesto,
        .placement_session_count_hint = 1, .prefill_chunk = 512,
        .mtp_draft_tokens = 1, .mtp_margin = 3.0f,
#ifdef DS4_NO_GPU
        .backend = DS4_BACKEND_CPU,
#else
        .backend = DS4_BACKEND_CUDA,
#endif
    };
    ds4_engine *e = NULL;
    ds4_session *s = NULL;
    if (ds4_engine_open(&e, &op)) return 1;
    int n = ds4_engine_vocab_size(e), rc = 1;
    if (n > 0 && n <= 1048576 && !ds4_session_create(&s, e, contesto)) {
        float *logit = malloc((size_t)n * sizeof *logit);
        if (logit) rc = servi(out, e, s, n, logit);
        free(logit);
        ds4_session_free(s);
    }
    ds4_engine_close(e);
    fclose(out);
    return rc;
}
