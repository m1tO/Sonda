// Stile dei controlli Win32. Tastiera, accessibilità e notifiche restano native.
static int tipo_pulsante(HWND h) { return GetWindowLongW(h,GWL_STYLE)&BS_TYPEMASK; }
// Stato e dimensione a destra del nome: «Sul PC  6,9 GB» oppure «↓ Da scaricare  16,4 GB».
// Restituisce lo spazio occupato, così il nome non ci finisce sotto.
static int ui_peso(HDC dc, RECT r, const VoceMenu *v, int acceso) {
    int peso=px(72), stato_l=px(v->presente?62:112);
    COLORREF c=!acceso?RGB(107,118,142):v->presente?MENTA:SECONDARIO;
    scritta(dc,area(r.right-peso,r.top,peso,r.bottom-r.top),v->peso,V.piccolo,acceso?SECONDARIO:c,DT_RIGHT);
    int x=r.right-peso-stato_l, cy=(r.top+r.bottom)/2;
    if(!v->presente) {
        HPEN p=CreatePen(PS_SOLID,px(2),c); HGDIOBJ old=SelectObject(dc,p);
        int f=x+px(7);
        MoveToEx(dc,f,cy-px(6),NULL); LineTo(dc,f,cy+px(4));
        MoveToEx(dc,f-px(4),cy,NULL); LineTo(dc,f,cy+px(4)); LineTo(dc,f+px(5),cy-px(1));
        SelectObject(dc,old); DeleteObject(p);
        x+=px(18); stato_l-=px(18);
    }
    scritta(dc,area(x,r.top,stato_l,r.bottom-r.top),v->ollama?L"Ollama":v->presente?TR(L"Sul PC",L"On PC"):TR(L"Da scaricare",L"To download"),V.piccolo,c,0);
    return peso+px(v->presente?62:112)+px(8);
}
// Righe dei menu a tendina, coi colori di Sonda invece del blu di Windows.
static void ui_voce(const DRAWITEMSTRUCT *d) {
    if(d->itemState&ODS_COMBOBOXEDIT) { InvalidateRect(d->hwndItem,NULL,FALSE); return; }   // chiuso: ui_pulsante
    if(d->itemID==(UINT)-1) return;
    RECT r={0,0,d->rcItem.right-d->rcItem.left,d->rcItem.bottom-d->rcItem.top};
    HDC dc=CreateCompatibleDC(d->hDC); HBITMAP b=CreateCompatibleBitmap(d->hDC,r.right,r.bottom);
    HGDIOBJ prima=SelectObject(dc,b);
    int n=(int)d->itemID, len=(int)SendMessageW(d->hwndItem,CB_GETLBTEXTLEN,n,0);
    wchar_t *s=calloc(len>0?len+1:1,sizeof *s);
    if(s && len>0) SendMessageW(d->hwndItem,CB_GETLBTEXT,n,(LPARAM)s);
    pieno(dc,r,d->itemState&ODS_SELECTED?LILLA:CARTA);
    RECT t=r; t.left+=px(12); t.right-=px(12);
    int scelto=0;
    if(d->hwndItem==X.file && n<X.n_voci) {
        scelto=n==X.voce;
        if(n && X.voci[n-1].presente && !X.voci[n].presente) pieno(dc,area(0,0,r.right,1),RGB(199,207,225));
        if(scelto) {
            HPEN p=CreatePen(PS_SOLID,px(2),INDACO); HGDIOBJ old=SelectObject(dc,p);
            int x=t.left, cy=r.bottom/2;
            MoveToEx(dc,x,cy,NULL); LineTo(dc,x+px(4),cy+px(4)); LineTo(dc,x+px(12),cy-px(5));
            SelectObject(dc,old); DeleteObject(p);
        }
        t.right-=ui_peso(dc,t,&X.voci[n],1);
        t.left+=px(22);
    }
    if(s) scritta(dc,t,s,scelto?G.font_b:G.font,scelto?INDACO:INCHIOSTRO,0);
    free(s);
    BitBlt(d->hDC,d->rcItem.left,d->rcItem.top,r.right,r.bottom,dc,0,0,SRCCOPY);
    SelectObject(dc,prima); DeleteObject(b); DeleteDC(dc);
}
// Tasti con la sola icona: la scritta resta come nome del tasto e come suggerimento al passaggio del mouse.
static const wchar_t *ui_icona(HWND h) {
    if(h==G.impostazioni) return L"\xE713";                                  // ingranaggio
    if(h==G.pulisci_st || h==X.reset || h==X.pulisci) return L"\xE74D";       // cestino
    return NULL;
}
static void ui_suggerimento(HWND h) {
    static HWND tip;
    if(!tip) tip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,NULL,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,
        CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,G.win,NULL,GetModuleHandleW(NULL),NULL);
    wchar_t s[80]; GetWindowTextW(h,s,80);
    TOOLINFOW t={.cbSize=TTTOOLINFOW_V2_SIZE,.uFlags=TTF_IDISHWND|TTF_SUBCLASS,.hwnd=G.win,.uId=(UINT_PTR)h,.lpszText=s};
    SendMessageW(tip,TTM_ADDTOOLW,0,(LPARAM)&t);
}
static void ui_pulsante(HDC dc, HWND h, RECT r, int combo) {
    wchar_t s[320]={0}; GetWindowTextW(h,s,320);
    if(h==G.cb_modello && !s[0]) wcscpy(s,TR(L"Scegli un modello…",L"Choose a model…"));
    if(h==X.file && !s[0]) wcscpy(s,TR(L"Scegli un modello…",L"Choose a model…"));
    int on=IsWindowEnabled(h), hover=h==V.sopra && on, focus=GetFocus()==h;
    int stato=combo?0:(int)SendMessageW(h,BM_GETSTATE,0,0);
    int prim=h==G.analizza || h==G.confronta || h==G.genera || h==G.mostra || h==X.passo || h==G.salva || (h==X.vai && X.manca);
    int altro=h==X.auto_bt || h==X.genera[0] || h==X.cutoff[0] || h==G.suggerisci || h==G.bt_modello;
    int radio=!combo && (tipo_pulsante(h)==BS_AUTORADIOBUTTON || tipo_pulsante(h)==BS_AUTOCHECKBOX);
    int scelto=radio && (stato&BST_CHECKED), premuto=stato&BST_PUSHED;
    COLORREF sf=prim?INDACO:altro||scelto?LILLA:CARTA;
    COLORREF testo=prim?CARTA:altro||scelto?INDACO:INCHIOSTRO;
    COLORREF bordo=prim?INDACO:altro||scelto?RGB(204,198,248):RGB(199,207,225);
    if(h==X.genera[1] || h==X.cutoff[1]) { sf=ACQUA; testo=MENTA; bordo=RGB(191,231,220); }
    if(h==X.indietro || h==X.input || h==X.ripristina) {
        sf=bordo=CARTA; testo=SECONDARIO;
        if(!on) { sf=TELA; testo=RGB(154,160,180); }
    }
    else if (!on) { sf=TELA; testo=RGB(107,118,142); bordo=BORDO; }
    else if (hover||premuto) {
        sf=mescola(sf,prim?RGB(28,16,105):INDACO,premuto?.19:hover&&prim?.16:.07); bordo=INDACO;
    }
    pieno(dc,r,CARTA);
    tondo(dc,r,sf,focus?INDACO:bordo,7);
    if (focus) { RECT a=r; InflateRect(&a,-px(3),-px(3)); tondo(dc,a,sf,prim?CARTA:RGB(155,146,238),5); }
    const wchar_t *icona=ui_icona(h);
    if (icona) { scritta(dc,r,icona,V.icone,on?(hover?INDACO:SECONDARIO):RGB(178,185,203),DT_CENTER); return; }
    int cy=r.bottom/2;
    if (combo) {
        int x=r.right-px(16);
        HPEN p=CreatePen(PS_SOLID,px(2),testo); HGDIOBJ old=SelectObject(dc,p);
        MoveToEx(dc,x-px(5),cy-px(2),NULL); LineTo(dc,x,cy+px(3)); LineTo(dc,x+px(5),cy-px(2));
        SelectObject(dc,old); DeleteObject(p); r.right-=px(h==X.profilo?21:30);
    }
    if (radio) {
        int x=px(17);
        tondo(dc,area(x-px(7),cy-px(7),px(14),px(14)),CARTA,scelto?INDACO:SECONDARIO,7);
        if(scelto) tondo(dc,area(x-px(4),cy-px(4),px(8),px(8)),INDACO,INDACO,4);
        r.left=px(24);
    }
    InflateRect(&r,-px(combo && h!=X.profilo?10:6),0);
    if(h==X.file && X.voce>=0 && X.voce<X.n_voci) r.right-=ui_peso(dc,r,&X.voci[X.voce],on);
    int piccolo=h==X.indietro||h==X.ripristina;
    scritta(dc,r,s,h==X.file?G.font_b:combo?G.font:piccolo?V.piccolo:G.font_b,testo,combo||radio||h==X.input?0:DT_CENTER);
}
static void ui_cursore(HDC dc, HWND h, RECT r) {
    // La manopola disegnata è più grande di quella di Windows.
    // Mantieni anche l’anello di fuoco entro l’area del controllo.
    RECT dito={0}; SendMessageW(h,TBM_GETTHUMBRECT,0,(LPARAM)&dito);
    int y=r.bottom/2, d=(int)fmin(px(8),fmax(2,y-px(3)));
    int margine=d+px(3), x=(dito.left+dito.right)/2;
    if(x<margine) x=margine;
    if(x>r.right-margine) x=r.right-margine;
    COLORREF c=!IsWindowEnabled(h)?SECONDARIO:h==X.slider[MIN_B]?MENTA:INDACO;
    pieno(dc,r,CARTA);
    tondo(dc,area(margine,y-px(3),r.right-2*margine,px(6)),BORDO,BORDO,3);
    tondo(dc,area(margine,y-px(3),x-margine,px(6)),c,c,3);
    if(GetFocus()==h) tondo(dc,area(x-margine,y-margine,2*margine,2*margine),CARTA,c,12);
    tondo(dc,area(x-d,y-d,2*d,2*d),c,c,9);
    tondo(dc,area(x-d/2,y-d/2,d,d),CARTA,CARTA,5);
}
static void ui_testata(HDC dc, HWND h, RECT rc) {
    pieno(dc,rc,RGB(242,244,251));
    int n=Header_GetItemCount(h);
    for (int i=0;i<n;i++) {
        RECT r; Header_GetItemRect(h,i,&r);
        wchar_t nome[100]={0}; HDITEMW it={.mask=HDI_TEXT,.pszText=nome,.cchTextMax=100};
        Header_GetItem(h,i,&it);
        if (nome[0]>=L'a'&&nome[0]<=L'z') nome[0]-=32;
        r.left+=px(6); r.right-=px(2);
        int token=h==ListView_GetHeader(X.lista);
        if(token && i>=2) r.right-=px(7);
        scritta(dc,r,nome,G.font_b,token && i==4?INDACO:token && i==5?MENTA:SECONDARIO,token && i>=2?DT_RIGHT:0);
    }
    pieno(dc,area(0,rc.bottom-1,rc.right,1),BORDO);
}
enum { PULSANTE=1, MENU, CURSORE, TESTATA, GRAFICO, ETICHETTA };
// Scritte opache disegnate in un colpo solo: niente residui quando cambiano font o posizione.
static void ui_etichetta(HDC dc, HWND h, RECT r) {
    HBRUSH fondo=(HBRUSH)SendMessageW(G.win,WM_CTLCOLORSTATIC,(WPARAM)dc,(LPARAM)h);
    COLORREF c=IsWindowEnabled(h)?GetTextColor(dc):RGB(154,160,180);
    FillRect(dc,&r,fondo);
    int destra=(GetWindowLongW(h,GWL_STYLE)&SS_TYPEMASK)==SS_RIGHT;
    wchar_t *s=testo_di(h);
    if(s) scritta(dc,r,s,(HFONT)SendMessageW(h,WM_GETFONT,0,0),c,destra?DT_RIGHT:DT_LEFT);
    free(s);
}
static void ui_grafico(HDC dc,RECT r);
static LRESULT CALLBACK ui_controllo(HWND h,UINT msg,WPARAM wp,LPARAM lp,UINT_PTR tipo,DWORD_PTR dato) {
    (void)dato;
    if (msg==WM_PAINT || msg==WM_PRINTCLIENT) {
        // La trackbar invalida solo il rettangolo del cursore nativo.
        // Estendi la regione prima di BeginPaint anche per rotella e ripetizione.
        if((tipo==CURSORE || tipo==ETICHETTA) && msg==WM_PAINT) InvalidateRect(h,NULL,FALSE);
        PAINTSTRUCT ps; RECT r; GetClientRect(h,&r);
        HDC out=msg==WM_PAINT?BeginPaint(h,&ps):(HDC)wp;
        HDC dc=CreateCompatibleDC(out); HBITMAP b=CreateCompatibleBitmap(out,r.right,r.bottom);
        HGDIOBJ prima=SelectObject(dc,b);
        if(tipo==TESTATA) ui_testata(dc,h,r);
        else if(tipo==CURSORE) ui_cursore(dc,h,r);
        else if(tipo==GRAFICO) ui_grafico(dc,r);
        else if(tipo==ETICHETTA) ui_etichetta(dc,h,r);
        else ui_pulsante(dc,h,r,tipo==MENU);
        BitBlt(out,0,0,r.right,r.bottom,dc,0,0,SRCCOPY);
        SelectObject(dc,prima); DeleteObject(b); DeleteDC(dc);
        if(msg==WM_PAINT) EndPaint(h,&ps);
        return 0;
    }
    if (msg==WM_ERASEBKGND) return TRUE;
    if (tipo==PULSANTE || tipo==MENU) {
        if (msg==WM_MOUSEMOVE && h!=V.sopra) {
            V.sopra=h; TRACKMOUSEEVENT t={sizeof t,TME_LEAVE,h,0}; TrackMouseEvent(&t);
            InvalidateRect(h,NULL,FALSE);
        }
        if (msg==WM_MOUSELEAVE) { if (V.sopra==h) V.sopra=NULL; InvalidateRect(h,NULL,FALSE); }
        if (msg==WM_SETCURSOR) { SetCursor(LoadCursorW(NULL,IDC_HAND)); return TRUE; }
    }
    // Lo STATIC di Windows ridisegna da solo appena cambia il testo: qui basta conservarlo.
    LRESULT esito=tipo==ETICHETTA && msg==WM_SETTEXT?DefWindowProcW(h,msg,wp,lp):DefSubclassProc(h,msg,wp,lp);
    if (msg==WM_SETFOCUS || msg==WM_KILLFOCUS || msg==WM_ENABLE || msg==WM_SETTEXT ||
        msg==WM_LBUTTONUP || msg==WM_LBUTTONDOWN || msg==WM_KEYUP || msg==WM_KEYDOWN ||
        (tipo==PULSANTE && (msg==BM_SETCHECK || msg==BM_SETSTATE)) ||
        (tipo==MENU && (msg==CB_SETCURSEL || msg==CB_SHOWDROPDOWN)) ||
        (tipo==CURSORE && (msg==TBM_SETPOS || (msg==WM_MOUSEMOVE && (wp&MK_LBUTTON)))))
        InvalidateRect(h,NULL,FALSE);
    return esito;
}

