// Scheda Token Explorer, inclusa da sonda.c. Solo il thread della finestra
// modifica l'albero e la tabella. Il thread di calcolo pubblica un passo intero.
#include "campionamento.h"
#include "canale_ds4.h"
#include "modelli_locali.h"

enum { XT_PROMPT = 700, XT_VAI, XT_PASSO, XT_AUTO, XT_STOP, XT_INDIETRO,
       XT_CERCA, XT_LISTA, XT_ALBERO, XT_HOST, XT_PROFILO, XT_REPLY, XT_MODO,
       XT_RESET, XT_PULISCI, XT_INPUT, XT_RAMI, XT_FILTRO, XT_A, XT_B, XT_GRAF,
       XT_VARIANTI, XT_USA, XT_CHIUDI, XT_DEFAULT, XT_CUTOFF_A, XT_CUTOFF_B,
       XT_LOCALE, XT_DS, XT_FILE, XT_ULTIMO };
// Due sorgenti per chi usa la scheda: questo PC (tasto Ollama) o DwarfStar. Sul PC il modello
// è del catalogo, condiviso con le altre schede, oppure un altro GGUF aperto solo qui.
enum { CATALOGO, SUL_PC, DWARFSTAR };
enum { PREVEDI, COLLEGA, CARICA, SCARICA, ANNULLA, CARICAMENTO };
typedef struct {
    int mod, presente, ollama;       // mod < 0: file fuori dal catalogo
    char file[4*MAX_PATH];
    wchar_t nome[MAX_PATH], peso[32];
} VoceMenu;
enum { TEMP_X, MIN_A, MIN_B, TOP_K, TOP_P, N_SLIDER };
enum { XT_NUMERO=820 };
static const struct { int scala, minimo, massimo, iniziale; } x_limiti[N_SLIDER]={
    [TEMP_X]={100,0,300,100}, [MIN_A]={1000,0,1000,50}, [MIN_B]={1000,0,1000,5},
    [TOP_K]={1,0,1024,0}, [TOP_P]={100,1,100,100}
};
typedef struct { char *byte; int len, fine; wchar_t *titolo; } VoceToken;
typedef struct { VoceToken *v; int n; } Lessico;
typedef struct {
    int padre, id;
    HTREEITEM elemento;
} NodoToken;
typedef struct {
    char *prompt, *risposta;
    int modo, seq;
    ULONGLONG inizio;
    int32_t input[32768];
    int32_t ids[4096];
    int n, usati, remoto, errore;
    ServerSSH server;
    int blocchi, strati;
    char file[4*MAX_PATH];   // vuoto = modello del catalogo
    Lessico nuovo;
    Candidato *c;
} PassoToken;

static struct {
    HWND prompt, vai, passo, auto_bt, stop, indietro, cerca, lista, albero, profilo;
    HWND sorgenti[2], file, host, risposta, info, guida, slider[N_SLIDER], valore[N_SLIDER];
    HWND modo, reset, pulisci, input, rami, filtro, quanti, limite, genera[2], graf;
    HWND nome_server, live, dettagli, varianti, scegli, usa, chiudi, ripristina;
    // I numeri digitati possono avere più decimali dei passi del cursore.
    double param[N_SLIDER], prima[N_SLIDER];
    int caricato;            // modello del catalogo appena aperto: si prevede subito
    int manca;               // il tasto in alto è il prossimo passo da fare
    int aggiorno_numero;
    HWND cutoff[2];
    int confine[2];
    int errore, seq, scrivo, attesa, collegato, pannello, mostra_rami, graf_esteso;
    int batch, completate, partenza, foglia[8], max, prof;
    char *prefisso;
    int32_t input_ids[32768];
    int usati;
    Lessico voc;
    CanaleDS4 ds;
    int sorgente, locale_prima;
    VoceMenu *voci; int n_voci, voce;   // menu del modello; voce = quella in uso
    ElencoLocale locali;
    char scelto[4*MAX_PATH], extra_file[4*MAX_PATH];
    Motore *extra;           // GGUF fuori dal catalogo: lo apre e lo chiude solo questa scheda
    Dispositivo disp; wchar_t disp_testo[80];
    Candidato *c;
    int *righe, nr, corrente, nn, altri, busy, fine;
    NodoToken nodi[4097];
    PassoToken *job;
    Distribuzione dist;
    uint32_t rng;
} X;

static void metti(HWND h, int x, int y, int w, int hh);
static void prova_fine(void);
static int x_remoto(void) { return X.sorgente == DWARFSTAR; }
static int x_locale(void) { return X.sorgente == SUL_PC; }
// Lo stesso file è già aperto per le altre schede: si usa quello, senza una seconda copia in memoria.
static int x_nel_catalogo(const char *file) {
    char p[MAX_PATH];
    return G.m && G.modello_caricato >= 0 && percorso_modello(G.modello_caricato, p, sizeof p) && !_stricmp(p, file);
}
static int x_pronto(void) {
    if (x_remoto()) return X.collegato;
    if (x_locale()) return *X.scelto && ((X.extra && !_stricmp(X.extra_file, X.scelto)) || x_nel_catalogo(X.scelto));
    return G.m && G.modello == G.modello_caricato;
}
static int x_slider(int i) { return (int)SendMessageW(X.slider[i], TBM_GETPOS, 0, 0); }

static void x_libera(Lessico *l) {
    for (int i = 0; i < l->n; i++) { free(l->v[i].byte); free(l->v[i].titolo); }
    free(l->v); *l = (Lessico){0};
}

// Cosa fa il tasto in alto a destra: il passo che manca per arrivare alla previsione.
static int x_azione(void) {
    char p[MAX_PATH];
    if (x_remoto()) return X.collegato ? PREVEDI : COLLEGA;
    if (x_pronto()) return PREVEDI;
    if (lavoro_attivo == lav_carica || X.busy) return CARICAMENTO;
    if (G.scaricando) return ANNULLA;
    if (!x_locale() && G.modello_scelto && !percorso_modello(G.modello, p, sizeof p)) return SCARICA;
    return CARICA;
}
static const wchar_t *x_invito(void) {
    switch (x_azione()) {
    case COLLEGA: return TR(L"Premi Collega quando il server è pronto.",L"Click Connect when the server is ready.");
    case SCARICA: return TR(L"Questo modello non è sul PC. Premi Scarica.",L"This model is not on this PC. Click Download.");
    case ANNULLA: return TR(L"Scarico il modello…",L"Downloading the model…");
    case CARICAMENTO: return TR(L"Carico il modello…",L"Loading the model…");
    case CARICA: return X.voce<0 ? TR(L"Scegli un modello dal menu in alto.",L"Choose a model from the menu above.") :
                                   TR(L"Premi Carica per aprire il modello.",L"Click Load to open the model.");
    }
    return TR(L"Scrivi nel primo campo per iniziare.",L"Enter a prompt to begin.");
}
static void x_scrivi(HWND h,const wchar_t *s) {
    wchar_t *w=testo_di(h);
    if(wcscmp(w,s)) SetWindowTextW(h,s);
    free(w);
}
// Voce del menu che corrisponde al modello in uso, chiunque l'abbia cambiato.
static void x_allinea(void) {
    int k=-1;
    for(int i=0;i<X.n_voci;i++)
        if(x_locale()||(x_remoto()&&X.locale_prima==SUL_PC) ? X.voci[i].mod<0 && !_stricmp(X.voci[i].file,X.scelto)
                      : X.voci[i].mod==G.modello && G.modello_scelto) { k=i; break; }
    if(k!=X.voce) { X.voce=k; InvalidateRect(X.file,NULL,FALSE); }
    if(!ComboBox_GetDroppedState(X.file) && ComboBox_GetCurSel(X.file)!=k) ComboBox_SetCurSel(X.file,k);
}
enum { TIMER_X = 49 };
static void x_ferma(void) { X.altri = X.batch = 0; }
static void x_svuota(int tutto) {
    ++X.seq; X.errore=0;
    x_ferma();
    X.fine = X.nr = X.corrente = X.nn = X.usati = X.completate = X.pannello = 0;
    ListView_SetItemCount(X.lista, 0);
    if (V.grafico) InvalidateRect(V.grafico,NULL,FALSE);
    TreeView_DeleteAllItems(X.albero);
    free(X.righe); X.righe = NULL;
    free(X.c); X.c = NULL;
    free(X.prefisso); X.prefisso = NULL;
    if (tutto) {
        SetWindowTextW(X.nome_server,TR(L"Collega il server per leggere il modello",L"Connect to the server to read the model"));
        X.collegato = 0; x_libera(&X.voc); ds_chiudi(&X.ds); }
    SetWindowTextW(X.input, TR(L"▸  Input del modello", L"▸  Model input"));
    SetWindowTextW(X.live, x_remoto() && !X.collegato ? TR(L"Da collegare",L"Disconnected") : TR(L"In attesa",L"Waiting"));
    SetWindowTextW(X.info, x_invito());
}

