#include "scarica.h"
#include "piattaforma.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
// ================================================================== Windows: WinHTTP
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
    if (!WinHttpCrackUrl(wurl, 0, 0, &uc)) { snprintf(errore, n_errore, TR("indirizzo non valido", "invalid address")); return -1; }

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
    if (!r) { snprintf(errore, n_errore, TR("connessione non riuscita (%lu)", "connection failed (%lu)"), GetLastError()); goto fine; }
    DWORD rp = WINHTTP_OPTION_REDIRECT_POLICY_DISALLOW_HTTPS_TO_HTTP;
    WinHttpSetOption(r, WINHTTP_OPTION_REDIRECT_POLICY, &rp, sizeof rp);

    wchar_t intest[128] = L"";
    if (gia) swprintf(intest, 128, L"Range: bytes=%llu-", (unsigned long long)gia);
    if (!WinHttpSendRequest(r, gia ? intest : WINHTTP_NO_ADDITIONAL_HEADERS, gia ? (DWORD)-1L : 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(r, NULL)) {
        snprintf(errore, n_errore, TR("il server non risponde (%lu)", "the server does not answer (%lu)"), GetLastError()); goto fine;
    }
    DWORD stato = 0, l = sizeof stato;
    WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &stato, &l, WINHTTP_NO_HEADER_INDEX);
    if (stato == 416) { gia = 0; DeleteFileW(wparte); snprintf(errore, n_errore, TR("file parziale non valido, riprova", "partial file not valid, try again")); goto fine; }
    if (stato != 200 && stato != 206) { snprintf(errore, n_errore, TR("il server ha risposto %lu", "the server answered %lu"), stato); goto fine; }
    if (stato == 200) gia = 0;   // il server ricomincia da capo

    wchar_t lun[64]; l = sizeof lun;
    uint64_t resto = 0;
    if (WinHttpQueryHeaders(r, WINHTTP_QUERY_CONTENT_LENGTH, WINHTTP_HEADER_NAME_BY_INDEX, lun, &l, WINHTTP_NO_HEADER_INDEX))
        resto = _wcstoui64(lun, NULL, 10);
    uint64_t totale = gia + resto;

    HANDLE f = CreateFileW(wparte, GENERIC_WRITE, 0, NULL, gia ? OPEN_ALWAYS : CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) { snprintf(errore, n_errore, TR("non riesco a scrivere %s", "cannot write %s"), parte); goto fine; }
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
    if (rotto) { snprintf(errore, n_errore, rotto == 1 ? TR("connessione interrotta: riprova, riprende da dove era", "connection lost: try again, it resumes where it left off") : TR("disco pieno?", "disk full?")); goto fine; }
    if (totale && fatto != totale) { snprintf(errore, n_errore, TR("scaricato solo in parte: riprova", "only partly downloaded: try again")); goto fine; }
    if (!MoveFileExW(wparte, wdest, MOVEFILE_REPLACE_EXISTING)) { snprintf(errore, n_errore, TR("non riesco a rinominare il file", "cannot rename the file")); goto fine; }
    esito = 0;
fine:
    if (r) WinHttpCloseHandle(r);
    if (c) WinHttpCloseHandle(c);
    if (s) WinHttpCloseHandle(s);
    return esito;
}

#else
// ================================================================== Linux: libcurl
#include <curl/curl.h>
#include <strings.h>
#include <unistd.h>

typedef struct {
    FILE *f; uint64_t gia, fatto, totale; int stato_ok, annullato, rotto;
    ScaricaProgresso prog; void *ud; double ultimo;
} Dl;