static void ui_crea(void) {
    V.grafico=crea(L"STATIC",L"",0,0,920,4);
    SetWindowSubclass(V.grafico,ui_controllo,GRAFICO,0);
    V.fondo=CreateSolidBrush(TELA); V.campo=CreateSolidBrush(CAMPO);
    for(int i=0;i<G.n_ctl;i++) {
        HWND h=G.ctl[i].h; wchar_t cls[64]; GetClassNameW(h,cls,64);
        if (h!=V.grafico && !lstrcmpiW(cls,L"Static")) SetWindowSubclass(h,ui_controllo,ETICHETTA,0);
        if (!lstrcmpiW(cls,L"Button")) { SetWindowSubclass(h,ui_controllo,PULSANTE,0); if(ui_icona(h)) ui_suggerimento(h); }
        if (!lstrcmpiW(cls,L"ComboBox")) {
            SetWindowSubclass(h,ui_controllo,MENU,0);
            if(h==X.file || h==G.cb_modello || h==G.cb_strato || h==G.cb_corpus)
                SendMessageW(h,CB_SETDROPPEDWIDTH,px(460),0);
        }
        if (!lstrcmpiW(cls,TRACKBAR_CLASSW)) SetWindowSubclass(h,ui_controllo,CURSORE,0);
        if (!lstrcmpiW(cls,WC_LISTVIEWW)) {
            ListView_SetExtendedListViewStyle(h,LVS_EX_FULLROWSELECT|LVS_EX_DOUBLEBUFFER|LVS_EX_LABELTIP|(h==X.lista?0:LVS_EX_INFOTIP));
            ListView_SetTextColor(h,INCHIOSTRO);
            SetWindowSubclass(ListView_GetHeader(h),ui_controllo,TESTATA,0);
        }
    }
    TreeView_SetBkColor(X.albero,CARTA); TreeView_SetTextColor(X.albero,INCHIOSTRO);
    char z[16]; ini_leggi(L"zoom", "0", z, sizeof z); V.zoom=atoi(z);
    if(V.zoom<80 || V.zoom>250) V.zoom=0;
}