static void x_tasti(int pronto) {
    if (!X.vai) return;
    if(G.pagina==4) SetWindowTextW(G.win,x_remoto()?L"Sonda  /  Predict  ·  DwarfStar":L"Sonda  /  Predict  ·  llama.cpp");
    int libero = !G.occupato, remoto = x_remoto(), modo = ComboBox_GetCurSel(X.modo);
    x_allinea();
    pronto = libero && x_pronto();
    int puo = libero && (remoto || pronto), azione = x_azione();
    int passo = puo && X.c && !X.fine;
    X.manca = azione!=PREVEDI;
    EnableWindow(X.vai, azione==ANNULLA ? !G.ferma_download : puo || (libero && X.voce>=0));
    if (!X.c && !X.busy && !X.errore && !X.fine) x_scrivi(X.info,x_invito());
    for(int j=0;j<2;j++) EnableWindow(X.cutoff[j],X.c && X.confine[j]>=0);
    EnableWindow(X.passo, passo); EnableWindow(X.auto_bt, passo);
    EnableWindow(X.indietro, puo && X.corrente > 0);
    EnableWindow(X.stop, X.altri || X.batch || (X.busy && remoto));
    for(int i=0;i<2;i++) EnableWindow(X.sorgenti[i],libero);
    EnableWindow(X.file, libero && (!G.scaricando || pronto));
    EnableWindow(X.host, remoto && libero);
    EnableWindow(X.modo, remoto && libero);
    EnableWindow(X.input, X.usati && !X.busy);
    EnableWindow(X.varianti, X.completate && libero);
    EnableWindow(X.usa, X.completate && libero);
    EnableWindow(X.ripristina,libero);
    EnableWindow(X.quanti,!X.batch); EnableWindow(X.limite,!X.batch && !X.altri);
    for(int i=0;i<N_SLIDER;i++) {
        EnableWindow(X.slider[i],!X.batch);
        EnableWindow(X.valore[i],!X.batch);
    }
    EnableWindow(X.pulisci, GetWindowTextLengthW(X.risposta)>0 || X.corrente);
    for(int j=0;j<2;j++) EnableWindow(X.genera[j], passo);
    const wchar_t *azioni[]={TR(L"Prevedi",L"Predict"),TR(L"Collega",L"Connect"),TR(L"Carica",L"Load"),
        TR(L"Scarica",L"Download"),TR(L"Annulla",L"Cancel"),TR(L"Caricamento…",L"Loading…")};
    x_scrivi(X.vai,azioni[azione]);
    SetWindowTextW(X.guida, modo==1 ? TR(L"Mistral inserisce [THINK][/THINK] prima della risposta.",L"Mistral inserts [THINK][/THINK] before the reply.") :
        modo==2 ? TR(L"Mistral apre [THINK] prima del testo dell’assistente.",L"Mistral opens [THINK] before the assistant text.") :
        TR(L"I due testi si uniscono senza spazi aggiunti.",L"The two texts are joined without adding spaces."));
    if (!G.prova && G.pagina==4 && pronto && !remoto && !X.errore && !X.nn && !X.attesa && GetWindowTextLengthW(X.prompt)) {
        X.attesa=1; SetTimer(G.win,TIMER_X,300,NULL);
    }
}

static int x_voce(VoceToken *v, const char *p, int n, int fine) {
    v->byte = malloc(n + 1);
    if (!v->byte) return 0;
    memcpy(v->byte, p, n); v->byte[n] = 0;
    v->len = n; v->fine = fine;
    if (n && !memchr(p, 0, n) && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, p, n, NULL, 0)) {
        v->titolo = W(v->byte);
        for (wchar_t *w = v->titolo; *w; w++) {
            if (*w == ' ') *w = L'·';
            else if (*w == '\n') *w = L'↵';
            else if (*w == '\r') *w = L'␍';
            else if (*w == '\t') *w = L'→';
            else if (*w < 32) *w = 0x2400 + *w;
        }
    } else {
        v->titolo = calloc(4*n + 12, sizeof(wchar_t));
        if (!v->titolo) return 0;
        if (!n) wcscpy(v->titolo, fine ? L"<EOS>" : L"∅");
        for (int i = 0; i < n; i++) swprintf(v->titolo + i*4, 5, L"\\x%02X", (unsigned char)p[i]);
    }
    return 1;
}

static int x_dizionario(PassoToken *a, Motore *m) {
    Lessico *l = &a->nuovo;
    unsigned char *buf = NULL;
    uint32_t len = 0, pos = 0;
    if (a->remoto && !ds_apri(&X.ds, &a->server, &buf, &len)) { free(buf); return 0; }
    int n = a->remoto ? X.ds.n : motore_vocabolario(m);
    l->v = calloc(n, sizeof(VoceToken));
    if (!l->v) { free(buf); return 0; }
    l->n = n;
    for (int i = 0; i < n; i++) {
        if (buf) {
            uint32_t tag;
            if (pos + 4 > len) goto errore;
            memcpy(&tag, buf+pos, 4); pos += 4;
            int k = tag & 65535;
            if (pos + k > len || tag >> 17 ||
                !x_voce(&l->v[i], (char *)buf+pos, k, tag >> 16)) goto errore;
            pos += k;
        } else {
            char tmp[1024], *p = tmp;
            int k = motore_voce(m, i, tmp, sizeof tmp);
            if (k < 0) {
                if (k < -65535 || !(p = malloc(-k))) goto errore;
                k = motore_voce(m, i, p, -k);
            }
            int ok = k >= 0 && x_voce(&l->v[i], p, k, motore_fine(m, i));
            if (p != tmp) free(p);
            if (!ok) goto errore;
        }
    }
    free(buf);
    return pos == len;
errore:
    free(buf); return 0;
}

static void x_avanza(float x, void *ud) {
    int *ultimo = ud, k = x < 0 ? 100 : (int)(x*20)*5;
    if (k == *ultimo) return;
    *ultimo = k;
    stato_da_thread(TR(L"Carico il modello  ·  %d%%",L"Loading the model  ·  %d%%"), k);
}
// Nel thread di calcolo: G.occupato impedisce alla finestra di toccare i motori.
static Motore *x_apri(PassoToken *a) {
    if (!*a->file || x_nel_catalogo(a->file)) return G.m;
    if (X.extra && !_stricmp(X.extra_file, a->file)) return X.extra;
    motore_chiudi(X.extra); X.extra = NULL;
    char err[512]; int ultimo = -1;
    motore_avanzamento(x_avanza, &ultimo);
    Motore *m = motore_apri(a->file, err, sizeof err);
    motore_avanzamento(NULL, NULL);
    if (m) snprintf(X.extra_file, sizeof X.extra_file, "%s", a->file);
    return X.extra = m;
}

static void x_lavoro(void *arg) {
    PassoToken *a = arg;
    Motore *m = a->remoto ? NULL : x_apri(a);
    if (!a->remoto && !m) { a->errore = 3; return; }
    if (m) { a->blocchi = motore_blocchi_gpu(m); a->strati = motore_n_strati(m); }
    a->errore = 1;
    if (!X.voc.n && !x_dizionario(a, m)) return;
    int n = X.voc.n ? X.voc.n : a->nuovo.n;
    const float *logit = a->remoto ?
        ds_prevedi(&X.ds, a->prompt, a->risposta, a->modo, a->ids, a->n, &a->usati, a->input) :
        motore_prevedi(m, a->prompt, a->ids, a->n, &a->usati);
    if (!logit) { if (!a->usati) a->errore = 2; return; }
    if (!a->remoto) memcpy(a->input,motore_input(m),a->usati*sizeof(int32_t));
    a->c = malloc(n * sizeof *a->c);
    if (a->c && ordina_logit(a->c, logit, n)) a->errore = 0;
}

