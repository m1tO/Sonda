// Tema chiaro di Sonda. Tutte le misure passano per px(), compresi font e tabelle.
#define CARTA RGB(255,255,255)
#define TELA RGB(243,245,251)
#define INCHIOSTRO RGB(26,33,57)
#define SECONDARIO RGB(76,88,114)
#define BORDO RGB(218,224,237)
#define CAMPO RGB(248,249,253)
#define INDACO RGB(80,63,193)
#define MENTA RGB(0,116,95)
#define LILLA RGB(239,236,255)
#define ACQUA RGB(222,247,239)
#define RIGA RGB(236,239,247)
#define SCELTA RGB(224,218,253)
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
    int m=px(20), y=rc.bottom/2;
    // Segnale di Sonda
    int altezze[]={10,22,32,18,9};
    for (int i=0;i<5;i++) {
        int a=px(altezze[i]); COLORREF c=i<3?INDACO:MENTA;
        tondo(dc,area(m+px(i*7),y-a/2,px(5),a),c,c,3);
    }
    scritta(dc,area(m+px(43),0,px(95),rc.bottom),L"Sonda",V.marchio,INCHIOSTRO,0);
    int x=m+px(148);
    pieno(dc,area(x-px(12),y-px(13),1,px(26)),BORDO);
    for (int k=0;k<N_SCHEDE;k++) {
        int i=ORDINE_SCHEDE[k];
        SIZE sz; SelectObject(dc,G.font_b);
        GetTextExtentPoint32W(dc,NOMI_SCHEDE[i],(int)wcslen(NOMI_SCHEDE[i]),&sz);
        int w=sz.cx+px(30);
        RECT r=area(x,0,w,rc.bottom); rett_schede[i]=r;
        int attiva=G.pagina==i;
        if (scheda_sopra==i && !attiva) tondo(dc,area(x,y-px(18),w,px(36)),TELA,TELA,7);
        scritta(dc,r,NOMI_SCHEDE[i],G.font_b,attiva?INDACO:SECONDARIO,DT_CENTER);
        if (attiva) pieno(dc,area(x+px(9),r.bottom-px(4),w-px(18),px(4)),INDACO);
        x+=w+px(4);
    }
    pieno(dc,area(0,rc.bottom-1,rc.right,1),BORDO);
}
