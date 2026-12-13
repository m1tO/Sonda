#include "scarica.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>
#include <winhttp.h>

static void a_wide(const char *s, wchar_t *w, int n) { MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n); }

int scarica_file(const char *url, const char *dest, ScaricaProgresso prog, void *ud, char *errore, int n_errore) {
    wchar_t wurl[2048], host[256], percorso[2048];
    a_wide(url, wurl, 2048);
    URL_COMPONENTS uc = {0};
    uc.dwStructSize = sizeof uc;
    uc.lpszHostName = host; uc.dwHostNameLength = 256;
    uc.lpszUrlPath = percorso; uc.dwUrlPathLength = 2048;
    if (!WinHttpCrackUrl(wurl, 0, 0, &uc)) { snprintf(errore, n_errore, "indirizzo non valido"); return -1; }

    char parte[1024]; snprintf(parte, sizeof parte, "%s.part", dest);
    wchar_t wparte[1024], wdest[1024];
    a_wide(parte, wparte, 1024); a_wide(dest, wdest, 1024);

    uint64_t gia = 0;
    WIN32_FILE_ATTRIBUTE_DATA fa;
    if (GetFileAttributesExW(wparte, GetFileExInfoStandard, &fa))
        gia = ((uint64_t)fa.nFileSizeHigh << 32) | fa.nFileSizeLow;

    int esito = -1;
    HINTERNET s = WinHttpOpen(L"Sonda/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    HINTERNET c = s ? WinHttpConnect(s, host, uc.nPort, 0) : NULL;
    HINTERNET r = c ? WinHttpOpenRequest(c, L"GET", percorso, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                               uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0) : NULL;
    if (!r) { snprintf(errore, n_errore, "connessione non riuscita (%lu)", GetLastError()); goto fine; }
    DWORD rp = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    WinHttpSetOption(r, WINHTTP_OPTION_REDIRECT_POLICY, &rp, sizeof rp);

    wchar_t intest[128] = L"";
    if (gia) swprintf(intest, 128, L"Range: bytes=%llu-", (unsigned long long)gia);
    if (!WinHttpSendRequest(r, gia ? intest : WINHTTP_NO_ADDITIONAL_HEADERS, gia ? (DWORD)-1L : 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(r, NULL)) {
        snprintf(errore, n_errore, "il server non risponde (%lu)", GetLastError()); goto fine;
    }
    DWORD stato = 0, l = sizeof stato;
    WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &stato, &l, WINHTTP_NO_HEADER_INDEX);
    if (stato == 416) { gia = 0; DeleteFileW(wparte); snprintf(errore, n_errore, "file parziale non valido, riprova"); goto fine; }
    if (stato != 200 && stato != 206) { snprintf(errore, n_errore, "il server ha risposto %lu", stato); goto fine; }
    if (stato == 200) gia = 0;   // il server ricomincia da capo

    wchar_t lun[64]; l = sizeof lun;
    uint64_t resto = 0;
    if (WinHttpQueryHeaders(r, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, lun, &l, WINHTTP_NO_HEADER_INDEX))
        resto = _wcstoui64(lun, NULL, 10);
    uint64_t totale = gia + resto;

    HANDLE f = CreateFileW(wparte, GENERIC_WRITE, 0, NULL, gia ? OPEN_ALWAYS : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) { snprintf(errore, n_errore, "non riesco a scrivere %s", parte); goto fine; }
    if (gia) { LARGE_INTEGER z = {0}; SetFilePointerEx(f, z, NULL, FILE_END); }

    enum { BUF = 1 << 20 };
    char *buf = malloc(BUF);
    uint64_t fatto = gia;
    int annullato = 0, rotto = 0;
    DWORD ultimo = 0;
    for (;;) {
        DWORD letti = 0;
        if (!WinHttpReadData(r, buf, BUF, &letti)) { rotto = 1; break; }
        if (!letti) break;
        DWORD scritti;
        if (!WriteFile(f, buf, letti, &scritti, NULL) || scritti != letti) { rotto = 2; break; }
        fatto += letti;
        DWORD ora = GetTickCount();
        if (prog && (ora - ultimo > 150 || fatto == totale)) {
            ultimo = ora;
            if (prog(fatto, totale, ud)) { annullato = 1; break; }
        }
    }
    free(buf);
    CloseHandle(f);
    if (annullato) { esito = 1; goto fine; }
    if (rotto) { snprintf(errore, n_errore, rotto == 1 ? "connessione interrotta: riprova, riprende da dove era" : "disco pieno?"); goto fine; }
    if (totale && fatto != totale) { snprintf(errore, n_errore, "scaricato solo in parte: riprova"); goto fine; }
    if (!MoveFileExW(wparte, wdest, MOVEFILE_REPLACE_EXISTING)) { snprintf(errore, n_errore, "non riesco a rinominare il file"); goto fine; }
    esito = 0;
fine:
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    return esito;
}

// ------------------------------------------------------------------ impronta SHA-256
#include <bcrypt.h>
int impronta_sha256(const char *percorso, char hex[65], ScaricaProgresso prog, void *ud) {
    wchar_t w[1024]; MultiByteToWideChar(CP_UTF8, 0, percorso, -1, w, 1024);
    HANDLE f = CreateFileW(w, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
    if (f == INVALID_HANDLE_VALUE) return -1;
    LARGE_INTEGER dim; GetFileSizeEx(f, &dim);
    BCRYPT_ALG_HANDLE alg = NULL; BCRYPT_HASH_HANDLE h = NULL;
    int esito = -1;
    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, NULL, 0) != 0) goto fine;
    if (BCryptCreateHash(alg, &h, NULL, 0, NULL, 0, 0) != 0) goto fine;
    enum { BUF = 8 << 20 };
    unsigned char *b = malloc(BUF);
    uint64_t fatto = 0; DWORD ultimo = 0, letti;
    while (ReadFile(f, b, BUF, &letti, NULL) && letti) {
        BCryptHashData(h, b, letti, 0);
        fatto += letti;
        DWORD ora = GetTickCount();
        if (prog && ora - ultimo > 200) { ultimo = ora; if (prog(fatto, (uint64_t)dim.QuadPart, ud)) { free(b); esito = 1; goto fine; } }
    }
    free(b);
    unsigned char d[32];
    if (BCryptFinishHash(h, d, 32, 0) != 0) goto fine;
    for (int i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", d[i]);
    esito = 0;
fine:
    if (h) BCryptDestroyHash(h);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    CloseHandle(f);
    return esito;
}