static int x_filtra(void) {
    if (!X.c || !X.righe) return 0;
    int trovati=0;
    X.confine[0]=X.confine[1]=-1;
    wchar_t q[128] = {0}; GetWindowTextW(X.cerca, q, 128);
    for (wchar_t *p = q; *p; p++) if (*p == ' ') *p = L'·';
    wchar_t *fine;
    long id = wcstol(q+1, &fine, 10);
    int per_id = *q == '#' && q[1] && !*fine;
    int filtro = ComboBox_GetCurSel(X.filtro);
    X.nr = 0;
    for (int i = 0; i < X.voc.n; i++) {
        int a=i<X.dist.ramo[0].n, b=i<X.dist.ramo[1].n;
        if ((filtro==1 && !a) || (filtro==2 && !b) || (filtro==3 && !(a&&!b)) ||
            (filtro==4 && !(b&&!a)) || (filtro==5 && (a||b))) continue;
        int t = X.c[i].id;
        if (!*q || (per_id ? t == id : wcsstr(X.voc.v[t].titolo, q) != NULL)) {
            trovati++;
            int n=riga_con_cutoff(X.righe+X.nr,i,X.voc.n,&X.dist);
            X.nr+=n;
            if(n==2) for(int j=0;j<2;j++)
                if((-X.righe[X.nr-1]) & (1<<j)) X.confine[j]=X.nr-1;
        }
    }
    ListView_SetItemState(X.lista, -1, 0, LVIS_SELECTED | LVIS_FOCUSED);
    ListView_SetItemCount(X.lista, X.nr);
    if (X.nr) ListView_EnsureVisible(X.lista, 0, FALSE);
    InvalidateRect(X.lista, NULL, TRUE);
    for(int j=0;j<2;j++) EnableWindow(X.cutoff[j],X.confine[j]>=0);
    return trovati;
}

static void x_calcola(void) {
    if(V.grafico) InvalidateRect(V.grafico,NULL,FALSE);
    if (!X.c) return;
    wchar_t s[320];
    X.dist = distribuisci(X.c, X.voc.n, X.param[TEMP_X], X.param[MIN_A],
                           X.param[MIN_B], (int)X.param[TOP_K], X.param[TOP_P]);
    int trovati=x_filtra();
    swprintf(s,320,TR(L"%d di %d token    ·    %.3f bit",L"%d of %d tokens    ·    %.3f bits"),trovati,X.voc.n,X.dist.bit);
    virgola(s); SetWindowTextW(X.info,s);
}

static void x_scrivi_numero(int i) {
    wchar_t s[32];
    if(i==TOP_K) swprintf(s,32,L"%d",(int)X.param[i]);
    else {
        swprintf(s,32,L"%.5f",X.param[i]);
        int n=(int)wcslen(s), minimo=i==MIN_A || i==MIN_B ? 3 : 2;
        while(n>minimo+2 && s[n-1]==L'0') s[--n]=0;
        virgola(s);
    }
    X.aggiorno_numero=1;
    SetWindowTextW(X.valore[i],s);
    X.aggiorno_numero=0;
}

static void x_da_cursore(int i) {
    X.param[i]=x_slider(i)/(double)x_limiti[i].scala;
    x_scrivi_numero(i);
}

static void x_predefiniti(void) {
    for(int i=0;i<N_SLIDER;i++) {
        SendMessageW(X.slider[i],TBM_SETPOS,TRUE,x_limiti[i].iniziale);
        x_da_cursore(i);
    }
    x_calcola();
}

// Convalida l'intero campo, inclusi i testi incollati. Nessun arrotondamento
// al passo del cursore quando si calcolano probabilità e cutoff.
static int x_leggi_numero(int i,double *val) {
    wchar_t s[64]; GetWindowTextW(X.valore[i],s,64);
    const wchar_t *p=s;
    while(*p==' ' || *p=='\t') p++;
    int n=0, sep=0, dec=0, scala=1, cifre=0;
    for(;*p;p++) {
        if(*p>='0' && *p<='9') {
            if(sep && ++dec>5) return 0;
            n=n*10+(*p-'0');
            if(sep) scala*=10;
            if(n>1024*scala) return 0;
            cifre++;
        } else if((*p=='.' || *p==',') && !sep && i!=TOP_K) sep=1;
        else break;
    }
    while(*p==' ' || *p=='\t') p++;
    if(*p || !cifre) return 0;
    *val=(double)n/scala;
    return *val >= (double)x_limiti[i].minimo/x_limiti[i].scala &&
           *val <= (double)x_limiti[i].massimo/x_limiti[i].scala;
}

static void x_applica_numero(int i,double v) {
    if(X.param[i]==v) return;
    X.param[i]=v;
    SendMessageW(X.slider[i],TBM_SETPOS,TRUE,(int)round(v*x_limiti[i].scala));
    x_calcola();
}

static void x_nota_numero(int i,int errore) {
    const wchar_t *limiti[]={
        TR(L"Temperatura da 0 a 3",L"Temperature from 0 to 3"),
        TR(L"Min-P A da 0 a 1",L"Min-P A from 0 to 1"),
        TR(L"Min-P B da 0 a 1",L"Min-P B from 0 to 1"),
        TR(L"Top-K da 0 a 1024 (0 = tutti)",L"Top-K from 0 to 1024 (0 = all)"),
        TR(L"Top-P da 0,01 a 1",L"Top-P from 0.01 to 1")
    };
    stato(L"%ls  ·  %ls  ·  %ls",limiti[i],
        i==TOP_K?TR(L"Solo interi",L"Integers only"):TR(L"Fino a 5 decimali",L"Up to 5 decimal places"),
        errore?TR(L"Valore non valido",L"Invalid value"):TR(L"Invio conferma, Esc annulla",L"Enter to confirm, Esc to cancel"));
}

static void x_numero(int i,int cod) {
    if(X.aggiorno_numero || !V.pronto) return;
    double v;
    if(cod==EN_SETFOCUS) {
        X.prima[i]=X.param[i];
        x_nota_numero(i,0);
        PostMessageW(X.valore[i],EM_SETSEL,0,-1);
    } else if(cod==EN_CHANGE) {
        int ok=x_leggi_numero(i,&v);
        if(ok) x_applica_numero(i,v);
        x_nota_numero(i,!ok);
    } else if(cod==EN_KILLFOCUS) {
        int ok=x_leggi_numero(i,&v);
        x_applica_numero(i,ok?v:X.prima[i]);
        x_scrivi_numero(i);
        stato(L"%ls",ok?TR(L"Parametri di campionamento aggiornati.",L"Sampling parameters updated."):
            TR(L"Numero non valido. Ripristinato il valore precedente.",L"Invalid number. Previous value restored."));
    }
}

static int x_tasto_numero(HWND h,WPARAM tasto) {
    int i=GetDlgCtrlID(h)-XT_NUMERO;
    if(i<0 || i>=N_SLIDER || h!=X.valore[i]) return 0;
    double v;
    if(tasto==VK_ESCAPE) v=X.prima[i];
    else if(!x_leggi_numero(i,&v)) {
        x_nota_numero(i,1);
        SendMessageW(h,EM_SETSEL,0,-1);
        return 1;
    }
    x_applica_numero(i,v);
    X.prima[i]=v;
    x_scrivi_numero(i);
    SendMessageW(h,EM_SETSEL,0,-1);
    x_nota_numero(i,0);
    return 1;
}

