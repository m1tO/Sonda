// Client binario di sonda-ds4. Un solo processo ssh per la sessione.
// I prompt non entrano nella riga di comando, neppure sul server.
#pragma once
#include <windows.h>
#include <stdint.h>

typedef struct {
    HANDLE processo, invio, ricezione;
    int n, contesto;
    char modello[128];
    float *logit;
    volatile LONG annulla;
} CanaleDS4;

static void ds_chiudi(CanaleDS4 *d) {
    if (d->invio) CloseHandle(d->invio);
    if (d->ricezione) CloseHandle(d->ricezione);
    if (d->processo) {
        if (WaitForSingleObject(d->processo, 250) == WAIT_TIMEOUT)
            TerminateProcess(d->processo, 1);
        CloseHandle(d->processo);
    }
    free(d->logit);
    d->logit = NULL;
    d->n = 0;
    d->processo = d->invio = d->ricezione = NULL;
}

static int ds_leggi(CanaleDS4 *d, void *p, DWORD n) {
    ULONGLONG limite = GetTickCount64() + 300000;
    while (n) {
        DWORD disp = 0, k = 0;
        if (d->annulla || GetTickCount64() > limite ||
            !PeekNamedPipe(d->ricezione, NULL, 0, NULL, &disp, NULL)) return 0;
        if (!disp) { Sleep(2); continue; }
        if (!ReadFile(d->ricezione, p, disp < n ? disp : n, &k, NULL) || !k) return 0;
        p = (char *)p + k; n -= k;
    }
    return 1;
}

static int ds_invia(CanaleDS4 *d, const void *p, DWORD n) {
    while (n) {
        DWORD k;
        if (d->annulla || !WriteFile(d->invio, p, n, &k, NULL) || !k) return 0;
        p = (const char *)p + k; n -= k;
    }
    return 1;
}

#include "server_ssh.h"

static int ds_processo(CanaleDS4 *d, const wchar_t *exe, wchar_t *cmd) {
    SECURITY_ATTRIBUTES sa = {sizeof sa, NULL, TRUE};
    STARTUPINFOW si = {sizeof si};
    PROCESS_INFORMATION pi = {0};
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdError = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, NULL);
    int ok = CreatePipe(&si.hStdInput, &d->invio, &sa, 160*1024) &&
             CreatePipe(&d->ricezione, &si.hStdOutput, &sa, 1024*1024) &&
             SetHandleInformation(d->invio, HANDLE_FLAG_INHERIT, 0) &&
             SetHandleInformation(d->ricezione, HANDLE_FLAG_INHERIT, 0) &&
             CreateProcessW(exe, cmd, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
    if (si.hStdInput) CloseHandle(si.hStdInput);
    if (si.hStdOutput) CloseHandle(si.hStdOutput);
    if (si.hStdError != INVALID_HANDLE_VALUE) CloseHandle(si.hStdError);
    if (!ok) return 0;
    d->processo = pi.hProcess; CloseHandle(pi.hThread);
    return 1;
}

static int ds_dizionario(CanaleDS4 *d, unsigned char **diz, uint32_t *len) {
    uint32_t h[5];
    if (!ds_leggi(d, h, sizeof h) || h[0] != 0x32444e53u || !h[1] ||
        h[3] < 4096 || h[3] > 32768 || h[1] > 1048576 || h[2] < 4*h[1] || h[2] > (32u << 20)) return 0;
    if (!h[4] || h[4]>=sizeof d->modello || !ds_leggi(d,d->modello,h[4])) return 0;
    d->modello[h[4]]=0;
    d->contesto = h[3]; d->n = (int)h[1]; *len = h[2];
    d->logit = malloc(h[1] * sizeof(float));
    *diz = malloc(h[2]);
    return d->logit && *diz && ds_leggi(d, *diz, h[2]);
}

