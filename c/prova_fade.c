// gcc -Wall -O2 prova_fade.c -lm -o prova_fade
#include "steering.h"
#include <assert.h>
#include <stdio.h>

static void vicino(float a, float b) { assert(fabsf(a - b) < 1e-5f); }

int main(void) {
    float zero[] = {0, 0}, err[] = {NAN, 1}, d[] = {3, 4};
    assert(!direzione_unitaria(zero, 2));
    assert(!direzione_unitaria(err, 2));
    assert(direzione_unitaria(d, 2));
    vicino(d[0], .6f); vicino(d[1], .8f);
    // Due righe opposte. Il residuo ortogonale resta uguale.
    float h[] = {7, 1, -7, -1};
    attenua_direzione(h, 2, 2, d, .65f);
    vicino(h[0], 5.05f); vicino(h[1], -1.6f);
    vicino(h[2], -5.05f); vicino(h[3], 1.6f);
    // Nessuna componente iniziale. L'attenuazione lascia il vettore fermo,
    // mentre l'aggiunta agisce su tutte le righe del prompt.
    float asse[] = {1, 0}, righe[] = {0, 3, 0, -4};
    attenua_direzione(righe, 2, 2, asse, -.65f);
    vicino(righe[0], 0); vicino(righe[2], 0);
    aggiungi_direzione(righe, 2, 2, asse, forza_iniziale(95, 0, 12));
    vicino(righe[0], 95); vicino(righe[2], 95);
    vicino(righe[1], 3); vicino(righe[3], -4);
    aggiungi_direzione(righe, 1, 2, asse, forza_iniziale(95, 12, 12));
    vicino(righe[0], 95);
    float v[] = {3, 4};
    attenua_direzione(v, 1, 2, d, -.5f);
    vicino(v[0], 4.5f); vicino(v[1], 6);
    attenua_direzione(v, 1, 2, d, 1);
    vicino(v[0], 0); vicino(v[1], 0);
    vicino(forza_iniziale(.65f, 0, 12), .65f);
    vicino(forza_iniziale(.65f, 6, 12), .325f);
    vicino(forza_iniziale(.65f, 11, 12), .65f/12);
    for (int i = 12; i < 500; i++) assert(forza_iniziale(.65f, i, 12) == 0);
    vicino(forza_iniziale(-.6f, 1, 3), -.4f);
    assert(forza_iniziale(.65f, 0, 0) == 0);
    // DwarfStar: A = (3,4), B = (0,2). La differenza (3,2) perde la parte lungo B e resta (1,0).
    double sa[] = {6, 8}, sb[] = {0, 4}; float w[2];
    assert(direzione_dwarfstar(sa, sb, 2, 2, w));
    vicino(w[0], 1); vicino(w[1], 0);
    assert(!direzione_dwarfstar(sa, sa, 2, 2, w));
    puts("Aggiunta, proiezione e decadimento verificati.");
}
