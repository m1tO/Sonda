// I candidati sono ordinati una volta per passo. I cursori riusano i logit.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stdlib.h>

typedef struct { int32_t id; float logit; double peso; } Candidato;
typedef struct { int n; double somma; } Filtro;
typedef struct { double somma, bit; Filtro ramo[2]; } Distribuzione;

static int ordine_logit(const void *av, const void *bv) {
    const Candidato *a = av, *b = bv;
    if (a->logit != b->logit) return a->logit > b->logit ? -1 : 1;
    return (a->id > b->id) - (a->id < b->id);
}

static int ordina_logit(Candidato *c, const float *logit, int n) {
    int validi = 0;
    for (int i = 0; i < n; i++) {
        c[i] = (Candidato){i, isfinite(logit[i]) ? logit[i] : -INFINITY, 0};
        validi += isfinite(logit[i]) != 0;
    }
    if (validi) qsort(c, n, sizeof *c, ordine_logit);
    return validi;
}

// Pesi relativi al massimo. Top-P usa la massa dopo Top-K, prima di Min-P.
// L'entropia riguarda l'intero vocabolario alla temperatura selezionata.
static Distribuzione distribuisci(Candidato *c, int n, double t, double min_a,
                                  double min_b, int k, double top_p) {
    Distribuzione d = {0};
    if (n <= 0 || !isfinite(c[0].logit)) return d;
    if (k <= 0 || k > n) k = n;
    double massa = 0, momento = 0;
    for (int i = 0; i < n; i++) {
        double x = t > 0 ? ((double)c[i].logit - c[0].logit) / t : 0;
        double w = t > 0 ? exp(x) : (i == 0);
        c[i].peso = w;
        if (!w) continue;
        d.somma += w;
        momento += w * x;
        if (i < k) massa += w;
    }
    d.bit = (log(d.somma) - momento / d.somma) / log(2.0);
    for (int j = 0; j < 2; j++) {
        Filtro *f = &d.ramo[j];
        double soglia = j ? min_b : min_a;
        for (int i = 0; i < k; i++) {
            if (c[i].peso <= 0 || c[i].peso < soglia) break;
            f->somma += c[i].peso;
            f->n++;
            if (top_p > 0 && top_p < 1 && f->somma >= top_p * massa) break;
        }
    }
    return d;
}

// Indice nella lista, non ID del token. u e' uniforme in [0,1).
static int estrai_indice(const Candidato *c, Filtro f, double u) {
    double r = u * f.somma;
    for (int i = 0; i < f.n; i++) {
        r -= c[i].peso;
        if (r < 0) return i;
    }
    return f.n - 1;
}

// Gli indici reali partono da zero. Le righe negative sono separatori,
// con una maschera per i due profili. Servono al massimo due posti extra.
static int riga_con_cutoff(int *dest, int indice, int vocabolario, const Distribuzione *d) {
    dest[0] = indice;
    int rango = indice + 1;
    if (rango == vocabolario) return 1;
    int mask = (rango == d->ramo[0].n) | ((rango == d->ramo[1].n) << 1);
    if (!mask) return 1;
    dest[1] = -mask;
    return 2;
}