static int ds_apri(CanaleDS4 *d, const ServerSSH *server, unsigned char **diz, uint32_t *len) {
    if (!ssh_valido(server)) return 0;
#ifdef DS_SIMULATORE   // solo per le prove: il simulatore in WSL al posto del Pod
    wchar_t finto[1024], wsl[MAX_PATH];
    GetSystemDirectoryW(wsl, MAX_PATH-16); wcscat(wsl, L"\\wsl.exe");
    swprintf(finto, 1024, L"wsl.exe -d Ubuntu-24.04 --exec %ls prova", _wgetenv(L"SONDA_SIMULATORE"));
    return ds_processo(d, wsl, finto) && ds_dizionario(d, diz, len);
#endif
    wchar_t cmd[SSH_CMD], exe[MAX_PATH];
    if (!ssh_comando(server,0,exe,cmd)) return 0;
    return ds_processo(d, exe, cmd) && ds_dizionario(d, diz, len);
}

// Richieste dello steering (modalità da 3 a 6). Un programma di prima chiude il canale alla prima.
static int ds_chiedi(CanaleDS4 *d, uint32_t a, uint32_t b, uint32_t modo) {
    uint32_t q[] = {a, b, 0, modo};
    return ds_invia(d, q, sizeof q);
}
static int ds_misure(CanaleDS4 *d, int *strati, int *larghezza) {
    int32_t r[2];
    if (!ds_chiedi(d, 0, 0, 3) || !ds_leggi(d, r, sizeof r) || r[0] < 0 || r[0] > 512 || r[1] < 1 || r[1] > 65536) return 0;
    *strati = r[0]; *larghezza = r[1];
    return 1;
}
// Il residuale dell'ultimo token prima della risposta, strato per strato. 0 = testo troppo lungo, -1 = canale rotto.
static int ds_attivazioni(CanaleDS4 *d, const char *testo, float *righe, size_t n) {
    uint32_t k = (uint32_t)strlen(testo);
    int32_t esito;
    if (!k || k > 131072) return 0;
    if (!ds_chiedi(d, k, 0, 4) || !ds_invia(d, testo, k) || !ds_leggi(d, &esito, 4) || esito < 0) return -1;
    if (!esito) return 0;
    return ds_leggi(d, righe, (DWORD)(n * sizeof(float))) ? 1 : -1;
}
static int ds_direzioni(CanaleDS4 *d, const float *dirs, int strati, int larghezza) {
    int32_t esito;
    return ds_chiedi(d, strati, larghezza, 5) && ds_invia(d, dirs, (DWORD)((size_t)strati * larghezza * sizeof(float))) &&
        ds_leggi(d, &esito, 4) && !esito;
}
// da_capo: dimentica il testo letto finora, così il prossimo prompt si rilegge tutto con la forza nuova.
static int ds_forza(CanaleDS4 *d, float forza, int da_capo) {
    uint32_t bit; int32_t esito;
    memcpy(&bit, &forza, 4);
    return ds_chiedi(d, bit, da_capo, 6) && ds_leggi(d, &esito, 4) && !esito;
}

static const float *ds_prevedi(CanaleDS4 *d, const char *testo, const char *risposta, int modo,
                               const int32_t *ids, int n, int *usati, int32_t *input) {
    uint32_t q[] = {(uint32_t)strlen(testo), (uint32_t)n, (uint32_t)strlen(risposta), (uint32_t)modo};
    int32_t esito = -1;
    *usati = -1;
    if (q[0] > 131072 || q[2] > 131072-q[0] || q[1] > 4096 || q[3] > 2 ||
        !ds_invia(d, q, sizeof q) || !ds_invia(d, testo, q[0]) || !ds_invia(d, risposta, q[2]) ||
        !ds_invia(d, ids, n*4) || !ds_leggi(d, &esito, 4)) return NULL;
    *usati = esito;
    if (esito < 1 || esito >= d->contesto || !ds_leggi(d, input, esito*4) ||
        !ds_leggi(d, d->logit, d->n*4)) return NULL;
    for (int i=0; i<esito; i++) if ((uint32_t)input[i] >= (uint32_t)d->n) return NULL;
    return d->logit;
}
