// Sostituto deterministico del modello per verificare il protocollo senza GPU.
// Compilare con sonda_ds4.c e ds4.h senza collegare il motore.
#include "ds4.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>

static int stato;
int ds4_engine_open(ds4_engine **e, const ds4_engine_options *o) {
    (void)o; *e = (ds4_engine *)&stato; return 0;
}
void ds4_engine_close(ds4_engine *e) { (void)e; }
int ds4_engine_vocab_size(ds4_engine *e) { (void)e; return 151936; }
int ds4_session_create(ds4_session **s, ds4_engine *e, int ctx) {
    assert(ctx == 4096); *s = (ds4_session *)e; return 0;
}
void ds4_session_free(ds4_session *s) { (void)s; }
char *ds4_token_text(ds4_engine *e, int i, size_t *n) {
    (void)e;
    char *t = strdup(i == 0 ? " Roma" : i == 1 ? " Milano" : i == 2 ? "\xC3" :
                     i == 3 ? "\xA8" : i == 4 ? "<eos>" : "x");
    *n = strlen(t); return t;
}
bool ds4_token_is_stop(ds4_engine *e, int i) { (void)e; return i == 4; }
void ds4_tokens_push(ds4_tokens *t, int token) { if (!t->v) t->v = calloc(4106, sizeof(int)); t->v[t->len++] = token; }
void ds4_tokens_free(ds4_tokens *t) { free(t->v); }
void ds4_tokenize_text(ds4_engine *e, const char *testo, ds4_tokens *t) {
    (void)e; assert(*testo);
    ds4_tokens_push(t, 123);
}
const char *ds4_engine_mistral5_model_id(ds4_engine *e) { (void)e; return "Simulatore Mistral"; }
bool ds4_engine_is_mistral5(ds4_engine *e) { (void)e; return true; }
void ds4_chat_begin(ds4_engine *e, ds4_tokens *t) { (void)e; ds4_tokens_push(t, 50); }
void ds4_chat_append_message(ds4_engine *e, ds4_tokens *t, const char *role, const char *text) {
    assert(!strcmp(role, "user"));
    ds4_tokens_push(t, 51); ds4_tokenize_text(e,text,t); ds4_tokens_push(t, 52);
}
void ds4_tokenize_rendered_chat(ds4_engine *e, const char *text, ds4_tokens *t) {
    (void)e;
    ds4_tokens_push(t, 53);
    if (!strcmp(text, "[THINK][/THINK]")) ds4_tokens_push(t, 54);
    else assert(!strcmp(text, "[THINK]"));
}
int ds4_session_sync(ds4_session *s, const ds4_tokens *t, char *err, size_t n) {
    (void)s; (void)err; (void)n;
    stato = t->len > 1 && t->v[t->len-1]<5 ? (t->v[t->len-1]+1)%5 : 0;
    return 0;
}
int ds4_session_copy_logits(ds4_session *s, float *out, int n) {
    (void)s;
    for (int i = 0; i < n; i++) out[i] = i == stato ? 10 : i == 1 ? 7 : -20;
    return n;
}