// Ricomponi i byte prima di convertire in UTF-16, anche per caratteri divisi fra più ID.
static wchar_t *x_decodifica(const char *inizio, const int32_t *id, int n) {
    size_t len=strlen(inizio);
    for(int i=0;i<n;i++) len+=X.voc.v[id[i]].len;
    char *s=malloc(len+1);
    if(!s) return NULL;
    strcpy(s,inizio);
    size_t k=strlen(s);
    for(int i=0;i<n;i++) {
        VoceToken *v=&X.voc.v[id[i]];
        for(int j=0;j<v->len;j++) s[k++]=v->byte[j]?v->byte[j]:'?';
    }
    s[k]=0;
    wchar_t *w=W(s); free(s);
    size_t righe=0;
    for(size_t i=0;w[i];i++) if(w[i]=='\n' && (!i || w[i-1]!='\r')) righe++;
    if(!righe) return w;
    wchar_t *edit=malloc((wcslen(w)+righe+1)*sizeof(*w));
    if(!edit) return w;
    size_t j=0;
    for(size_t i=0;w[i];i++) {
        if(w[i]=='\n' && (!i || w[i-1]!='\r')) edit[j++]='\r';
        edit[j++]=w[i];
    }
    edit[j]=0; free(w);
    return edit;
}

static int x_percorso(int nodo,int radice,int32_t *ids) {
    int n=0;
    while(nodo>radice) {
        ids[n++]=X.nodi[nodo].id;
        nodo=X.nodi[nodo].padre;
    }
    for(int i=0;i<n/2;i++) {
        int v=ids[i]; ids[i]=ids[n-1-i]; ids[n-1-i]=v;
    }
    return n;
}

static void x_testo(PassoToken *a) {
    wchar_t *w=x_decodifica(a->risposta,a->ids,a->n);
    if(!w) return;
    X.scrivo=1;
    SetWindowTextW(X.risposta,w);
    X.scrivo=0;
    free(w);
    SendMessageW(X.risposta,EM_SETSEL,-1,-1);
    SendMessageW(X.risposta,WM_VSCROLL,SB_BOTTOM,0);
}

static void x_dettagli(int pannello) {
    X.pannello=pannello;
    SetWindowTextW(X.dettagli,L"");
    int32_t ids[4096];
    for(int j=0;j<(pannello==1?1:X.completate);j++) {
        int n=pannello==1?X.usati:x_percorso(X.foglia[j],X.partenza,ids);
        const int32_t *v=pannello==1?X.input_ids:ids;
        wchar_t *w=x_decodifica("",v,n);
        if(!w) continue;
        wchar_t titolo[90];
        if(pannello==1) wcscpy(titolo,TR(L"Contesto completo\r\n",L"Full context\r\n"));
        else swprintf(titolo,90,L"%lc%d   ·   %d token\r\n",X.prof?L'B':L'A',j+1,n);
        SendMessageW(X.dettagli,EM_REPLACESEL,0,(LPARAM)titolo);
        SendMessageW(X.dettagli,EM_REPLACESEL,0,(LPARAM)w); free(w);
        SendMessageW(X.dettagli,EM_REPLACESEL,0,(LPARAM)L"\r\n\r\n");
        if(pannello==1) {
            wchar_t *righe=calloc(90*n+1,sizeof(wchar_t));
            if(!righe) break;
            size_t k=0;
            for(int i=0;i<n;i++)
                k+=swprintf(righe+k,90,L"#%d    %.64ls\r\n",v[i],X.voc.v[v[i]].titolo);
            SendMessageW(X.dettagli,EM_REPLACESEL,0,(LPARAM)righe);
            free(righe);
        }
    }
    SendMessageW(X.dettagli,EM_SETSEL,0,0);
    SendMessageW(X.dettagli,WM_VSCROLL,SB_TOP,0);
    disponi();
}

static void x_nodo(int id, const wchar_t *nome) {
    int i = X.nn++, padre = id < 0 ? -1 : X.corrente;
    TVINSERTSTRUCTW in = {0};
    in.hParent = padre < 0 ? TVI_ROOT : X.nodi[padre].elemento;
    in.hInsertAfter = TVI_LAST;
    in.item.mask = TVIF_TEXT | TVIF_PARAM;
    in.item.pszText = (wchar_t *)nome; in.item.lParam = i;
    HTREEITEM h = TreeView_InsertItem(X.albero, &in);
    X.nodi[i] = (NodoToken){padre, id, h}; X.corrente = i;
    if (padre >= 0) TreeView_Expand(X.albero, in.hParent, TVE_EXPAND);
    TreeView_SelectItem(X.albero, h);
}

static void x_libera_passo(PassoToken *a) {
    free(a->c); free(a->prompt); free(a->risposta); x_libera(&a->nuovo); free(a);
}
// Gli EDIT multilinea di Windows usano CRLF, i prompt del browser LF.
static char *x_leggi(HWND h) {
    char *s=testo_u8(h), *d=s;
    for(char *p=s;*p;p++) {
        if(*p=='\r' && p[1]=='\n') continue;
        *d++=*p;
    }
    *d=0;
    return s;
}
static int x_avvia(void);
static int x_prossima(void) {
    // Ogni variante riparte dallo stesso nodo, anche dopo EOS.
    int i=X.completate++;
    X.foglia[i]=X.corrente;
    wchar_t nome[32]; swprintf(nome,32,L"%lc%d",X.prof?L'B':L'A',i+1);
    ComboBox_AddString(X.scegli,nome);
    X.corrente=X.partenza;
    X.altri=X.completate<X.batch ? X.max : 0;
    if(!X.altri) {
        X.batch=0;
        ComboBox_SetCurSel(X.scegli,0);
        x_dettagli(2);
    }
    return x_avvia();
}
static int x_avvia(void) {
    if (G.occupato || X.busy || (X.sorgente==CATALOGO && !x_pronto()) || (x_locale() && !*X.scelto)) return 0;
    KillTimer(G.win,TIMER_X); X.attesa=0;
    PassoToken *a = calloc(1, sizeof *a);
    if (!a) return 0;
    a->remoto = x_remoto(); a->seq=X.seq; a->inizio=GetTickCount64();
    a->modo=a->remoto?ComboBox_GetCurSel(X.modo):0;
    a->server = *server_attivo();
    if (x_locale()) strcpy(a->file, X.scelto);
    a->prompt = x_leggi(X.prompt);
    int nuovo=!X.nn;
    if (nuovo) { free(X.prefisso); X.prefisso=x_leggi(X.risposta); }
    a->risposta=_strdup(X.prefisso);
    if (!a->risposta || (!*a->prompt && (a->modo || !*a->risposta)) || (a->remoto && !ssh_valido(&a->server))) {
        SetWindowTextW(X.info,TR(L"Controlla il testo e il profilo SSH se usi DS4.",L"Check your text and SSH profile if using DS4."));
        X.errore=1;
        x_libera_passo(a); return 0;
    }
    if (!a->remoto) {
        size_t n=strlen(a->prompt)+strlen(a->risposta)+1;
        char *p=realloc(a->prompt,n);
        if (!p) { x_libera_passo(a); return 0; }
        a->prompt=strcat(p,a->risposta);
    }
    if (nuovo) x_nodo(-1,TR(L"Punto di partenza",L"Starting point"));
    a->n=x_percorso(X.corrente,0,a->ids);
    TreeView_SelectItem(X.albero,X.nodi[X.corrente].elemento);
    if (!nuovo) x_testo(a);
    X.fine = a->n && X.voc.v[a->ids[a->n-1]].fine;
    if (X.fine || !X.altri) {
        free(X.c); X.c=NULL; X.nr=0;
        ListView_SetItemCount(X.lista,0);
    }
    if (X.fine) {
        x_libera_passo(a);
        if (X.batch) return x_prossima();
        X.altri=X.usati=0;
        InvalidateRect(V.grafico,NULL,FALSE);
        SetWindowTextW(X.input,TR(L"▸  Input del modello",L"▸  Model input"));
        SetWindowTextW(X.info,TR(L"Fine della sequenza. Puoi annullare l’ultimo token.",L"End of sequence. You can undo the last token."));
        SetWindowTextW(X.live,L"EOS"); aggiorna_tasti(); return 0;
    }
    X.job=a; X.busy=1; X.ds.annulla=0;
    wchar_t stato_live[80];
    if(X.batch) swprintf(stato_live,80,L"%lc%d / %d    ·    %d / %d token",X.prof?L'B':L'A',X.completate+1,X.batch,X.max-X.altri,X.max);
    else wcscpy(stato_live,TR(L"Calcolo…",L"Computing…"));
    SetWindowTextW(X.live,stato_live);
    SetWindowTextW(X.info,a->remoto?TR(L"In attesa di DwarfStar via SSH…",L"Waiting for DwarfStar over SSH…"):
                                     TR(L"Calcolo del prossimo token…",L"Computing the next token…"));
    if (avvia(x_lavoro,a)) return 1;
    X.busy=0; x_ferma(); X.job=NULL; x_libera_passo(a); return 0;
}

