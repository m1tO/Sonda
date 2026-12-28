// Il "motore": llama.cpp visto dalla finestra. Tre cose sole:
//  1. leggere il vettore di ogni token all'uscita di uno strato (resid_post)
//  2. generare testo
//  3. generare con uno "steering" (una modifica delle attivazioni di uno strato)
#pragma once
#include <stdint.h>
#include <stddef.h>

typedef struct Motore Motore;

Motore *motore_apri(const char *percorso_gguf, char *errore, int n_errore);
// Avanzamento del prossimo motore_apri: x da 0 a 1 mentre legge i pesi, poi -1 (prepara i contesti).
// Si chiama dal thread che carica. Se CUDA non basta, si riparte da 0 sulla CPU.
typedef void (*MotoreAvanza)(float x, void *ud);
void motore_avanzamento(MotoreAvanza fn, void *ud);
void    motore_chiudi(Motore *m);

int  motore_n_strati(const Motore *m);
int  motore_n_embd(const Motore *m);
const char *motore_descrizione(const Motore *m);

// Testo -> token. Restituisce quanti (al massimo max).
int  motore_tokenizza(Motore *m, const char *testo, int32_t *tok, int max);
// Il pezzo di testo di un token, in UTF-8 (puo' essere mezzo carattere). Restituisce i byte.
int  motore_pezzo(Motore *m, int32_t tok, char *buf, int n);

// Token Explorer. Il puntatore ai logit resta valido fino al prossimo decode.
int motore_vocabolario(const Motore *m);
int motore_fine(const Motore *m, int32_t id);
int motore_voce(const Motore *m, int32_t id, char *buf, int cap);
int motore_contesto(void);
const int32_t *motore_input(Motore *m);
const float *motore_prevedi(Motore *m, const char *prompt, const int32_t *scelte,
                            int n_scelte, int *usati);

// Fa passare i token nel modello e restituisce i vettori dello strato:
// n_tok x n_embd numeri (da liberare con free). NULL se qualcosa va storto.
float *motore_leggi(Motore *m, const int32_t *tok, int n_tok, int strato);

// Generazione. vettore = NULL: modello originale; altrimenti n_embd numeri sommati
// all'uscita di `strato` su ogni token (strato >= 1).
// temperatura 0 = sempre la parola piu' probabile (come app.py).
// su_pezzo riceve il testo man mano (UTF-8 completo); stop != 0 interrompe.
typedef void (*MotorePezzo)(const char *testo, void *ud);
int motore_genera(Motore *m, const char *prompt, int strato, const float *vettore,
                  int max_nuovi, float temperatura, uint32_t seme, float penalita,
                  MotorePezzo su_pezzo, void *ud, volatile int *stop);

// Qwen3 post-addestrato: turno utente e apertura assistente con enable_thinking=false.
int motore_tokenizza_qwen3(Motore *m, const char *testo, int32_t *tok, int max);
int motore_genera_qwen3(Motore *m, const char *prompt, int strato, const float *vettore,
                         int max_nuovi, float temperatura, uint32_t seme, float penalita,
                         MotorePezzo su_pezzo, void *ud, volatile int *stop);

// Modifica dei vettori all'uscita di `strato` durante le prossime generazioni (fn = NULL: nessuna).
// fn riceve n_tok vettori consecutivi da n_embd numeri e puo' cambiarli; pos0 = posizione del primo.
typedef void (*MotoreModifica)(float *h, int n_tok, int n_embd, int pos0, void *ud);
void motore_modifica(Motore *m, int strato, MotoreModifica fn, void *ud);

// Per una sola generazione. dir è unitaria, rimane valida fino al ritorno di motore_genera.
// L'intero prompt usa la forza iniziale. Dopo durata token l'intervento si disattiva.
// SOMMA usa l'ampiezza assoluta, PROIEZIONE la frazione della componente da togliere.
typedef enum { MOTORE_SOMMA, MOTORE_PROIEZIONE } MotoreOperazione;
void motore_direzione(Motore *m, int strato, const float *dir, MotoreOperazione op, float forza, int durata);

// Steering di DwarfStar (github.com/antirez/ds4): a ogni strato da `da` ad `a`, h -= forza * (h·d) d, con
// la direzione di quello strato (dirs = n_strati x n_embd, righe unitarie; una riga di zeri salta lo strato).
// Prompt e inizio della risposta a forza piena, poi a zero in `durata` token; durata 0 = forza costante.
void motore_dwarfstar(Motore *m, int da, int a, const float *dirs, float forza, int durata);

// Somma in `somme` (n_strati x n_embd) il vettore dell'ultimo token, all'uscita degli strati da..a.
int motore_leggi_fascia(Motore *m, const int32_t *tok, int n_tok, int da, int a, double *somme);

// Come --inject di DwarfStar: le prossime generazioni cominciano la risposta con questo testo, letto
// insieme al prompt. Il testo deve restare valido; NULL per toglierlo.
void motore_inizio(Motore *m, const char *testo);

// Domanda a un modello "istruito" (col suo formato di conversazione), risposta senza caso
// (temperatura 0) in out. Restituisce i token prodotti, -1 se il modello non ha un formato.
int motore_chat(Motore *m, const char *domanda, int max_nuovi, char *out, int n_out, volatile int *stop);

// Configurazione effettiva del modello e dispositivo da riusare per lo SAE.
struct ggml_backend_device;
const char *motore_calcolo(const Motore *m);
int motore_blocchi_gpu(const Motore *m); // comprende anche l'uscita se sulla GPU
struct ggml_backend_device *motore_gpu(const Motore *m);
int motore_strati_gpu(const char *percorso, size_t libera);
const char *motore_processore(void);
