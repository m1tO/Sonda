#include "piattaforma.h"

int pt_inglese = 0;

#include <stdlib.h>
#include <string.h>

// ================================================================== SHA-256 (uguale ovunque)
typedef struct { uint32_t h[8]; uint64_t n; uint8_t b[64]; size_t k; } Sha;

static const uint32_t K256[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
#define ROTR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void sha_blocco(Sha *s, const uint8_t *p) {
    uint32_t w[64], a, b, c, d, e, f, g, h;
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++) {
        uint32_t s0 = ROTR(w[i - 15], 7) ^ ROTR(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ROTR(w[i - 2], 17) ^ ROTR(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = s->h[0]; b = s->h[1]; c = s->h[2]; d = s->h[3]; e = s->h[4]; f = s->h[5]; g = s->h[6]; h = s->h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = h + (ROTR(e, 6) ^ ROTR(e, 11) ^ ROTR(e, 25)) + ((e & f) ^ (~e & g)) + K256[i] + w[i];
        uint32_t t2 = (ROTR(a, 2) ^ ROTR(a, 13) ^ ROTR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
}
static void sha_inizio(Sha *s) {
    static const uint32_t h0[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    memcpy(s->h, h0, sizeof h0); s->n = 0; s->k = 0;
}
static void sha_dati(Sha *s, const uint8_t *p, size_t n) {
    s->n += n;
    if (s->k) {
        size_t m = 64 - s->k < n ? 64 - s->k : n;
        memcpy(s->b + s->k, p, m); s->k += m; p += m; n -= m;
        if (s->k == 64) { sha_blocco(s, s->b); s->k = 0; }
    }
    while (n >= 64) { sha_blocco(s, p); p += 64; n -= 64; }
    if (n) { memcpy(s->b, p, n); s->k = n; }
}
static void sha_fine(Sha *s, uint8_t out[32]) {
    uint64_t bit = s->n * 8;
    uint8_t pad = 0x80, zero = 0;
    uint64_t n = s->n;
    sha_dati(s, &pad, 1);
    while (s->k != 56) sha_dati(s, &zero, 1);
    uint8_t l[8]; for (int i = 0; i < 8; i++) l[i] = (uint8_t)(bit >> (56 - 8 * i));
    sha_dati(s, l, 8);
    s->n = n;
    for (int i = 0; i < 8; i++) { out[4 * i] = s->h[i] >> 24; out[4 * i + 1] = s->h[i] >> 16; out[4 * i + 2] = s->h[i] >> 8; out[4 * i + 3] = s->h[i]; }
}

void pt_sha256(const void *dati, size_t n, uint8_t out[32]) {
    Sha s; sha_inizio(&s); sha_dati(&s, dati, n); sha_fine(&s, out);
}

int pt_sha256_file(const char *percorso, char hex[65], PtProgresso prog, void *ud) {
    FILE *f = pt_fopen(percorso, "rb");
    if (!f) return -1;
    int64_t dim = pt_dimensione(percorso);
    enum { BUF = 8 << 20 };
    uint8_t *b = malloc(BUF);
    Sha s; sha_inizio(&s);
    uint64_t fatto = 0; double ultimo = 0; size_t letti;
    int esito = 0;
    while ((letti = fread(b, 1, BUF, f)) > 0) {
        sha_dati(&s, b, letti);
        fatto += letti;
        double ora = pt_adesso();
        if (prog && ora - ultimo > 0.2) { ultimo = ora; if (prog(fatto, dim > 0 ? (uint64_t)dim : 0, ud)) { esito = 1; break; } }
    }
    if (ferror(f)) esito = -1;
    free(b); fclose(f);
    if (esito) return esito;
    uint8_t d[32]; sha_fine(&s, d);
    for (int i = 0; i < 32; i++) sprintf(hex + 2 * i, "%02x", d[i]);
    return 0;
}

#ifdef _WIN32
// ================================================================== Windows
#include <windows.h>

static wchar_t *largo(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
    wchar_t *w = malloc(sizeof(wchar_t) * (n ? n : 1));
    if (!n || !MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n)) w[0] = 0;
    return w;
}

FILE *pt_fopen(const char *percorso, const char *modo) {
    wchar_t *p = largo(percorso), *m = largo(modo);
    FILE *f = _wfopen(p, m);
    free(p); free(m);
    return f;
}
int pt_rinomina(const char *da, const char *a) {
    wchar_t *x = largo(da), *y = largo(a);
    int ok = MoveFileExW(x, y, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    free(x); free(y);
    return ok ? 0 : -1;
}
int pt_cancella(const char *percorso) { wchar_t *w = largo(percorso); int ok = DeleteFileW(w); free(w); return ok ? 0 : -1; }
int pt_esiste(const char *percorso) {
    wchar_t *w = largo(percorso); DWORD a = GetFileAttributesW(w); free(w);
    return a != INVALID_FILE_ATTRIBUTES;
}
int64_t pt_dimensione(const char *percorso) {
    wchar_t *w = largo(percorso);
    WIN32_FILE_ATTRIBUTE_DATA fa; int ok = GetFileAttributesExW(w, GetFileExInfoStandard, &fa); free(w);
    return ok ? (int64_t)(((uint64_t)fa.nFileSizeHigh << 32) | fa.nFileSizeLow) : -1;
}
int pt_crea_cartella(const char *percorso) {
    wchar_t *w = largo(percorso); int ok = CreateDirectoryW(w, NULL) || GetLastError() == ERROR_ALREADY_EXISTS; free(w);
    return ok ? 0 : -1;
}
void pt_dormi(int ms) { Sleep(ms); }
double pt_adesso(void) { LARGE_INTEGER f, c; QueryPerformanceFrequency(&f); QueryPerformanceCounter(&c); return (double)c.QuadPart / f.QuadPart; }
int pt_core_fisici(void) {
    DWORD len = 0;
    GetLogicalProcessorInformationEx(RelationProcessorCore, NULL, &len);
    char *b = malloc(len);
    int n = 0;
    if (b && GetLogicalProcessorInformationEx(RelationProcessorCore, (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)b, &len))
        for (DWORD o = 0; o < len; n++) o += ((PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)(b + o))->Size;
    free(b);
    return n > 0 ? n : 4;
}
int pt_cartella_exe(char *out, size_t n) {
    wchar_t dir[MAX_PATH + 32];
    DWORD len = GetModuleFileNameW(NULL, dir, MAX_PATH);
    if (!len || len >= MAX_PATH) return 0;
    wchar_t *sl = wcsrchr(dir, L'\\');
    if (!sl) return 0;
    *sl = 0;
    return WideCharToMultiByte(CP_UTF8, 0, dir, -1, out, (int)n, NULL, NULL) > 0;
}
void pt_oggi(int *g, int *m, int *a) { SYSTEMTIME st; GetLocalTime(&st); *g = st.wDay; *m = st.wMonth; *a = st.wYear; }
void pt_debug(const char *s) { OutputDebugStringA(s); }
int pt_sistema_italiano(void) { return PRIMARYLANGID(GetUserDefaultUILanguage()) == LANG_ITALIAN; }

int pt_mappa(const char *percorso, PtMappa *m) {
    memset(m, 0, sizeof *m);
    wchar_t *w = largo(percorso);
    HANDLE f = CreateFileW(w, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    free(w);
    if (f == INVALID_HANDLE_VALUE) return -1;
    LARGE_INTEGER dim; GetFileSizeEx(f, &dim);
    HANDLE h = CreateFileMappingW(f, NULL, PAGE_READONLY, 0, 0, NULL);
    const uint8_t *b = h ? MapViewOfFile(h, FILE_MAP_READ, 0, 0, 0) : NULL;
    if (!b) { if (h) CloseHandle(h); CloseHandle(f); return -1; }
    m->dati = b; m->dim = (uint64_t)dim.QuadPart; m->h1_ = f; m->h2_ = h;
    return 0;
}
void pt_smappa(PtMappa *m) {
    if (m->dati) UnmapViewOfFile(m->dati);
    if (m->h2_) CloseHandle(m->h2_);
    if (m->h1_) CloseHandle(m->h1_);
    memset(m, 0, sizeof *m);
}

void *pt_driver_nvidia(void) { return LoadLibraryExW(L"nvcuda.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32); }
void *pt_precarica_cuda(const char *cartella_cuda) {
    // Caricato a mano con le regole di ricerca giuste, cosi' trova le DLL CUDA che ha accanto.
    char p[1300]; snprintf(p, sizeof p, "%s\\ggml-cuda.dll", cartella_cuda);
    wchar_t *w = largo(p);
    HMODULE h = LoadLibraryExW(w, NULL, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    free(w);
    return h;
}
void pt_libera_libreria(void *h) { if (h) FreeLibrary((HMODULE)h); }

#else
// ================================================================== Linux
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

FILE *pt_fopen(const char *percorso, const char *modo) { return fopen(percorso, modo); }
int pt_rinomina(const char *da, const char *a) { return rename(da, a) == 0 ? 0 : -1; }   // rename sostituisce gia' in modo atomico
int pt_cancella(const char *percorso) { return unlink(percorso) == 0 ? 0 : -1; }
int pt_esiste(const char *percorso) { struct stat st; return stat(percorso, &st) == 0; }
int64_t pt_dimensione(const char *percorso) { struct stat st; return stat(percorso, &st) == 0 ? (int64_t)st.st_size : -1; }
int pt_crea_cartella(const char *percorso) { return mkdir(percorso, 0755) == 0 || errno == EEXIST ? 0 : -1; }
void pt_dormi(int ms) { struct timespec t = {ms / 1000, (long)(ms % 1000) * 1000000L}; nanosleep(&t, NULL); }
double pt_adesso(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
int pt_core_fisici(void) {
    // core diversi = coppie (package, core) diverse; se /sys non risponde, i processori logici
    int n = 0, visti[1024][2];
    for (int c = 0; c < 1024; c++) {
        char p[128]; int pk = -1, co = -1;
        snprintf(p, sizeof p, "/sys/devices/system/cpu/cpu%d/topology/physical_package_id", c);
        FILE *f = fopen(p, "r"); if (!f) break;
        if (fscanf(f, "%d", &pk) != 1) pk = -1;
        fclose(f);
        snprintf(p, sizeof p, "/sys/devices/system/cpu/cpu%d/topology/core_id", c);
        f = fopen(p, "r"); if (!f) break;
        if (fscanf(f, "%d", &co) != 1) co = -1;
        fclose(f);
        int nuovo = 1;
        for (int i = 0; i < n; i++) if (visti[i][0] == pk && visti[i][1] == co) { nuovo = 0; break; }
        if (nuovo) { visti[n][0] = pk; visti[n][1] = co; n++; }
    }
    if (n > 0) return n;
    long l = sysconf(_SC_NPROCESSORS_ONLN);
    return l > 0 ? (int)l : 4;
}
int pt_cartella_exe(char *out, size_t n) {
    ssize_t l = readlink("/proc/self/exe", out, n - 1);
    if (l <= 0) return 0;
    out[l] = 0;
    char *sl = strrchr(out, '/');
    if (!sl) return 0;
    *sl = 0;
    return 1;
}
void pt_oggi(int *g, int *m, int *a) { time_t t = time(NULL); struct tm tm; localtime_r(&t, &tm); *g = tm.tm_mday; *m = tm.tm_mon + 1; *a = tm.tm_year + 1900; }
void pt_debug(const char *s) { if (getenv("SONDA_DEBUG")) fputs(s, stderr); }
int pt_sistema_italiano(void) {
    const char *v[] = {getenv("LC_ALL"), getenv("LC_MESSAGES"), getenv("LANG")};
    for (int i = 0; i < 3; i++) if (v[i] && *v[i]) return !strncmp(v[i], "it", 2);
    return 0;
}

int pt_mappa(const char *percorso, PtMappa *m) {
    memset(m, 0, sizeof *m);
    int fd = open(percorso, O_RDONLY);
    if (fd < 0) return -1;
    struct stat st;
    if (fstat(fd, &st) != 0 || st.st_size <= 0) { close(fd); return -1; }
    void *b = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, fd, 0);
    close(fd);   // la mappa resta valida anche col file chiuso
    if (b == MAP_FAILED) return -1;
    m->dati = b; m->dim = (uint64_t)st.st_size;
    return 0;
}
void pt_smappa(PtMappa *m) {
    if (m->dati) munmap((void *)m->dati, (size_t)m->dim);
    memset(m, 0, sizeof *m);
}

void *pt_driver_nvidia(void) { return dlopen("libcuda.so.1", RTLD_LAZY | RTLD_LOCAL); }
void *pt_precarica_cuda(const char *cartella_cuda) { (void)cartella_cuda; return NULL; }   // su Linux basta l'rpath $ORIGIN
void pt_libera_libreria(void *h) { if (h) dlclose(h); }
#endif