static void x_scegli(int r, int profilo) {
    if (G.occupato || !X.c || r < 0 || r >= X.voc.n || X.fine) return;
    if (X.nn >= 4097) { x_ferma(); stato(TR(L"Albero pieno. Premi Prevedi per ricominciare.", L"Tree full. Press Predict to restart.")); return; }
    int id = X.c[r].id;
    wchar_t s[220];
    wchar_t prob[40];
    swprintf(prob, 40, L"%.4g%%", 100*X.c[r].peso/X.dist.somma); virgola(prob);
    swprintf(s, 220, L"%ls  ·  %ls  ·  %.120ls", profilo < 0 ? TR(L"Scelta", L"Manual") :
             profilo ? L"B" : L"A", prob, X.voc.v[id].titolo);
    x_nodo(id, s);
    if (!x_avvia()) x_ferma();
}

static void x_estrai(void) {
    int j = X.batch ? X.prof : ComboBox_GetCurSel(X.profilo) == 1;
    X.rng ^= X.rng << 13; X.rng ^= X.rng >> 17; X.rng ^= X.rng << 5;
    x_scegli(estrai_indice(X.c, X.dist.ramo[j], X.rng / 4294967296.), j);
}

static void x_finito(void) {
    PassoToken *a = X.job;
    X.job = NULL; X.busy = 0;
    if (a->nuovo.n && a->errore!=1) { X.voc = a->nuovo; a->nuovo = (Lessico){0}; }
    if (a->remoto && X.voc.n) {
        wchar_t *nome=W(X.ds.modello);
        SetWindowTextW(X.nome_server,nome); free(nome);
    }
    if (a->seq!=X.seq) {
        if (a->errore==1) { x_svuota(1); X.errore=1; }
        x_libera_passo(a); return;
    }
    if (!X.righe && !a->errore) {
        X.righe = malloc(sizeof(int)*(X.voc.n+2));
        if (!X.righe) a->errore = 1;
    }
    if (a->errore) {
        x_ferma(); X.usati=0;
        free(X.c); X.c = NULL; X.nr = 0;
        ListView_SetItemCount(X.lista, 0);
        if (a->errore != 2) x_svuota(1);
        SetWindowTextW(X.input,TR(L"▸  Input del modello",L"▸  Model input"));
        X.errore=1;
        SetWindowTextW(X.live,TR(L"Interrotto",L"Stopped"));
        SetWindowTextW(X.info, a->errore == 2 ? TR(L"Testo vuoto o contesto esaurito. Riduci il testo o torna indietro.", L"Empty text or context full. Shorten the text or go back.") :
            a->errore == 3 ? TR(L"Questo GGUF non si apre: formato non supportato o memoria insufficiente.", L"This GGUF does not open: unsupported format or not enough memory.") :
            X.ds.annulla ? TR(L"Connessione interrotta.", L"Connection stopped.") :
            a->remoto ? TR(L"DS4 non disponibile. Controlla profilo, chiave SSH, programma e modello sul server.", L"DS4 unavailable. Check SSH profile, key, executable and model on server.") :
            TR(L"Impossibile leggere i logit.", L"Cannot read logits."));
        wchar_t *messaggio=testo_di(X.info);
        stato(L"%ls",messaggio); free(messaggio);
    } else {
        free(X.c); X.c = a->c; a->c = NULL;
        X.usati=a->usati;
        memcpy(X.input_ids,a->input,X.usati*sizeof(int32_t));
        wchar_t b[140];
        swprintf(b,140,TR(L"▸  Input del modello   ·   %d / %d token",L"▸  Model input   ·   %d / %d tokens"),
                 X.usati,a->remoto?X.ds.contesto:motore_contesto());
        SetWindowTextW(X.input,b);
        if (!a->remoto) {
            X.disp=!a->blocchi?SU_CPU:a->blocchi>a->strati?SU_GPU:MISTO;
            if (X.disp==MISTO) swprintf(X.disp_testo,80,TR(L"CPU + GPU  ·  %d/%d strati su GPU",L"CPU + GPU  ·  %d/%d layers on GPU"),a->blocchi,a->strati);
            else wcscpy(X.disp_testo,X.disp==SU_CPU?L"CPU":L"GPU (CUDA)");
        }
        swprintf(b,140,L"●  Live   ·   %lu ms",(unsigned long)(GetTickCount64()-a->inizio));
        SetWindowTextW(X.live,b);
        x_calcola();
        stato(TR(L"%ls  ·  contesto di %d token  ·  %d scelte nel ramo", L"%ls  ·  %d context tokens  ·  %d choices in branch"),
              a->remoto ? L"DwarfStar / SSH" : L"llama.cpp", a->usati, a->n);
    }
    x_libera_passo(a);
    if (G.pagina != 4 || G.modello_in_coda >= 0) x_ferma();
    if (X.altri && X.c) { X.altri--; x_estrai(); }
    else if (X.batch && X.c) x_prossima();
    else if (G.prova == 9) prova_fine();
}

static void x_percento(wchar_t *s, double p) {
    if (p == 1) wcscpy(s,L"100%");
    else if (p && p < 0.00001) swprintf(s, 256, L"%.3g%%", p*100);
    else swprintf(s, 256, L"%.3f%%", p*100);
    virgola(s);
}

static int x_token_valido(int r) {
    return X.c && X.righe && r>=0 && r<X.nr && X.righe[r]>=0;
}

