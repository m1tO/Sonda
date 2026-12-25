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

static int ds_alias_valido(const wchar_t *alias) {
    return *alias && *alias != L'-' && wcslen(alias) <= 80 &&
        wcsspn(alias, L"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-") == wcslen(alias);
}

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

static int ds_apri(CanaleDS4 *d, const wchar_t *alias, unsigned char **diz, uint32_t *len) {
    if (!ds_alias_valido(alias)) return 0;
    wchar_t cmd[1024], exe[MAX_PATH];
    if (!GetSystemDirectoryW(exe, MAX_PATH - 40)) return 0;
    wcscat(exe, L"\\OpenSSH\\ssh.exe");
    swprintf(cmd, 1024, L"ssh.exe -T -o BatchMode=yes -o StrictHostKeyChecking=yes "
        L"-o ConnectTimeout=12 -o ServerAliveInterval=15 -o ServerAliveCountMax=3 "
        L"-o ClearAllForwardings=yes %ls \"cd ~/ds4 && exec ./sonda-ds4 ./ds4flash.gguf\"", alias);
    return ds_processo(d, exe, cmd) && ds_dizionario(d, diz, len);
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