static size_t scrivi(char *p, size_t a, size_t b, void *u) {
    Dl *d = u;
    long codice = 0; (void)codice;
    if (!d->stato_ok) return 0;
    size_t n = a * b;
    if (fwrite(p, 1, n, d->f) != n) { d->rotto = 2; return 0; }
    d->fatto += n;
    double ora = pt_adesso();
    if (d->prog && (ora - d->ultimo > 0.15 || d->fatto == d->totale)) {
        d->ultimo = ora;
        if (d->prog(d->fatto, d->totale, d->ud)) { d->annullato = 1; return 0; }
    }
    return n;
}
// Lo stato HTTP e la lunghezza arrivano nelle intestazioni: si decide li' se ripartire da capo.
static size_t intestazione(char *p, size_t a, size_t b, void *u) {
    Dl *d = u; size_t n = a * b;
    if (n > 5 && !strncmp(p, "HTTP/", 5)) {
        const char *sp = memchr(p, ' ', n);
        int st = sp ? atoi(sp + 1) : 0;
        d->stato_ok = st == 200 || st == 206;
        if (st == 200) { d->gia = 0; d->fatto = 0; if (d->f) { fflush(d->f); if (ftruncate(fileno(d->f), 0) == 0) rewind(d->f); } }
        if (st >= 300 && st < 400) d->stato_ok = 0;   // redirect: aspetta la risposta vera
    } else if (n > 15 && !strncasecmp(p, "content-length:", 15) && d->stato_ok) {
        d->totale = d->gia + strtoull(p + 15, NULL, 10);
    }
    return n;
}

int scarica_file(const char *url, const char *dest, ScaricaProgresso prog, void *ud, char *errore, int n_errore) {
    static int inizio = 0;
    if (!inizio) { curl_global_init(CURL_GLOBAL_DEFAULT); inizio = 1; }
    char parte[1100]; snprintf(parte, sizeof parte, "%s.part", dest);
    Dl d = {0}; d.prog = prog; d.ud = ud;
    int64_t g = pt_dimensione(parte);
    d.gia = g > 0 ? (uint64_t)g : 0; d.fatto = d.gia;
    d.f = fopen(parte, d.gia ? "ab" : "wb");
    if (!d.f) { snprintf(errore, n_errore, TR("non riesco a scrivere %s", "cannot write %s"), parte); return -1; }
    CURL *c = curl_easy_init();
    if (!c) { fclose(d.f); snprintf(errore, n_errore, TR("libcurl non parte", "libcurl does not start")); return -1; }
    char range[64];
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "Sonda/1.0");
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "https");   // mai da https a http
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, scrivi);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &d);
    curl_easy_setopt(c, CURLOPT_HEADERFUNCTION, intestazione);
    curl_easy_setopt(c, CURLOPT_HEADERDATA, &d);
    curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 30L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 60L);
    if (d.gia) { snprintf(range, sizeof range, "%llu-", (unsigned long long)d.gia); curl_easy_setopt(c, CURLOPT_RANGE, range); }
    CURLcode r = curl_easy_perform(c);
    long st = 0; curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &st);
    curl_easy_cleanup(c);
    int chiuso = fclose(d.f);
    if (d.annullato) return 1;
    if (st == 416) { pt_cancella(parte); snprintf(errore, n_errore, TR("file parziale non valido, riprova", "partial file not valid, try again")); return -1; }
    if (st != 200 && st != 206) { snprintf(errore, n_errore, st ? TR("il server ha risposto %ld", "the server answered %ld") : TR("il server non risponde", "the server does not answer"), st); return -1; }
    if (d.rotto == 2 || chiuso) { snprintf(errore, n_errore, TR("disco pieno?", "disk full?")); return -1; }
    if (r != CURLE_OK) { snprintf(errore, n_errore, TR("connessione interrotta: riprova, riprende da dove era (%s)", "connection lost: try again, it resumes where it left off (%s)"), curl_easy_strerror(r)); return -1; }
    if (d.totale && d.fatto != d.totale) { snprintf(errore, n_errore, TR("scaricato solo in parte: riprova", "only partly downloaded: try again")); return -1; }
    if (pt_rinomina(parte, dest)) { snprintf(errore, n_errore, TR("non riesco a rinominare il file", "cannot rename the file")); return -1; }
    return 0;
}
#endif

// ------------------------------------------------------------------ impronta SHA-256
int impronta_sha256(const char *percorso, char hex[65], ScaricaProgresso prog, void *ud) {
    return pt_sha256_file(percorso, hex, prog, ud);
}