// Una sola riga a due colori quando A e B terminano sullo stesso token.
static void x_cutoff(HDC dc, RECT r, int mask) {
    int prima=SaveDC(dc);
    RECT client; GetClientRect(X.lista,&client);
    r.left=client.left; r.right=client.right;
    IntersectClipRect(dc,r.left,r.top,r.right,r.bottom);
    pieno(dc,r,CARTA);
    int x=px(8), cy=(r.top+r.bottom)/2, h=px(24);
    for(int j=0;j<2;j++) if(mask & (1<<j)) {
        COLORREF c=j?MENTA:INDACO, sf=j?ACQUA:LILLA;
        RECT chip=area(x,cy-h/2,px(91),h);
        tondo(dc,chip,sf,sf,6);
        scritta(dc,chip,j?L"Cutoff B":L"Cutoff A",G.font_b,c,DT_CENTER);
        x=chip.right+px(6);
    }
    int n = X.dist.ramo[mask==2].n;
    wchar_t rango[64];
    swprintf(rango,64,TR(L"dopo il token %d", L"after token %d"),n);
    scritta(dc,area(x+px(4),r.top,px(172),r.bottom-r.top),rango,V.piccolo,SECONDARIO,0);
    for(int i=0,xx=x+px(178);xx<r.right-px(12);xx+=px(10),i++) {
        COLORREF c=mask==2 || (mask==3 && (i&1)) ? MENTA : INDACO;
        pieno(dc,area(xx,cy-px(1),px(6),px(2)),c);
    }
    RestoreDC(dc,prima);
}
static LRESULT x_lista(NMHDR *nm) {
    if (nm->code == LVN_GETDISPINFOW) {
        LVITEMW *item = &((NMLVDISPINFOW *)nm)->item;
        if (!(item->mask & LVIF_TEXT) || !X.c || item->iItem < 0 || item->iItem >= X.nr) return 0;
        int i = X.righe[item->iItem];
        if(i<0) {
            const wchar_t *titolo=i==-3?L"Cutoff A + B":i==-1?L"Cutoff A":L"Cutoff B";
            if(item->pszText && item->cchTextMax>0)
                lstrcpynW(item->pszText,item->iSubItem==1?titolo:L"",item->cchTextMax);
            return 0;
        }
        Candidato c = X.c[i];
        wchar_t s[256] = L"";
        switch (item->iSubItem) {
        case 0: swprintf(s, 256, L"%d", i+1); break;
        case 1: swprintf(s, 256, L"%.250ls", X.voc.v[c.id].titolo); break;

        case 2: x_percento(s, c.peso / X.dist.somma); break;
        case 3: x_percento(s, c.peso); break;
        case 4: case 5: {
            Filtro f = X.dist.ramo[item->iSubItem-4];
            if (i < f.n) x_percento(s, c.peso / f.somma);
            else wcscpy(s, L"—");
            break;
        }
        }
        if (item->pszText && item->cchTextMax > 0) lstrcpynW(item->pszText, s, item->cchTextMax);
    } else if (nm->code == NM_CUSTOMDRAW) {
        NMLVCUSTOMDRAW *cd = (NMLVCUSTOMDRAW *)nm;
        DWORD fase = cd->nmcd.dwDrawStage;
        if (fase == CDDS_PREPAINT) return CDRF_NOTIFYITEMDRAW;
        if (fase == CDDS_ITEMPREPAINT) {
            int r=(int)cd->nmcd.dwItemSpec;
            // Al passaggio del mouse Windows misura la riga con un rettangolo vuoto: non è un disegno.
            if(IsRectEmpty(&cd->nmcd.rc)) return x_token_valido(r)?CDRF_DODEFAULT:CDRF_SKIPDEFAULT;
            if(x_token_valido(r)) { riga_scelta(cd); return CDRF_NOTIFYSUBITEMDRAW; }
            if(X.c && r>=0 && r<X.nr) x_cutoff(cd->nmcd.hdc,cd->nmcd.rc,-X.righe[r]);
            return CDRF_SKIPDEFAULT;
        }
        if (fase == (CDDS_ITEMPREPAINT | CDDS_SUBITEM) && cd->nmcd.dwItemSpec < (DWORD)X.nr) {
            int i = X.righe[cd->nmcd.dwItemSpec], col = cd->iSubItem;
            if(i<0) return CDRF_SKIPDEFAULT;
            int scelta = riga_scelta(cd);
            cd->clrTextBk = scelta ? SCELTA : i%2 ? RGB(247,248,251) : RGB(255,255,255);
            cd->clrText = RGB(35,40,52);
            if (col == 1) cd->clrText=INDACO;
            if (col == 2) {
                RECT rc;
                if (ListView_GetSubItemRect(X.lista,(int)cd->nmcd.dwItemSpec,col,LVIR_BOUNDS,&rc)) {
                    HDC dc=cd->nmcd.hdc;
                    pieno(dc,rc,cd->clrTextBk);
                    InflateRect(&rc,-px(5),-px(3));
                    RECT barra=rc;
                    barra.left=barra.right-(int)round((barra.right-barra.left)*X.c[i].peso);
                    tondo(dc,barra,scelta?RGB(200,190,248):LILLA,scelta?RGB(200,190,248):LILLA,4);
                    wchar_t valore[256]; x_percento(valore,X.c[i].peso/X.dist.somma);
                    rc.right-=px(5); scritta(dc,rc,valore,V.dati,INCHIOSTRO,DT_RIGHT);
                    return CDRF_SKIPDEFAULT;
                }
            }
            if (col==4 || col==5)
                cd->clrText=i<X.dist.ramo[col-4].n?(col==4?INDACO:MENTA):SECONDARIO;
        }
    } else if (nm->code==NM_CLICK || nm->code==LVN_HOTTRACK) {
        // ID e logit nella riga di stato, anche solo passando col mouse: un riquadro coprirebbe la riga sotto.
        static int ultimo=-1;
        int i=nm->code==NM_CLICK?((NMITEMACTIVATE *)nm)->iItem:((NMLISTVIEW *)nm)->iItem;
        if(nm->code==LVN_HOTTRACK && (i==ultimo || G.occupato)) return 0;
        ultimo=i;
        if(x_token_valido(i)) {
            Candidato c=X.c[X.righe[i]];
            stato(L"#%d    ·    Logit %.5f    ·    %.120ls",c.id,c.logit,X.voc.v[c.id].titolo);
        }
    } else if (nm->code == NM_DBLCLK || nm->code == NM_RETURN) {
        int i = nm->code == NM_DBLCLK ? ((NMITEMACTIVATE *)nm)->iItem : ListView_GetNextItem(X.lista, -1, LVNI_SELECTED);
        if (x_token_valido(i)) x_scegli(X.righe[i], -1);
    }
    return 0;
}

static LRESULT CALLBACK x_tabella(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR id,DWORD_PTR dato) {
    if(msg==WM_LBUTTONDOWN || msg==WM_LBUTTONDBLCLK) {
        LVHITTESTINFO hit={.pt={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)}};
        int r=ListView_SubItemHitTest(h,&hit);
        if(r>=0 && !x_token_valido(r)) return 0;
    }
    if(msg==WM_KEYDOWN && (wp==VK_UP || wp==VK_DOWN || wp==VK_END)) {
        int dir=wp==VK_DOWN?1:-1;
        int r=wp==VK_END?X.nr-1:ListView_GetNextItem(h,-1,LVNI_FOCUSED)+dir;
        if(r>=0 && r<X.nr && !x_token_valido(r)) {
            r+=dir;
            if(x_token_valido(r)) {
                ListView_SetItemState(h,r,LVIS_SELECTED|LVIS_FOCUSED,LVIS_SELECTED|LVIS_FOCUSED);
                ListView_EnsureVisible(h,r,FALSE);
            }
            return 0;
        }
    }
    return DefSubclassProc(h,msg,wp,lp);
}

static void x_vai_nodo(int i) {
    if (i < 0 || i >= X.nn || G.occupato) return;
    X.corrente = i; X.pannello=0; x_ferma(); x_avvia();
}

