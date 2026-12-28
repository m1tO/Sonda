// Interventi sulla direzione dello strato. Il prompt ha passo 0,
// il primo token già prodotto ha passo 1, e così via.
#pragma once
#include <math.h>

static inline int direzione_unitaria(float *v, int d) {
    double q = 0;
    for (int i = 0; i < d; i++) q += (double)v[i] * v[i];
    if (!(q > 0) || !isfinite(q)) return 0;
    double norma = sqrt(q);
    for (int i = 0; i < d; i++) v[i] = (float)(v[i] / norma);
    return 1;
}

// Come build_direction.py di DwarfStar: differenza delle medie (A meno B) a lunghezza 1, poi si toglie
// la parte che punta come la media di B (le domande di controllo) e si riporta a lunghezza 1.
static inline int direzione_dwarfstar(const double *somma_a, const double *somma_b, int n, int d, float *v) {
    double qb = 0, dot = 0;
    for (int i = 0; i < d; i++) { v[i] = (float)((somma_a[i] - somma_b[i]) / n); qb += somma_b[i] * somma_b[i]; }
    if (!direzione_unitaria(v, d)) return 0;
    if (!(qb > 0)) return 1;
    double nb = sqrt(qb);
    for (int i = 0; i < d; i++) dot += v[i] * (somma_b[i] / nb);
    for (int i = 0; i < d; i++) v[i] -= (float)(dot * (somma_b[i] / nb));
    return direzione_unitaria(v, d);
}

static inline float forza_iniziale(float forza, int passo, int durata) {
    return passo >= durata ? 0 : forza * ((float)(durata - passo) / durata);
}

// La somma può introdurre il segnale anche se la proiezione iniziale è zero.
static inline void aggiungi_direzione(float *h, int n, int d, const float *dir, float forza) {
    if (forza == 0) return;
    for (int t = 0; t < n; t++, h += d)
        for (int i = 0; i < d; i++) h[i] += forza * dir[i];
}

static inline void attenua_direzione(float *h, int n, int d, const float *dir, float forza) {
    if (forza == 0) return;
    for (int t = 0; t < n; t++, h += d) {
        double dot = 0;
        for (int i = 0; i < d; i++) dot += (double)h[i] * dir[i];
        float delta = (float)(forza * dot);
        for (int i = 0; i < d; i++) h[i] -= delta * dir[i];
    }
}
