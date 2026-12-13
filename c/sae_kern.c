// I due cicli che fanno quasi tutto il lavoro dello SAE. Questo file viene compilato tre volte
// (AVX-512, AVX2, base) con nomi diversi; sae.c sceglie all'avvio quello che il processore supporta.
#define CAT2(a, b) a##b
#define CAT(a, b) CAT2(a, b)
#define NOME(f) CAT(f, SUFFISSO)

// p[i] += x * w[i]
void NOME(sae_axpy)(float *restrict p, const float *restrict w, float x, int n) {
    for (int i = 0; i < n; i++) p[i] += x * w[i];
}
// somma di w[i] * h[i]
float NOME(sae_dot)(const float *restrict w, const float *restrict h, int n) {
    float a = 0;
    for (int i = 0; i < n; i++) a += w[i] * h[i];
    return a;
}
