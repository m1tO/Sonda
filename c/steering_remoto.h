// Directional steering su DwarfStar. I pesi e il calcolo stanno sul server: da qui partono i testi dei due
// gruppi, tornano le medie per strato, e la direzione A−B si calcola con lo stesso codice del modello locale.
// Un solo canale per tutta l'app: è quello di Token Explorer, perché il modello sta in memoria una volta sola.
#pragma once
typedef struct { Lessico voc; char modello[128]; } PodCollegato;
static volatile LONG pod_in_collegamento;

static void pod_errore(const wchar_t *it, const wchar_t *en) {
    ds_chiudi(&X.ds);
    PostMessageW(G.win, WM_POD, 0, 0);
    if (G.ferma_lavoro) errore_da_thread(TR(L"Collegamento al server interrotto.", L"Server connection stopped."));
    else errore_da_thread(L"%ls", TR(it, en));
}
// La parte di testo che forma caratteri UTF-8 interi: un'emoji può arrivare in più token.
static int utf8_intero(const char *s, int n) {
    int i = n, dietro = 0;
    while (i > 0 && dietro < 4 && ((unsigned char)s[i-1] & 0xC0) == 0x80) { i--; dietro++; }
    if (!i) return dietro < 4 ? 0 : n;
    unsigned char c = s[i-1];
    int serve = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    return dietro >= serve ? n : i - 1;
}
static int pod_genera(ArgGenera *a, const Lessico *voc, int quale, int32_t *input) {
    CtxPezzo c = {quale};
    int32_t ids[500];
    char resto[8 + 65536]; int nr = 0, n = 0;
    float forza = quale ? a->forza : 0;
    if (!ds_forza(&X.ds, forza, 1)) return -1;
    while (n < a->max_tok && !G.ferma_lavoro) {
        int usati;
        const float *l = ds_prevedi(&X.ds, a->prompt, a->inizio ? a->inizio : "", 1, ids, n, &usati, input);
        if (!l) return usati ? -1 : n;      // zero = contesto esaurito
        int m = 0;
        for (int i = 1; i < voc->n; i++) if (l[i] > l[m]) m = i;
        if (voc->v[m].fine) break;
        ids[n++] = m;
        int k = voc->v[m].len;
        if (nr + k < (int)sizeof resto) { memcpy(resto + nr, voc->v[m].byte, k); nr += k; }
        int intero = utf8_intero(resto, nr);
        if (intero) {
            char prima = resto[intero]; resto[intero] = 0; su_pezzo(resto, &c); resto[intero] = prima;
            memmove(resto, resto + intero, nr -= intero);
        }
        float f = !quale ? 0 : a->durata ? forza_iniziale(a->forza, n, a->durata) : a->forza;
        if (f != forza && !ds_forza(&X.ds, forza = f, 0)) return -1;
    }
    return n;
}
static void lav_genera_pod(ArgGenera *a, int coppie) {
    PassoToken p = {0};
    double *s[2] = {0}; float *righe = NULL, *dirs = NULL;
    int32_t *input = NULL;
    if (!coppie) {
        errore_da_thread(TR(L"Il directional steering usa la differenza A−B: servono frasi in tutti e due i gruppi (scheda Confronta).", L"Directional steering uses the A−B difference: it needs sentences in both groups (Compare tab)."));
        return;
    }
    Lessico voc = X.voc;
    X.ds.annulla = 0;
    if (!voc.n) {
        stato_da_thread(TR(L"Collego il server e carico il modello: la prima volta servono alcuni minuti…", L"Connecting to the server and loading the model: the first time takes a few minutes…"));
        p.remoto = 1; p.server = a->server;
        InterlockedExchange(&pod_in_collegamento, 1);
        int ok = x_dizionario(&p, NULL);
        InterlockedExchange(&pod_in_collegamento, 0);
        if (!ok) {
            x_libera(&p.nuovo);
            pod_errore(L"Il server non risponde. Controlla che sia acceso, il profilo SSH e il programma sul server.",
                       L"The server does not answer. Check that it is on, the SSH profile and the program on the server.");
            return;
        }
        voc = p.nuovo;
        PodCollegato *pc = calloc(1, sizeof *pc);
        pc->voc = voc; strcpy(pc->modello, X.ds.modello);
        PostMessageW(G.win, WM_POD, 1, (LPARAM)pc);
    }
    int L, D;
    if (!ds_misure(&X.ds, &L, &D)) {
        pod_errore(L"Il programma sul server è di prima dello steering. Aggiorna sonda-ds4 sul server.",
                   L"The program on the server predates steering. Update sonda-ds4 on the server.");
        return;
    }
    if (!L) { errore_da_thread(TR(L"Sul server lo steering funziona solo con i modelli Mistral 5.", L"On the server, steering works only with Mistral 5 models.")); return; }
    if (a->da < 0 && a->fino < 0) {
        a->da = (int)lround(L * 16 / 40.0); a->fino = (int)lround(L * 23 / 40.0);
        PostMessageW(G.win, WM_POD, 2, MAKELPARAM(a->da, a->fino));
    }
    if (a->da < 0 || a->fino < a->da || a->fino >= L) {
        errore_da_thread(TR(L"Strati da 0 a %d, il primo non oltre il secondo.", L"Layers from 0 to %d, the first not above the second."), L - 1);
        return;
    }
    size_t tot = (size_t)L * D;
    s[0] = calloc(tot, sizeof(double)); s[1] = calloc(tot, sizeof(double));
    righe = malloc(tot * sizeof(float)); dirs = calloc(tot, sizeof(float)); input = malloc(32768 * sizeof *input);
    int rotto = !s[0] || !s[1] || !righe || !dirs || !input, lungo = 0;
    for (int g = 0; g < 2; g++) for (int i = 0; i < coppie && !rotto && !lungo && !G.ferma_lavoro; i++) {
        stato_da_thread(TR(L"Leggo i gruppi sul server  ·  %d di %d", L"Reading the groups on the server  ·  %d of %d"), g * coppie + i + 1, 2 * coppie);
        int esito = ds_attivazioni(&X.ds, g ? a->b[i] : a->a[i], righe, tot);
        if (esito < 0) rotto = 1;
        else if (!esito) lungo = 1;
        else for (size_t k = 0; k < tot; k++) s[g][k] += righe[k];
    }
    if (rotto) { pod_errore(L"Il server ha smesso di rispondere.", L"The server stopped answering."); goto fine; }
    if (G.ferma_lavoro) { stato_da_thread(TR(L"Generazione fermata.", L"Generation stopped.")); goto fine; }
    for (int l = a->da; !lungo && l <= a->fino; l++)
        lungo = !direzione_dwarfstar(s[0] + (size_t)l * D, s[1] + (size_t)l * D, coppie, D, dirs + (size_t)l * D);
    if (lungo) {
        errore_da_thread(TR(L"Non riesco a calcolare le direzioni. Controlla che A e B siano diversi e non troppo lunghi.",
                            L"Could not compute the directions. Check that A and B differ and are not too long."));
        goto fine;
    }
    int n0 = -1, n1 = 0;
    if (ds_direzioni(&X.ds, dirs, L, D)) {
        if (a->inizio) { CtxPezzo c0 = {0}, c1 = {1}; su_pezzo(a->inizio, &c0); su_pezzo(a->inizio, &c1); }
        stato_da_thread(TR(L"Genero l'originale…", L"Generating the original…"));
        n0 = pod_genera(a, &voc, 0, input);
        if (n0 >= 0 && !G.ferma_lavoro) {
            stato_da_thread(TR(L"Genero la seconda risposta…", L"Generating the second response…"));
            n1 = pod_genera(a, &voc, 1, input);
        }
    }
    // Token Explorer usa la stessa sessione: si lascia pulita, senza forza e senza memoria piegata.
    if (n0 < 0 || n1 < 0 || !ds_forza(&X.ds, 0, 1)) { pod_errore(L"Il server ha smesso di rispondere.", L"The server stopped answering."); goto fine; }
    wchar_t *info = malloc(sizeof(wchar_t) * 1024), f[32], cala[64], *nome = W(X.ds.modello);
    swprintf(f, 32, L"%.5g", a->forza); virgola(f);
    if (a->durata) swprintf(cala, 64, TR(L"fade %d token", L"fade %d tokens"), a->durata);
    else wcscpy(cala, TR(L"costante", L"constant"));
    swprintf(info, 1024, TR(L"%ls · strati %d-%d di %d · A−B (%d %ls) · forza %ls, %ls · %d token generati a destra%ls",
                            L"%ls · layers %d-%d of %d · A−B (%d %ls) · strength %ls, %ls · %d tokens generated on the right%ls"),
             nome, a->da, a->fino, L, coppie, coppie==1 ? TR(L"coppia",L"pair") : TR(L"coppie",L"pairs"), f, cala, n1, a->inizio ? TR(L" · inject nei due testi", L" · inject in both texts") : L"");
    free(nome);
    PostMessageW(G.win, WM_FINE_GENERA, 0, (LPARAM)info);
fine:
    free(s[0]); free(s[1]); free(righe); free(dirs); free(input);
}
// Nel thread della finestra.
static void pod_messaggio(int cosa, LPARAM lp) {
    if (cosa == 1) {
        PodCollegato *p = (PodCollegato *)lp;
        X.voc = p->voc; X.collegato = 1;
        wchar_t *nome = W(p->modello); SetWindowTextW(X.nome_server, nome); free(nome);
        free(p); aggiorna_tasti();
    } else if (cosa == 2) {
        wchar_t b[8];
        swprintf(b, 8, L"%d", LOWORD(lp)); SetWindowTextW(G.strato_da, b);
        swprintf(b, 8, L"%d", HIWORD(lp)); SetWindowTextW(G.strato_a, b);
    } else x_svuota(1);
}