static void x_timer(void) {
    if (G.occupato && G.pagina==4) return;
    KillTimer(G.win,TIMER_X); X.attesa=0;
    if (G.pagina==4 && x_pronto()) x_avvia();
}
// Modello appena scelto o caricato: se c'è già un testo la previsione parte da sola.
static void x_prevedi(void) {
    if (G.pagina==4 && !x_remoto() && !X.c && x_pronto() &&
        (GetWindowTextLengthW(X.prompt) || GetWindowTextLengthW(X.risposta))) x_avvia();
}
static void x_modifica(void) {
    x_svuota(0);
    KillTimer(G.win,TIMER_X); X.attesa=0;
    if (!G.prova && x_pronto() &&
        (GetWindowTextLengthW(X.prompt) || (!ComboBox_GetCurSel(X.modo) && GetWindowTextLengthW(X.risposta)))) {
        X.attesa=1; SetTimer(G.win,TIMER_X,300,NULL);
    }
    aggiorna_tasti();
}
// Il menu: prima ciò che è sul PC (catalogo, altri GGUF, Ollama), poi il catalogo da scaricare.
static void x_elenca(void) {
    if (!X.file) return;
    locale_cerca(&X.locali);
    VoceMenu *v=calloc(N_CAT+X.locali.n+1,sizeof *v);
    if (!v) return;
    int n=0;
    for (int presente=1;presente>=0;presente--) {
        for (int i=0;i<N_CAT;i++) {
            char p[MAX_PATH]; int ok=percorso_modello(i,p,sizeof p);
            if (ok!=presente || (!ok && !CAT[i].dl_url)) continue;
            v[n].mod=i; v[n].presente=ok;
            if (ok) snprintf(v[n].file,sizeof v->file,"%s",p);
            swprintf(v[n].nome,MAX_PATH,L"%hs",CAT[i].nome);
            swprintf(v[n++].peso,32,L"%.1f GB",(ok?(double)dimensione(p):(double)CAT[i].dl_byte)/1e9);
        }
        for (int i=0;presente && i<X.locali.n;i++) {
            FileLocale *f=&X.locali.v[i]; int doppio=0;
            for (int j=0;j<n;j++) doppio|=v[j].mod>=0 && !_stricmp(v[j].file,f->file);
            if (doppio) continue;
            v[n].mod=-1; v[n].presente=1; v[n].ollama=f->ollama;
            strcpy(v[n].file,f->file); wcscpy(v[n].nome,f->nome);
            swprintf(v[n++].peso,32,L"%.1f GB",dimensione(f->file)/1e9);
        }
    }
    for (int i=0;i<n;i++) virgola(v[i].peso);
    int uguale=n==X.n_voci && !memcmp(v,X.voci,n*sizeof *v);
    free(X.voci); X.voci=v; X.n_voci=n;
    if (!uguale) {
        ComboBox_ResetContent(X.file);
        for (int i=0;i<n;i++) ComboBox_AddString(X.file,v[i].nome);
        X.voce=-2;
    }
    x_allinea();
}
static void x_libera_extra(void) { motore_chiudi(X.extra); X.extra=NULL; X.disp=IN_ATTESA; }
static void x_apri_file(const char *file) {
    snprintf(X.scelto,sizeof X.scelto,"%s",file);
    X.sorgente=SUL_PC; X.disp=IN_ATTESA;
    x_svuota(1);
}
static void x_scegli_voce(int i) {
    if (i<0 || i>=X.n_voci || (i==X.voce && x_pronto())) return;
    VoceMenu *v=&X.voci[i];
    int mod=v->mod;
    if (!G.prova) { wchar_t *w=mod<0?W(v->file):NULL; ini_scrivi(L"gguf",w?w:L""); free(w); }
    if (mod<0) {
        x_apri_file(v->file);
        x_avvia(); aggiorna_tasti();
        return;
    }
    if (x_locale()) { x_libera_extra(); X.sorgente=CATALOGO; x_svuota(1); }
    cambia_modello(mod);
    x_prevedi(); x_allinea(); aggiorna_tasti();
}
static void steering_sorgente(void);
static void x_usa_remoto(int si) {
    Button_SetCheck(X.sorgenti[0],si?BST_UNCHECKED:BST_CHECKED);
    Button_SetCheck(X.sorgenti[1],si?BST_CHECKED:BST_UNCHECKED);
    if (si==x_remoto()) return;
    KillTimer(G.win,TIMER_X); X.attesa=0;
    if (si) { X.locale_prima=X.sorgente; if (x_locale()) x_libera_extra(); X.sorgente=DWARFSTAR; }
    else X.sorgente=X.locale_prima;
    x_svuota(1);
    ComboBox_SetCurSel(X.modo,si?1:0);
    steering_sorgente();
    stato(L"");
    aggiorna_tasti();
}
static int x_limite(void) {
    int n=(int)numero(X.limite,0);
    if(n<1 || n>512) {
        stato(TR(L"Imposta un limite fra 1 e 512 token.",L"Set a limit of 1 to 512 tokens."));
        SetFocus(X.limite); return 0;
    }
    return n;
}
static void x_comando(int id, int cod) {
    if(X.scrivo || !V.pronto || !X.lista) return;
    if((id==XT_CUTOFF_A || id==XT_CUTOFF_B) && cod==BN_CLICKED) {
        int r=X.confine[id==XT_CUTOFF_B];
        if(X.c && r>=0 && r<X.nr) {
            int pagina=ListView_GetCountPerPage(X.lista);
            int fine=r+pagina/2;
            if(fine>=X.nr) fine=X.nr-1;
            ListView_EnsureVisible(X.lista,fine,FALSE);
            int inizio=r-pagina/2;
            ListView_EnsureVisible(X.lista,inizio>0?inizio:0,FALSE);
            ListView_EnsureVisible(X.lista,r,FALSE);
            SetFocus(X.lista);
        }
        return;
    }
    if ((id==XT_CERCA && cod==EN_CHANGE) || (id==XT_FILTRO && cod==CBN_SELCHANGE)) { x_calcola(); return; }
    if (((id==XT_PROMPT || id==XT_REPLY) && cod==EN_CHANGE) || (id==XT_MODO && cod==CBN_SELCHANGE)) {
        x_modifica(); return;
    }
    if ((id==XT_RESET || id==XT_PULISCI) && cod==BN_CLICKED) {
        X.scrivo=1;
        if(id==XT_RESET) SetWindowTextW(X.prompt,L"");
        SetWindowTextW(X.risposta,L""); X.scrivo=0;
        x_modifica(); SetFocus(id==XT_RESET?X.prompt:X.risposta); return;
    }
    if (id==XT_STOP && cod==BN_CLICKED) {
        int serie=X.batch || X.altri;
        x_ferma();
        if (X.busy && x_remoto() && !serie) InterlockedExchange(&X.ds.annulla,1);
        EnableWindow(X.stop,FALSE); return;
    }
    if (cod==BN_CLICKED && (id==XT_GRAF || id==XT_RAMI || id==XT_CHIUDI)) {
        if(id==XT_GRAF) X.graf_esteso=!X.graf_esteso;
        if(id==XT_RAMI) X.mostra_rami=!X.mostra_rami;
        if(id==XT_CHIUDI) X.pannello=0;
        disponi(); return;
    }
    if (X.busy || G.occupato) return;
    if (id==XT_HOST && cod==BN_CLICKED) { server_impostazioni(); return; }
    if (id==XT_FILE && (cod==CBN_SELENDOK || (cod==CBN_SELCHANGE && !ComboBox_GetDroppedState(X.file)))) {
        x_scegli_voce(ComboBox_GetCurSel(X.file)); return;
    }
    if (id==XT_FILE && cod==CBN_DROPDOWN) { x_elenca(); return; }
    if (id==XT_FILE && cod==CBN_CLOSEUP) { PostMessageW(G.win,WM_COMMAND,MAKEWPARAM(XT_FILE,0xFFF),0); return; }
    if (id==XT_FILE && cod==0xFFF) { x_allinea(); return; }
    if (cod!=BN_CLICKED) return;
    switch(id) {
    case XT_LOCALE: case XT_DS: x_usa_remoto(id==XT_DS); break;
    case XT_VAI:
        if (x_azione()==ANNULLA) { G.ferma_download=1; aggiorna_tasti(); break; }
        if (X.sorgente==CATALOGO && !x_pronto()) { SendMessageW(G.win,WM_COMMAND,ID_SCARICA_MODELLO,0); break; }
        if (X.nn>=4097) x_svuota(0);
        X.collegato=x_remoto(); X.pannello=0;
        if(!x_avvia()) { X.collegato=0; aggiorna_tasti(); } break;
    case XT_INDIETRO: if(X.corrente) x_vai_nodo(X.nodi[X.corrente].padre); break;
    case XT_PASSO: case XT_AUTO: case XT_A: case XT_B:
        if (!X.c) break;
        X.max=id==XT_PASSO?1:x_limite();
        if (!X.max) break;
        X.pannello=0;
        if (id==XT_A || id==XT_B) {
            X.prof=id==XT_B; X.partenza=X.corrente;
            X.completate=0; ComboBox_ResetContent(X.scegli);
            X.batch=ComboBox_GetCurSel(X.quanti)+1;
            if(X.nn+X.batch*X.max>4097) {
                x_ferma(); stato(TR(L"Riduci le varianti o il limite di token per questo ramo.",L"Reduce the number of variants or tokens for this branch.")); break;
            }
        }
        X.altri=X.max-1; x_estrai(); break;
    case XT_INPUT:
        if(X.pannello==1) { X.pannello=0; disponi(); } else x_dettagli(1);
        break;
    case XT_VARIANTI: x_dettagli(2); break;
    case XT_USA: {
        int i=ComboBox_GetCurSel(X.scegli);
        if(i>=0 && i<X.completate) x_vai_nodo(X.foglia[i]);
        break;
    }
    case XT_DEFAULT: x_predefiniti(); break;
    }
}

static HWND x_bt(int id,const wchar_t *titolo) {
    return crea(L"BUTTON",titolo,BS_PUSHBUTTON|WS_TABSTOP,0,id,4);
}
static HWND x_menu(int id,const wchar_t **v,int n,int scelta) {
    HWND h=crea(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP,0,id,4);
    for(int i=0;i<n;i++) ComboBox_AddString(h,v[i]);
    ComboBox_SetCurSel(h,scelta);
    return h;
}

