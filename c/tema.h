// Tema chiaro di Sonda. Tutte le misure passano per px(), compresi font e tabelle.
#define CARTA RGB(255,255,255)
#define TELA RGB(245,247,250)
#define INCHIOSTRO RGB(26,35,53)
#define SECONDARIO RGB(81,96,118)
#define BORDO RGB(221,227,236)
#define CAMPO RGB(249,250,252)
#define INDACO RGB(73,67,191)
#define MENTA RGB(0,116,94)
#define LILLA RGB(239,239,255)
#define ACQUA RGB(228,247,241)
#define RIGA RGB(241,244,249)
#define SCELTA RGB(228,228,254)
enum { ID_MENO=910, ID_AUTO, ID_PIU, ID_IT, ID_EN };
static struct {
    HWND sopra, grafico;
    HFONT marchio, piccolo, grande, dati, numeri, icone;
    HBRUSH fondo, campo;
    HIMAGELIST righe;
    double dpi;
    int zoom, pronto, impagina, larg, alt;
    RECT pannelli[12], bordi[32];
    int np, nb;
    int area_stato;
    wchar_t modello[300], calcolo[160];
    int attivo;
    struct { RECT r; const wchar_t *s; COLORREF c; HFONT font; } testi[32];
    int nt;
} V;

static void pieno(HDC dc, RECT r, COLORREF colore) {
    SetDCBrushColor(dc, colore);
    FillRect(dc, &r, GetStockObject(DC_BRUSH));
}
static RECT area(int x,int y,int w,int h) { return (RECT){x,y,x+w,y+h}; }
static void tondo(HDC dc, RECT r, COLORREF sfondo, COLORREF linea, int raggio) {
    if (r.right<=r.left || r.bottom<=r.top) return;
    HGDIOBJ pen=SelectObject(dc,GetStockObject(DC_PEN)), br=SelectObject(dc,GetStockObject(DC_BRUSH));
    SetDCBrushColor(dc,sfondo); SetDCPenColor(dc,linea);
    RoundRect(dc,r.left,r.top,r.right,r.bottom,px(raggio*2),px(raggio*2));
    SelectObject(dc,br); SelectObject(dc,pen);
}
static void scritta(HDC dc, RECT r, const wchar_t *s, HFONT font, COLORREF c, UINT allinea) {
    SelectObject(dc,font); SetBkMode(dc,TRANSPARENT); SetTextColor(dc,c);
    DrawTextW(dc,s,-1,&r,allinea|DT_VCENTER|DT_SINGLELINE|DT_END_ELLIPSIS|DT_NOPREFIX);
}
// Riga selezionata nelle tabelle: il blu di Windows lasciava un buco dove una cella la disegna Sonda.
// Va chiamata in CDDS_ITEMPREPAINT (toglie il disegno di sistema) e dice se la riga è scelta.
static int riga_scelta(NMLVCUSTOMDRAW *cd) {
    cd->nmcd.uItemState &= ~(CDIS_SELECTED|CDIS_FOCUS);
    return ListView_GetItemState(cd->nmcd.hdr.hwndFrom,(int)cd->nmcd.dwItemSpec,LVIS_SELECTED)!=0;
}
// L'ordine a schermo delle schede: il numero della pagina resta quello di sempre.
static const int ORDINE_SCHEDE[]={0,1,3,2,4};
static void navigazione(HDC dc, RECT rc) {
    pieno(dc,rc,CARTA);
    int m=px(21), y=rc.bottom/2;
    // Segnale di Sonda
    int altezze[]={9,19,28,17,8};
    for (int i=0;i<5;i++) {
        int a=px(altezze[i]); COLORREF c=i<3?INDACO:MENTA;
        tondo(dc,area(m+px(i*7),y-a/2,px(5),a),c,c,3);
    }
    scritta(dc,area(m+px(41),0,px(95),rc.bottom),L"Sonda",V.marchio,INCHIOSTRO,0);
    int x=m+px(144);
    pieno(dc,area(x-px(12),y-px(13),1,px(26)),BORDO);
    for (int k=0;k<N_SCHEDE;k++) {
        int i=ORDINE_SCHEDE[k];
        SIZE sz; SelectObject(dc,G.font_b);
        GetTextExtentPoint32W(dc,NOMI_SCHEDE[i],(int)wcslen(NOMI_SCHEDE[i]),&sz);
        int w=sz.cx+px(32);
        RECT r=area(x,0,w,rc.bottom); rett_schede[i]=r;
        int attiva=G.pagina==i;
        if (attiva || scheda_sopra==i) {
            COLORREF c=attiva?LILLA:TELA;
            tondo(dc,area(x,y-px(18),w,px(36)),c,c,8);
        }
        scritta(dc,r,NOMI_SCHEDE[i],G.font_b,attiva?INDACO:SECONDARIO,DT_CENTER);
        x+=w+px(4);
    }
    pieno(dc,area(0,rc.bottom-1,rc.right,1),BORDO);
}
