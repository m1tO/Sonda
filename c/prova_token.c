// Prove senza modelli. gcc -Wall -O2 prova_token.c -o prova_token -lm
#include "campionamento.h"
#include <assert.h>
#include <stdio.h>
static void vicino(double a, double b) { assert(fabs(a-b) < 1e-6); }

int main(void) {
    Candidato c[6];
    float logits[] = {logf(.02f), 0, logf(.1f), -INFINITY, NAN, logf(.1f)};
    assert(ordina_logit(c, logits, 6) == 4);
    assert(c[0].id == 1 && c[1].id == 2 && c[2].id == 5 && c[3].id == 0);
    Distribuzione d = distribuisci(c, 6, 1, .05, .005);
    vicino(d.somma, 1.22);
    assert(d.ramo[0].n == 3 && d.ramo[1].n == 4);
    int righe[8];
    assert(riga_con_cutoff(righe,2,6,&d)==2 && righe[0]==2 && righe[1]==-1);
    assert(riga_con_cutoff(righe,3,6,&d)==2 && righe[0]==3 && righe[1]==-2);
    assert(riga_con_cutoff(righe,3,4,&d)==1);
    Distribuzione inv=distribuisci(c,6,1,.005,.05);
    assert(riga_con_cutoff(righe,2,6,&inv)==2 && righe[1]==-2);
    assert(riga_con_cutoff(righe,3,6,&inv)==2 && righe[1]==-1);
    vicino(d.ramo[0].somma, 1.2);
    vicino(d.ramo[1].somma, 1.22);
    assert(estrai_indice(c, d.ramo[0], 0) == 0);
    assert(estrai_indice(c, d.ramo[0], .99) == 2);
    assert(estrai_indice(c, d.ramo[1], .99) == 3);
    d = distribuisci(c, 6, 0, 0, 0);
    assert(riga_con_cutoff(righe,0,6,&d)==2 && righe[1]==-3);
    vicino(d.bit, 0); assert(d.ramo[0].n == 1 && d.ramo[1].n == 1);
    d = distribuisci(c, 6, .5, .05, .005);
    vicino(c[1].peso, .01); assert(d.ramo[0].n == 1 && d.ramo[1].n == 3);
    d = distribuisci(c, 6, 1, 0, 0);
    assert(d.ramo[0].n == 4 && d.ramo[1].n == 4);
    vicino(d.ramo[0].somma, d.somma);
    vicino(d.ramo[1].somma, d.somma);
    d = distribuisci(c, 6, 1, 1, 0);
    assert(d.ramo[0].n == 1 && d.ramo[1].n == 4);
    float pari[4] = {5000,5000,5000,5000};
    ordina_logit(c, pari, 4);
    d = distribuisci(c, 4, 1, 1, 0);
    vicino(d.bit, 2); assert(d.ramo[0].n == 4);
    puts("OK: ordine, pari merito, logit non finiti, entropia, temperature, filtri e cutoff A/B ed estrazione");
    return 0;
}