static void x_crea(void) {
    X.rng = GetTickCount() | 1;
    X.prompt = crea(L"EDIT", TR(L"La capitale dell’Italia è", L"The capital of Italy is"),
        ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL | WS_VSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, XT_PROMPT, 4);
    X.risposta = crea(L"EDIT", L"", ES_MULTILINE | ES_WANTRETURN | ES_AUTOVSCROLL | WS_VSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, XT_REPLY, 4);
    SendMessageW(X.prompt,EM_SETLIMITTEXT,32767,0);
    SendMessageW(X.risposta,EM_SETLIMITTEXT,65535,0);
    X.modo=x_menu(XT_MODO,(const wchar_t *[]){TR(L"Testo libero",L"Raw text"),
        TR(L"Chat · risposta diretta",L"Chat · direct reply"), TR(L"Chat · ragionamento",L"Chat · reasoning")},3,0);
    X.filtro=x_menu(XT_FILTRO,(const wchar_t *[]){TR(L"Tutti i token",L"All tokens"),TR(L"Ammessi in A",L"Kept in A"),
        TR(L"Ammessi in B",L"Kept in B"),TR(L"Solo A",L"Only A"),TR(L"Solo B",L"Only B"),TR(L"Esclusi",L"Excluded")},6,0);
    X.quanti=x_menu(0,(const wchar_t *[]){L"1",L"2",L"3",L"4",L"5",L"6",L"7",L"8"},8,3);
    X.limite=crea(L"EDIT",L"64",ES_NUMBER|WS_TABSTOP,0,0,4);
    SendMessageW(X.limite,EM_SETLIMITTEXT,3,0);
    X.genera[0]=x_bt(XT_A,TR(L"Genera A",L"Generate A"));
    X.genera[1]=x_bt(XT_B,TR(L"Genera B",L"Generate B"));
    X.reset=x_bt(XT_RESET,TR(L"Svuota tutto",L"Clear both"));
    X.pulisci=x_bt(XT_PULISCI,TR(L"Svuota risposta",L"Clear reply"));
    X.input=x_bt(XT_INPUT,L"");
    X.rami=x_bt(XT_RAMI,L"");
    X.graf=x_bt(XT_GRAF,TR(L"Grafico",L"Chart"));
    X.varianti=x_bt(XT_VARIANTI,TR(L"Varianti",L"Variants"));
    X.scegli=x_menu(0,NULL,0,-1);
    X.usa=x_bt(XT_USA,TR(L"Usa variante",L"Use variant"));
    X.chiudi=x_bt(XT_CHIUDI,TR(L"Mostra token",L"Show tokens"));
    X.ripristina=x_bt(XT_DEFAULT,TR(L"Ripristina",L"Reset"));
    X.dettagli=crea(L"EDIT",L"",ES_MULTILINE|ES_READONLY|WS_VSCROLL|WS_TABSTOP,0,0,4);
    SendMessageW(X.dettagli,EM_SETLIMITTEXT,5000000,0);
    X.nome_server=etichetta_statica(L"",4);
    X.live=crea(L"STATIC",L"",SS_RIGHT|SS_CENTERIMAGE,0,-1,4);
    X.file = x_menu(XT_FILE,NULL,0,-1);
    X.voce=-1;
    X.sorgenti[0]=crea(L"BUTTON",L"Ollama",BS_AUTORADIOBUTTON|WS_GROUP|WS_TABSTOP,0,XT_LOCALE,4);
    X.sorgenti[1]=crea(L"BUTTON",L"DwarfStar",BS_AUTORADIOBUTTON,0,XT_DS,4);
    Button_SetCheck(X.sorgenti[0],BST_CHECKED);
    X.host = crea(L"BUTTON", server_attivo()->nome, BS_PUSHBUTTON | WS_TABSTOP | WS_GROUP, 0, XT_HOST, 4);
    X.vai = crea(L"BUTTON", TR(L"Prevedi", L"Predict"), BS_PUSHBUTTON | WS_TABSTOP, 0, XT_VAI, 4);
    X.profilo = crea(L"COMBOBOX", L"", CBS_DROPDOWNLIST | WS_TABSTOP, 0, XT_PROFILO, 4);
    ComboBox_AddString(X.profilo, TR(L"Profilo A", L"Profile A"));
    ComboBox_AddString(X.profilo, TR(L"Profilo B", L"Profile B"));
    ComboBox_SetCurSel(X.profilo, 0);
    X.passo = crea(L"BUTTON", TR(L"Un token", L"One token"), BS_PUSHBUTTON | WS_TABSTOP, 0, XT_PASSO, 4);
    X.auto_bt = crea(L"BUTTON", TR(L"▶ Avvia", L"▶ Run"), BS_PUSHBUTTON | WS_TABSTOP, 0, XT_AUTO, 4);
    X.stop = crea(L"BUTTON", TR(L"Ferma", L"Stop"), BS_PUSHBUTTON | WS_TABSTOP, 0, XT_STOP, 4);
    X.indietro = crea(L"BUTTON", TR(L"Annulla token", L"Undo token"), BS_PUSHBUTTON | WS_TABSTOP, 0, XT_INDIETRO, 4);
    X.cutoff[0]=x_bt(XT_CUTOFF_A,L"↓  Cutoff A");
    X.cutoff[1]=x_bt(XT_CUTOFF_B,L"↓  Cutoff B");
    X.info = etichetta_statica(L"", 4);
    X.guida = etichetta_statica(L"",4);
    X.cerca = crea(L"EDIT", L"", ES_AUTOHSCROLL | WS_TABSTOP, WS_EX_CLIENTEDGE, XT_CERCA, 4);
    SendMessageW(X.cerca, EM_SETCUEBANNER, TRUE, (LPARAM)TR(L"Cerca token o #ID", L"Search token or #ID"));
    SendMessageW(X.cerca, EM_SETLIMITTEXT, 127, 0);
    X.lista = crea(WC_LISTVIEWW, L"", LVS_REPORT | LVS_OWNERDATA | LVS_SINGLESEL | LVS_SHOWSELALWAYS | WS_TABSTOP,
                   WS_EX_CLIENTEDGE, XT_LISTA, 4);
    const wchar_t *titoli[] = {L"#", L"Token", TR(L"Probabilità", L"Probability"),
        TR(L"Relativa", L"Relative"), TR(L"Dopo A", L"After A"), TR(L"Dopo B", L"After B")};
    int larg[] = {64,182,132,110,110,110};
    lv_colonne(X.lista, titoli, larg, 6);
    SetWindowSubclass(X.lista,x_tabella,1,0);
    for(int col=2;col<6;col++) {
        LVCOLUMNW fmt={.mask=LVCF_FMT,.fmt=LVCFMT_RIGHT};
        ListView_SetColumn(X.lista,col,&fmt);
    }
    X.albero = crea(WC_TREEVIEWW, L"", TVS_HASLINES | TVS_HASBUTTONS | TVS_LINESATROOT | TVS_SHOWSELALWAYS |
                    WS_TABSTOP, WS_EX_CLIENTEDGE, XT_ALBERO, 4);
    TreeView_SetIndent(X.albero, px(12));
    for(int i=0;i<N_SLIDER;i++) {
        X.valore[i]=crea(L"EDIT",L"",ES_CENTER|ES_AUTOHSCROLL|WS_TABSTOP,0,XT_NUMERO+i,4);
        SendMessageW(X.valore[i],EM_SETLIMITTEXT,32,0);
    }
    for(int i=0;i<N_SLIDER;i++) {
        X.slider[i]=crea(TRACKBAR_CLASSW,L"",TBS_NOTICKS|WS_TABSTOP,0,800+i,4);
        SendMessageW(X.slider[i],TBM_SETRANGE,TRUE,MAKELPARAM(x_limiti[i].minimo,x_limiti[i].massimo));
        SendMessageW(X.slider[i],TBM_SETPAGESIZE,0,i==TOP_K?10:5);
    }
    x_predefiniti(); x_svuota(0);
}