static HFONT ui_font(double mis,int gr,const wchar_t *nome) {
    return CreateFontW(-px(mis),0,0,0,gr,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,nome);
}
static void crea_font(void) {
    HFONT vecchi[]={G.font,G.font_b,G.font_mono,G.font_mono_b,G.font_titolo,V.marchio,V.piccolo,V.grande,V.dati,V.numeri,V.icone};
    G.font=ui_font(16,400,L"Segoe UI"); G.font_b=ui_font(16,600,L"Segoe UI");
    G.font_titolo=ui_font(18,600,L"Segoe UI");
    G.font_mono=ui_font(18,400,L"Consolas"); G.font_mono_b=ui_font(18,700,L"Consolas");
    V.marchio=ui_font(26,700,L"Segoe UI"); V.piccolo=ui_font(15,400,L"Segoe UI");
    V.numeri=ui_font(14,400,L"Segoe UI");
    // Senza ClearType: sulle icone lascerebbe un bordino colorato.
    V.icone=CreateFontW(-px(17),0,0,0,400,0,0,0,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Segoe MDL2 Assets");
    V.grande=ui_font(21,600,L"Segoe UI"); V.dati=ui_font(17,400,L"Segoe UI");
    HIMAGELIST vecchia=V.righe;
    V.righe=ImageList_Create(1,px(32),ILC_COLOR32,1,1);
    for(int i=0;i<G.n_ctl;i++) {
        HWND h=G.ctl[i].h; wchar_t cls[64]; GetClassNameW(h,cls,64);
        HFONT f=G.font;
        if (h==G.testo||h==G.prompt||h==G.orig||h==G.mod) f=G.font_mono;
        if(h==X.prompt||h==X.risposta||h==X.dettagli) f=V.dati;
        if (h==G.gruppo_a||h==G.gruppo_b) f=V.dati;
        if (h==G.titolo1||h==lbl_orig||h==lbl_mod||h==lbl_a||h==lbl_b||h==lbl_sugg||h==lbl_tutte) f=G.font_titolo;
        if (h==X.guida||h==G.stato) f=V.piccolo;
        if (h==X.nome_server||h==X.info||h==lbl_et||h==lbl_prompt||h==lbl_modello||h==lbl_strato) f=G.font_b;
        for(int j=0;j<N_SLIDER;j++) if(h==X.valore[j]) f=V.numeri;
        if (!lstrcmpiW(cls,WC_LISTVIEWW)) {
            f=V.dati;
            HIMAGELIST prima=ListView_SetImageList(h,V.righe,LVSIL_SMALL);
            (void)prima;
        }
        SendMessageW(h,WM_SETFONT,(WPARAM)f,FALSE);
        if (!lstrcmpiW(cls,L"ComboBox")) {
            SendMessageW(h,CB_SETITEMHEIGHT,-1,px(34)-6);
            SendMessageW(h,CB_SETITEMHEIGHT,0,px(34));
            // Chiuso deve essere alto quanto i pulsanti accanto: la cornice cambia con la scala.
            RECT rc; GetWindowRect(h,&rc);
            int campo_h=(int)SendMessageW(h,CB_GETITEMHEIGHT,-1,0)+px(34)-(rc.bottom-rc.top);
            if(campo_h>0) SendMessageW(h,CB_SETITEMHEIGHT,-1,campo_h);
        }
    }
    TreeView_SetItemHeight(X.albero,px(30)); TreeView_SetIndent(X.albero,px(14));
    SendMessageW(G.tab,WM_SETFONT,(WPARAM)G.font_b,FALSE);
    for(size_t i=0;i<sizeof vecchi/sizeof *vecchi;i++) if(vecchi[i]) DeleteObject(vecchi[i]);
    if(vecchia) ImageList_Destroy(vecchia);
}
static void ui_grafico(HDC dc, RECT r) {
    pieno(dc,r,CARTA);
    int w=r.right, h=r.bottom, sp=px(12), lato=(w-sp)/2, alto=h-(X.graf_esteso?px(94):0);
    for(int j=0;j<2;j++) {
        int x=j*(lato+sp);
        COLORREF c=j?MENTA:INDACO, sf=j?ACQUA:LILLA;
        tondo(dc,area(x,0,lato,alto),CARTA,BORDO,10);
        int a=(alto-px(3))/2, pad=px(14);
        tondo(dc,area(x+pad,(a-px(21))/2,px(22),px(22)),sf,sf,5);
        scritta(dc,area(x+pad,0,px(22),a),j?L"B":L"A",G.font_b,c,DT_CENTER);
        wchar_t nome[80], quanti[100], nota[180];
        double soglia=X.param[j?MIN_B:MIN_A];
        swprintf(nome,80,L"min-p %.5f",soglia);
        int len=(int)wcslen(nome);
        while(len>0 && nome[len-1]=='0') nome[--len]=0;
        if(len && nome[len-1]=='.') nome[len-1]=0;
        virgola(nome);
        scritta(dc,area(x+pad+px(29),0,lato/2-px(30),a),nome,G.font_b,c,0);
        if(X.c && X.dist.ramo[j].n==1) wcscpy(quanti,TR(L"1 ammesso",L"1 kept"));
        else if(X.c) swprintf(quanti,100,TR(L"%d ammessi",L"%d kept"),X.dist.ramo[j].n);
        else wcscpy(quanti,L"—");
        scritta(dc,area(x+lato/2-px(12),0,lato/2-px(2),a),quanti,lato>px(390)?V.grande:G.font_titolo,c,DT_RIGHT);
        RECT pista=area(x+pad,a,lato-2*pad,px(5));
        tondo(dc,pista,BORDO,BORDO,3);
        if(X.c && X.dist.somma>0) {
            double massa=X.dist.ramo[j].somma/X.dist.somma;
            pista.right=pista.left+(int)round((pista.right-pista.left)*massa);
            tondo(dc,pista,c,c,3);
            swprintf(nota,180,TR(L"Rimossa %.2f%%   ·   Soglia %.2f%%",L"%.2f%% removed   ·   %.2f%% cutoff"),
                     (1-massa)*100,soglia*100/X.dist.somma);
            virgola(nota);
        } else wcscpy(nota,TR(L"In attesa della previsione",L"Waiting for prediction"));
        scritta(dc,area(x+pad,a+px(4),lato-2*pad,a),nota,V.piccolo,SECONDARIO,0);
    }
    if(!X.graf_esteso) return;
    int y=alto+px(4);
    if(X.c && h>=px(90)) {
        const wchar_t *etichette[]={TR(L"In A e B",L"In A and B"),TR(L"Solo A",L"Only A"),TR(L"Solo B",L"Only B"),TR(L"Esclusi",L"Excluded")};
        COLORREF colori[]={INDACO,RGB(165,61,132),MENTA,RGB(116,128,155)};
        scritta(dc,area(0,y,w-px(388),px(23)),TR(L"Primi 40 token  ·  scala a radice quadrata",L"Top 40 tokens  ·  square root scale"),V.piccolo,SECONDARIO,0);
        for(int i=0;i<4;i++) {
            int x=w-px(382)+i*px(96);
            tondo(dc,area(x,y+px(7),px(10),px(10)),colori[i],colori[i],3);
            scritta(dc,area(x+px(15),y,px(80),px(23)),etichette[i],V.piccolo,SECONDARIO,0);
        }
        y+=px(26);
    }
    int spazio=h-y-px(5);
    if(spazio<px(13)) return;
    if(!X.c) {
        scritta(dc,area(0,y,w,spazio),TR(L"Il grafico mostrerà i primi 40 token",L"The chart will show the top 40 tokens"),G.font,SECONDARIO,DT_CENTER);
        return;
    }
    int n=X.voc.n<40?X.voc.n:40;
    for(int i=0;i<n;i++) {
        int x=w*i/n, dx=w*(i+1)/n-x-px(3);
        double p=X.c[i].peso;
        int a=(int)round(spazio*sqrt(p));
        int inA=i<X.dist.ramo[0].n, inB=i<X.dist.ramo[1].n;
        COLORREF c=inA?(inB?INDACO:RGB(165,61,132)):inB?MENTA:RGB(138,149,173);
        if(p>0 && a<px(2)) a=px(2);
        if(a) tondo(dc,area(x,y+spazio-a,dx,a),c,c,3);
    }
    pieno(dc,area(0,h-px(4),w,1),BORDO);
}

// Posizione dei pannelli, bordi degli input e loro titoli.
static void pannello(int l,int t,int w,int h) {
    if(V.np<12) V.pannelli[V.np++]=area(l,t,w,h);
}
static void titolo(int x,int y,int w,int h,const wchar_t *s,HFONT font,COLORREF c) {
    if(V.nt>=32) return;
    int i=V.nt++;
    V.testi[i].r=area(x,y,w,h); V.testi[i].s=s; V.testi[i].font=font; V.testi[i].c=c;
}
static void ui_sfondo(HDC dc, RECT rc) {
    pieno(dc,rc,TELA);
    pieno(dc,area(0,0,rc.right,px(112)),CARTA);
    pieno(dc,area(0,px(112)-1,rc.right,1),BORDO);
    pieno(dc,area(0,px(56)-1,rc.right,1),BORDO);
    for(int i=0;i<V.np;i++) tondo(dc,V.pannelli[i],CARTA,BORDO,12);
    for(int i=0;i<V.nb;i++) tondo(dc,V.bordi[i],CAMPO,RGB(202,210,229),7);
    for(int i=0;i<V.nt;i++) scritta(dc,V.testi[i].r,V.testi[i].s,V.testi[i].font,V.testi[i].c,0);
    int y=rc.bottom-px(36);
    int dx=G.disp_modello==MISTO?px(418):px(221);
    RECT sae=area(rc.right-px(224),y,px(206),px(29));
    RECT modello=area(sae.left-dx-px(10),y,dx,px(29));
    if(G.pagina==4 && !x_remoto()) {
        // Qui lo SAE non serve: resta solo dove gira il modello.
        Dispositivo d=x_locale()?X.disp:G.disp_modello;
        const wchar_t *testo=!x_locale()?testo_modello:d==IN_ATTESA?TR(L"In attesa",L"Idle"):X.disp_testo;
        dx=d==MISTO?px(418):px(221);
        disegna_dispositivo(dc,area(rc.right-px(18)-dx,y,dx,px(29)),TR(L"Modello",L"Model"),testo,d);
        return;
    }
    if((G.pagina==4 || (G.pagina==2 && !G.classico)) && x_remoto()) {
        scritta(dc,area(modello.left,y,sae.right-modello.left,px(29)),L"DwarfStar   /   SSH",G.font_b,SECONDARIO,DT_RIGHT);
        return;
    }
    disegna_dispositivo(dc,modello,TR(L"Modello",L"Model"),testo_modello,G.disp_modello);
    disegna_dispositivo(dc,sae,L"SAE",testo_sae,G.disp_sae);
}

static void campo(HWND h,int x,int y,int w,int a) {
    if(V.nb<32) V.bordi[V.nb++]=area(x,y,w,a);
    int multi=GetWindowLongW(h,GWL_STYLE)&ES_MULTILINE;
    int alto=multi?a-px(12):px(22);
    int bordo=px(w<px(85)?5:10);
    if(GetDlgCtrlID(h)>=XT_NUMERO && GetDlgCtrlID(h)<XT_NUMERO+N_SLIDER) bordo=px(2);
    metti(h,x+bordo,y+(a-alto)/2,w-2*bordo,alto);
    SendMessageW(h,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,0);
}
// Altezza a righe intere: l'ultima non resta tagliata a metà.
static void tabella(HWND lv,int x,int y,int w,int alta) {
    int dieci=HIWORD(ListView_ApproximateViewRect(lv,w,-1,10));
    int una=HIWORD(ListView_ApproximateViewRect(lv,w,-1,11))-dieci;
    int testa=dieci-10*una;
    if(una>0 && alta>testa+una) alta=testa+(alta-testa)/una*una;
    metti(lv,x,y,w,alta);
}
static void colonne(HWND lv,int w,const int *misure,int n,int flessibile) {
    int totale=0, fisse=0;
    for (int i=0;i<n;i++) totale+=misure[i];
    int spazio=w-GetSystemMetrics(SM_CXVSCROLL)-px(3);
    int extra=spazio-px(totale);
    for(int i=0;i<n;i++) if(i!=flessibile) {
        int a=px(misure[i]);
        if(extra>0) a+=(int)(.64*extra*misure[i]/totale);
        if(ListView_GetColumnWidth(lv,i)!=a) ListView_SetColumnWidth(lv,i,a);
        fisse+=a;
    }
    int largo=spazio-fisse;
    if(largo<px(92)) largo=px(92);
    if(ListView_GetColumnWidth(lv,flessibile)!=largo) ListView_SetColumnWidth(lv,flessibile,largo);
}
static void ui_visibile(HWND h,int mostra) {
    if(!!(GetWindowLongW(h,GWL_STYLE)&WS_VISIBLE)!=!!mostra)
        ShowWindow(h,mostra?SW_SHOWNA:SW_HIDE);
}
static void ui_token(int l,int t,int w,int h) {
    int pad=px(16), gap=px(14), sx=(int)fmax(px(407),w*.355), a=sx-2*pad;
    int dx=l+sx+gap, larg=w-sx-gap, b=larg-2*pad;
    int piccolo=h<px(542), alto=px(34);
    int basso=piccolo?px(144):px(161), fine=t+h-basso-gap;
    pannello(l,t,sx,fine-t); pannello(l,fine+gap,sx,basso); pannello(dx,t,larg,h);
    int x=l+pad, y=t+px(piccolo?6:14);
    titolo(x,y,a-px(225),alto,L"Input",V.grande,INCHIOSTRO);
    metti(X.modo,x+a-px(218),y,px(218),px(168));
    y+=alto+px(piccolo?2:8);
    int spazio=px(piccolo?27:33), azioni=fine-px(piccolo?76:88);
    int note=px(piccolo?23:32), resto=azioni-y-2*spazio-note-px(5);
    int hh=resto*45/100;
    int chat=ComboBox_GetCurSel(X.modo)>0;
    titolo(x,y,a-spazio-px(4),spazio,chat?TR(L"Domanda dell’utente",L"User prompt"):TR(L"Testo da completare",L"Text to complete"),G.font_b,INCHIOSTRO);
    metti(X.reset,x+a-spazio+px(1),y,spazio-px(2),spazio-px(3));
    y+=spazio;
    campo(X.prompt,x,y,a,hh);
    y+=hh+px(5);
    titolo(x,y,a-px(123)-spazio,spazio,chat?TR(L"Risposta dell’assistente",L"Assistant reply so far"):TR(L"Seguito del testo",L"Continuation so far"),G.font_b,INCHIOSTRO);
    metti(X.indietro,x+a-px(120)-spazio,y,px(116),spazio);
    metti(X.pulisci,x+a-spazio+px(1),y,spazio-px(2),spazio-px(3));
    y+=spazio;
    campo(X.risposta,x,y,a,resto-hh);
    metti(X.guida,x,azioni-note,a,note);
    y=azioni;
    int d=(a-px(8))/2;
    metti(X.passo,x,y,d,alto);
    int stop=X.altri||X.batch||(X.busy&&x_remoto());
    ui_visibile(X.auto_bt,!stop); ui_visibile(X.stop,stop);
    metti(stop?X.stop:X.auto_bt,x+d+px(8),y,d,alto);
    metti(X.input,x,fine-px(piccolo?36:43),a,alto);
    y=fine+gap+px(5);
    titolo(x,y,a-px(192),px(30),X.mostra_rami?TR(L"Rami",L"Branches"):TR(L"Campionamento",L"Sampling"),G.font_titolo,INCHIOSTRO);
    SetWindowTextW(X.rami,X.mostra_rami?TR(L"Campionamento",L"Sampling"):TR(L"Rami",L"Branches"));
    int rw=px(X.mostra_rami?165:82);
    metti(X.rami,x+a-rw,y,rw,px(30));
    metti(X.ripristina,x+a-px(185),y,px(96),px(30));
    ui_visibile(X.ripristina,!X.mostra_rami);
    ui_visibile(X.albero,X.mostra_rami);
    metti(X.albero,x,y+px(35),a,t+h-y-px(42));
    y+=px(33);
    int c=(a-px(20))/3, riga=(t+h-y-px(4))/2;
    const wchar_t *nomi[]={c<px(172)?L"Temp.":TR(L"Temperatura",L"Temperature"),
                          L"Min-P A",L"Min-P B",L"Top-K",L"Top-P"};
    for(int i=0;i<N_SLIDER;i++) {
        int xx=x+(i%3)*(c+px(10)), yy=y+(i/3)*riga;
        ui_visibile(X.valore[i],!X.mostra_rami); ui_visibile(X.slider[i],!X.mostra_rami);
        if(X.mostra_rami) continue;
        int num=(int)fmin(px(73),c-px(59)), altezza=px(piccolo?24:26);
        COLORREF colore=i==MIN_A?INDACO:i==MIN_B?MENTA:INCHIOSTRO;
        titolo(xx,yy,c-num-px(2),altezza,nomi[i],V.numeri,colore);
        campo(X.valore[i],xx+c-num,yy,num,altezza);
        metti(X.slider[i],xx,yy+altezza,c,riga-altezza);
    }
    ui_visibile(X.profilo,!X.mostra_rami);
    metti(X.profilo,x+2*(c+px(10)),y+riga+px(5),c,px(120));

    x=dx+pad; y=t+px(piccolo?6:14);
    titolo(x,y,b-px(410),alto,TR(L"Prossimo token",L"Next token"),V.grande,INCHIOSTRO);
    metti(X.graf,x+b-px(418),y,px(90),alto);
    metti(X.varianti,x+b-px(320),y,px(95),alto);
    metti(X.live,x+b-px(218),y,px(218),alto);
    y+=alto+px(piccolo?6:14);
    int chart=px((piccolo?73:92)+(X.graf_esteso?94:0));
    metti(V.grafico,x,y,b,chart); y+=chart+px(piccolo?10:17);
    int lab=px(125), num=px(76), max=px(145);
    titolo(x,y,lab,alto,TR(L"Continuazioni",L"Continuations"),G.font_b,SECONDARIO);
    metti(X.quanti,x+lab,y,num,px(316));
    int q=x+lab+num+px(16);
    titolo(q,y,max,alto,TR(L"Max nuovi token",L"Max new tokens"),G.font_b,SECONDARIO);
    campo(X.limite,q+max,y,num,alto);
    q+=max+num+px(14);
    int bottone=(x+b-q-px(9))/2;
    metti(X.genera[0],q,y,bottone,alto);
    metti(X.genera[1],q+bottone+px(9),y,bottone,alto);
    y+=alto+px(piccolo?12:21);
    int elenco=!X.pannello;
    ui_visibile(X.cerca,elenco); ui_visibile(X.filtro,elenco);
    for(int i=0;i<2;i++) ui_visibile(X.cutoff[i],elenco);
    ui_visibile(X.lista,elenco); ui_visibile(X.info,elenco);
    ui_visibile(X.chiudi,!elenco); ui_visibile(X.dettagli,!elenco);
    ui_visibile(X.scegli,X.pannello==2); ui_visibile(X.usa,X.pannello==2);
    if(elenco) {
        campo(X.cerca,x,y,b-px(190),alto);
        metti(X.filtro,x+b-px(180),y,px(180),px(256));
        y+=alto+px(3);
        metti(X.info,x,y,b-px(243),px(32));
        for(int i=0;i<2;i++) metti(X.cutoff[i],x+b-px(230-119*i),y+px(2),px(111),px(28));
        y+=px(36);
        tabella(X.lista,x,y,b,t+h-y-px(10));
        colonne(X.lista,b,(int[]){62,135,138,101,96,96},6,1);
    } else {
        titolo(x,y,b-px(414),alto,X.pannello==1?TR(L"Input del modello",L"Model input"):TR(L"Continuazioni",L"Continuations"),G.font_titolo,INCHIOSTRO);
        metti(X.scegli,x+b-px(405),y,px(80),px(320));
        metti(X.usa,x+b-px(316),y,px(146),alto);
        metti(X.chiudi,x+b-px(161),y,px(161),alto);
        y+=alto+px(10);
        campo(X.dettagli,x,y,b,t+h-y-px(12));
    }
    InvalidateRect(V.grafico,NULL,FALSE);
}
static void ui_dimensioni(void) {
    RECT rc; GetClientRect(G.win,&rc);
    int w=rc.right,h=rc.bottom;
    if(!V.pronto || V.impagina || w<=0 || h<=0) return;
    V.impagina=1;
    double fit=fmin(w/1216.,h/638.);
    double auto_s=fmax(V.dpi,fmin(w/1410.,h/790.));
    double s=fmax(.74,fmin(fit,V.zoom?V.zoom*.01*V.dpi:auto_s));
    s=floor(s*100+.01)/100.;
    if (fabs(s-G.S)>.001 || !V.larg) { G.S=s; crea_font(); }
    V.larg=w; V.alt=h; V.impagina=0;
}

static void ui_zoom(int delta) {
    int z=(int)round(100*G.S/V.dpi);
    int massimo=(int)floor(100*fmin(V.larg/1216.,V.alt/638.)/V.dpi);
    if (delta>0 && z>=massimo) return;
    if (delta<0 && z<=80) return;
    int nuovo=delta?(int)fmax(80,fmin(250,fmin(massimo,z+delta))):0;
    V.zoom=nuovo;
    wchar_t val[16]; swprintf(val,16,L"%d",nuovo);
    if(!G.prova) ini_scrivi(L"zoom",val);
    disponi();
}
static void ui_impostazioni(void) {
    HMENU m=CreatePopupMenu();
    if(!m) return;
    int z=(int)round(100*G.S/V.dpi);
    int maxzoom=(int)floor(100*fmin(V.larg/1216.,V.alt/638.)/V.dpi);
    AppendMenuW(m,MF_STRING|((G.occupato||X.busy||X.batch||X.altri)?MF_GRAYED:0),
                SSH_DIALOG,TR(L"Server remoti…",L"Remote servers…"));
    AppendMenuW(m,MF_SEPARATOR,0,NULL);
    wchar_t titolo[80];
    swprintf(titolo,80,L"Zoom   %d%%",z);
    AppendMenuW(m,MF_STRING|MF_DISABLED,0,titolo);
    AppendMenuW(m,MF_STRING|(!V.zoom?MF_CHECKED:0),ID_AUTO,
        TR(L"Adatta alla finestra\tCtrl+0",L"Fit to window\tCtrl+0"));
    AppendMenuW(m,MF_STRING|(z<=80?MF_GRAYED:0),ID_MENO,
        TR(L"Riduci\tCtrl+−",L"Zoom out\tCtrl+−"));
    AppendMenuW(m,MF_STRING|(z>=250 || z>=maxzoom?MF_GRAYED:0),ID_PIU,
        TR(L"Ingrandisci\tCtrl++",L"Zoom in\tCtrl++"));
    AppendMenuW(m,MF_SEPARATOR,0,NULL);
    AppendMenuW(m,MF_STRING|MF_DISABLED,0,TR(L"Lingua",L"Language"));
    AppendMenuW(m,MF_STRING,ID_IT,L"Italiano");
    AppendMenuW(m,MF_STRING,ID_EN,L"English");
    CheckMenuRadioItem(m,ID_IT,ID_EN,pt_inglese?ID_EN:ID_IT,MF_BYCOMMAND);
    RECT r; GetWindowRect(G.impostazioni,&r);
    int scelta=TrackPopupMenu(m,TPM_RIGHTALIGN|TPM_RETURNCMD|TPM_NONOTIFY,
        r.right,r.bottom+px(4),0,G.win,NULL);
    DestroyMenu(m);
    if(scelta==SSH_DIALOG)server_impostazioni();
    else if(scelta==ID_MENO || scelta==ID_PIU || scelta==ID_AUTO)
        ui_zoom(scelta==ID_MENO?-10:scelta==ID_PIU?10:0);
    else if(scelta==(pt_inglese?ID_IT:ID_EN))
        SendMessageW(G.win,WM_COMMAND,ID_LINGUA,0);
}

static void disponi(void) {
    if(!V.pronto || V.impagina || IsIconic(G.win)) return;
    double scala=G.S;
    int larg=V.larg, alt=V.alt;
    ui_dimensioni();
    int W=V.larg,H=V.alt;
    if(W<=0 || H<=0) return;
    V.np=V.nb=V.nt=0;
    int m=px(18), l=m,w=W-2*m, r=W-m, pad=px(16), gap=px(14), rh=px(34);
    int t=px(126), b=H-px(43), h=b-t;
    int x=l, y=px(67);
    int right=r-rh;
    metti(G.tab,0,0,right-px(6),px(56));
    metti(G.impostazioni,right,px(11),rh,rh);
    int pred=G.pagina==4;
    int resto=w-px(649), wm=(int)(resto*.55), ws=resto-wm;
    // Lo steering ha la sua fascia di strati: lì il menu dello strato (quello dello SAE) confonde.
    int senza=G.pagina==2 && SendMessageW(G.tipo_st,CB_GETCURSEL,0,0)==ST_DWARFSTAR;
    int fonti=senza && !G.classico, pod=fonti && x_remoto(), xs=r-px(240);   // le due sorgenti, come in Token Explorer
    if(senza) wm=w-px(250)-(fonti?px(254):0)-(G.scaricando?px(134):0);
    metti(lbl_modello,x,y,px(74),rh); x+=px(76);
    metti(G.cb_modello,x,y,wm,px(350)); x+=wm+px(9);
    metti(G.bt_modello,x,y,px(165),rh); x+=px(185);
    metti(lbl_strato,x,y,px(53),rh); x+=px(55);
    metti(G.cb_strato,x,y,ws,px(450)); x+=ws+px(9);
    metti(G.bt_tutti,x,y,px(191),rh); x+=px(200);
    metti(G.bt_annulla,x,y,r-x,rh);
    if(senza) metti(G.bt_annulla,(fonti?xs-px(12):r)-px(122),y,px(122),rh);
    ui_visibile(lbl_strato,!pred&&!senza); ui_visibile(G.cb_strato,!pred&&!senza);
    ui_visibile(G.bt_tutti,!pred&&!senza); ui_visibile(G.bt_annulla,!pred&&!pod&&(!senza||G.scaricando));
    int server=pred && x_remoto();
    ui_visibile(G.cb_modello,!pred&&!pod); ui_visibile(G.bt_modello,!pred&&!pod);
    if(G.pagina==2) {
        for(int i=0;i<2;i++) ui_visibile(X.sorgenti[i],fonti);
        ui_visibile(X.nome_server,pod); ui_visibile(X.host,pod);
        if(fonti) { metti(X.sorgenti[0],xs,y,px(104),rh); metti(X.sorgenti[1],xs+px(110),y,px(130),rh); }
        if(pod) {
            metti(X.nome_server,l+px(78),y,xs-l-px(310),rh);
            metti(X.host,xs-px(220),y,px(208),rh);
        }
    }
    if(G.pagina==4) {
        ui_visibile(X.nome_server,server);
        ui_visibile(X.file,!server); ui_visibile(X.host,server);
        // Da destra: il tasto, le due sorgenti, e il modello su tutto lo spazio che resta.
        int origine=r-px(132+12+130+6+104);
        if(server) {
            metti(X.nome_server,l+px(78),y,origine-l-px(310),rh);
            metti(X.host,origine-px(220),y,px(208),rh);
        } else metti(X.file,l+px(76),y,origine-px(12)-l-px(76),px(420));
        metti(X.sorgenti[0],origine,y,px(104),rh);
        metti(X.sorgenti[1],origine+px(110),y,px(130),rh);
        metti(X.vai,r-px(132),y,px(132),rh);
    }
    int statoW=w-px(G.disp_modello==MISTO?650:450);
    int dl=G.scaricando?px(154):0;

    metti(G.ferma,l,H-px(38),px(94),px(31));
    int off=(GetWindowLongW(G.ferma,GWL_STYLE)&WS_VISIBLE)?px(105):0;
    metti(G.barra,l+off,H-px(26),px(140),px(10));
    metti(G.stato,l+dl+off,H-px(38),statoW-dl-off,px(31));
    metti(G.carica,l,H-px(35),statoW,px(26));
    int wg=(w-gap)/2,xr=l+wg+gap;
    if(G.pagina==0) {
        int alto=(int)fmin(px(236),h*.36);
        pannello(l,t,w,alto);
        y=t+px(12); x=l+pad;
        int ed=px(69);
        campo(G.testo,x,y,w-2*pad-px(206),ed);
        metti(lbl_quante,r-pad-px(190),y,px(115),px(29));
        campo(G.quante,r-pad-px(70),y,px(70),px(30));
        metti(G.analizza,r-pad-px(190),y+ed-rh,px(190),rh);
        metti(G.calore,x,y+ed+px(5),w-2*pad,alto-ed-px(22));
        y=t+alto+gap;
        int wl=(int)(w*.52),wr=w-wl-gap, xx=l+wl+gap;
        pannello(l,y,wl,b-y); pannello(xx,y,wr,b-y);
        int a=wl-2*pad;
        metti(G.titolo1,x,y+px(10),a,px(27));
        campo(G.cerca1,x,y+px(44),a-px(174),rh);
        metti(G.estendi,x+a-px(164),y+px(44),px(164),rh);
        tabella(G.lista1,x,y+px(90),a,b-y-px(102));
        colonne(G.lista1,a,(int[]){79,69,99,113,126},5,4);
        titolo(xx+pad,y+px(10),wr-2*pad,px(27),TR(L"Esempi nel corpus",L"Corpus examples"),G.font_titolo,INCHIOSTRO);
        metti(G.esempi1,xx+pad,y+px(44),wr-2*pad,b-y-px(56));
    } else if(G.pagina==1) {
        int alto=(int)(h*.42);
        for(int j=0;j<2;j++) {
            x=j?xr:l;
            pannello(x,t,wg,alto);
            metti(j?lbl_b:lbl_a,x+pad,t+px(10),wg-2*pad,px(27));
            campo(j?G.gruppo_b:G.gruppo_a,x+pad,t+px(43),wg-2*pad,alto-px(58));
        }
        y=t+alto+gap;
        pannello(l,y,w,b-y); x=l+pad;
        titolo(x,y+px(12),w-px(450),rh,TR(L"Differenze tra i gruppi",L"Group differences"),V.grande,INCHIOSTRO);
        metti(lbl_q2,r-pad-px(376),y+px(12),px(148),rh);
        campo(G.quante2,r-pad-px(224),y+px(12),px(65),rh);
        metti(G.confronta,r-pad-px(145),y+px(12),px(145),rh);
        tabella(G.lista2,x,y+px(58),w-2*pad,b-y-px(70));
        colonne(G.lista2,w-2*pad,(int[]){100,112,150,130,130,270},6,5);
    } else if(G.pagina==2) {
        int alto=px(G.opzioni_st?200:154), campo2=px(56);   // due righe intere di prompt
        pannello(l,t,w,alto);
        x=l+pad; y=t+px(12);
        metti(lbl_prompt,x,y,px(85),campo2);
        int snella=!G.classico;   // due tasti: gruppi A−B oppure una feature
        int ds=SendMessageW(G.tipo_st,CB_GETCURSEL,0,0)==ST_DWARFSTAR;
        HWND solo_ds[]={lbl_inizio,G.inizio,lbl_strati,G.strato_da,lbl_trattino,G.strato_a};
        for(int i=0;i<6;i++) ShowWindow(solo_ds[i],(i<2?snella:ds)?SW_SHOWNA:SW_HIDE);
        ShowWindow(G.da_gruppi,snella?SW_SHOWNA:SW_HIDE); ShowWindow(G.da_feature,snella?SW_SHOWNA:SW_HIDE);
        int wp=w-2*pad-px(88), wi=snella?(int)(wp*.36):0;
        campo(G.prompt,x+px(88),y,wp-wi-(snella?px(90):0),campo2);
        if(snella) {
            metti(lbl_inizio,r-pad-wi-px(76),y,px(72),campo2);
            campo(G.inizio,r-pad-wi,y,wi,campo2);
        }
        y+=campo2+px(10);
        int ab=SendMessageW(G.modo_ab,BM_GETCHECK,0,0)==BST_CHECKED;
        int tipo=(int)SendMessageW(G.tipo_st,CB_GETCURSEL,0,0);
        int sp=tipo==ST_SPEGNI;
        ShowWindow(G.aggiungi_st,!snella&&tipo==ST_INIZIALE?SW_SHOWNA:SW_HIDE);
        ShowWindow(G.attenua_st,!snella&&tipo==ST_INIZIALE?SW_SHOWNA:SW_HIDE);
        ShowWindow(lbl_feat3,ab||snella?SW_HIDE:SW_SHOWNA);
        ShowWindow(G.feat3,ab?SW_HIDE:SW_SHOWNA);
        ShowWindow(lbl_forza,sp?SW_HIDE:SW_SHOWNA);
        ShowWindow(G.forza,sp?SW_HIDE:SW_SHOWNA);
        if(snella) {
            metti(G.da_gruppi,x,y,px(132),rh); x+=px(138);
            metti(G.da_feature,x,y,px(106),rh); x+=px(114);
            if(!ab) { campo(G.feat3,x,y,px(84),rh); x+=px(104); }
            x-=px(198);
        }
        else if(ab) titolo(x,y,px(188),rh,TR(L"Direzione A−B",L"A−B direction"),G.font_b,INDACO);
        else {
            metti(lbl_feat3,x,y,px(79),rh);
            campo(G.feat3,x+px(88),y,px(92),rh);
        }
        x+=px(198);
        if(!snella && tipo==ST_INIZIALE) {
            metti(G.aggiungi_st,x,y,px(128),rh); x+=px(134);
            metti(G.attenua_st,x,y,px(117),rh); x+=px(136);
        }
        if(ds) {
            x+=px(10); metti(lbl_strati,x,y,px(52),rh); x+=px(56);
            campo(G.strato_da,x,y,px(50),rh); x+=px(56);
            metti(lbl_trattino,x,y,px(14),rh); x+=px(18);
            campo(G.strato_a,x,y,px(50),rh); x+=px(72);
        }
        if(!sp) {
            int lw=snella?px(pt_inglese?72:52):px(pt_inglese?106:86);
            metti(lbl_forza,x,y,lw,rh);
            campo(G.forza,x+lw+px(4),y,px(74),rh);
            x+=lw+px(94);
        }
        int durata=durata_visibile();
        ShowWindow(G.durata,durata?SW_SHOWNA:SW_HIDE);
        ShowWindow(lbl_durata,durata?SW_SHOWNA:SW_HIDE);
        if(durata) {
            int lw=snella?px(44):numero(G.forza,0)<0?px(110):px(pt_inglese?88:78);
            metti(G.guida_st,x,y,lw,rh); x+=lw+px(4);
            campo(G.durata,x,y,px(56),rh); x+=px(64);
            metti(lbl_durata,x,y,snella?px(92):r-pad-px(310)-x,rh);
        } else metti(G.guida_st,x,y,r-pad-px(310)-x,rh);
        metti(G.opzioni_bt,r-pad-px(300),y,px(130),rh);
        ShowWindow(G.opzioni_bt,snella?SW_HIDE:SW_SHOWNA);
        metti(G.genera,r-pad-px(158),y,px(116),rh);
        metti(G.pulisci_st,r-pad-rh,y,rh,rh);
        HWND extra[]={G.tipo_st,G.modo_ab,lbl_ntok,G.ntok,lbl_temp,G.temp,lbl_seme,G.seme};
        for(int i=0;i<8;i++) ShowWindow(extra[i],G.opzioni_st||(snella&&(i==2||i==3))?SW_SHOWNA:SW_HIDE);
        if(snella) {
            int xt=r-pad-px(158)-px(14)-px(60), ln=px(pt_inglese?54:78);
            campo(G.ntok,xt,y,px(60),rh);
            metti(lbl_ntok,xt-ln-px(2),y,ln,rh);
        }
        if(G.opzioni_st) {
            x=l+pad; y+=px(46);
            metti(G.tipo_st,x,y,px(222),px(190)); x+=px(234);
            metti(G.modo_ab,x,y,px(236),rh); x+=px(260);
            HWND nomi[]={lbl_ntok,lbl_temp,lbl_seme}, valori[]={G.ntok,G.temp,G.seme};
            int lung[]={55,110,56};
            for(int i=0;i<3;i++) {
                metti(nomi[i],x,y,px(lung[i]),rh); x+=px(lung[i]+6);
                campo(valori[i],x,y,px(78),rh); x+=px(95);
            }
        }
        metti(G.info3,l+pad,y+px(40),w-2*pad,px(28));
        y=t+alto+gap;
        for(int j=0;j<2;j++) {
            x=j?xr:l; pannello(x,y,wg,b-y);
            metti(j?lbl_mod:lbl_orig,x+pad,y+px(10),wg-2*pad,px(29));
            campo(j?G.mod:G.orig,x+pad,y+px(46),wg-2*pad,b-y-px(60));
        }
    } else if(G.pagina==3) {
        pannello(l,t,w,px(61)); y=t+px(13); x=l+pad;
        metti(lbl_corpus,x,y,px(64),rh); x+=px(70);
        int combo=w-2*pad-px(835);
        metti(G.cb_corpus,x,y,combo,px(340)); x+=combo+px(10);
        metti(G.indice_bt,x,y,px(170),rh); x+=px(180);
        metti(G.suggerisci,x,y,px(190),rh); x+=px(218);
        metti(lbl_feat4,x,y,px(66),rh); x+=px(71);
        campo(G.feat4,x,y,px(96),rh); x+=px(106);
        metti(G.mostra,x,y,r-pad-x,rh);
        y=t+px(61)+gap;
        int we=(int)((w-gap)*.535), wr=w-gap-we;
        pannello(l,y,we,b-y); x=l+we+gap;
        pannello(x,y,wr,b-y);
        titolo(l+pad,y+px(10),we-2*pad,px(29),TR(L"Esempi della feature",L"Feature examples"),V.grande,INCHIOSTRO);
        metti(G.esempi4,l+pad,y+px(44),we-2*pad,b-y-px(57));
        x+=pad; wr-=2*pad;
        metti(lbl_et,x,y+px(10),wr,px(26));
        campo(G.etichetta,x,y+px(41),wr-px(331),rh);
        metti(G.nomina,r-pad-px(320),y+px(41),px(160),rh);
        metti(G.salva,r-pad-px(150),y+px(41),px(150),rh);
        int ys=y+px(84),hs=(b-ys-px(86))/2;
        metti(lbl_sugg,x,ys,wr,px(29)); tabella(G.sugg,x,ys+px(34),wr,hs);
        colonne(G.sugg,wr,(int[]){75,115,68,156},4,3);
        ys+=hs+px(42);
        metti(lbl_tutte,x,ys,wr,px(29)); tabella(G.tutte,x,ys+px(34),wr,hs);
        colonne(G.tutte,wr,(int[]){80,90,170},3,2);
    } else {
        ui_token(l,t,w,h);
    }
    // Nuova scala o misura: si ridisegna tutto solo ora, con ogni controllo al suo posto.
    if(scala!=G.S || larg!=W || alt!=H)
        RedrawWindow(G.win,NULL,NULL,RDW_ERASE|RDW_INVALIDATE|RDW_ALLCHILDREN);
    else {
        InvalidateRect(G.tab,NULL,FALSE);
        InvalidateRect(G.win,NULL,FALSE);
    }
}
