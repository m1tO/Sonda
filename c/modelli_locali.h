// Modelli di Token Explorer. Legge i GGUF sul PC senza avviare servizi
// né scrivere nella libreria di Ollama. Nessun percorso arriva dal JSON.
typedef struct {
    wchar_t nome[MAX_PATH];
    char file[4*MAX_PATH];
    int ollama;
} FileLocale;
typedef struct { FileLocale *v; int n; } ElencoLocale;

static void locale_aggiungi(ElencoLocale *l, const wchar_t *nome, const wchar_t *file, int ollama) {
    FILE *f=_wfopen(file,L"rb");
    if(!f) return;
    char firma[4];
    int ok=fread(firma,1,4,f)==4 && !memcmp(firma,"GGUF",4);
    fclose(f);
    if(!ok) return;
    char *p=U8(file);
    if(!p) return;
    for(int i=0;i<l->n;i++) if(!_stricmp(p,l->v[i].file) || !lstrcmpiW(nome,l->v[i].nome)) {
        free(p); return;
    }
    FileLocale *v=realloc(l->v,(l->n+1)*sizeof *v);
    if(v) {
        l->v=v;
        lstrcpynW(v[l->n].nome,nome,MAX_PATH);
        snprintf(v[l->n].file,sizeof v->file,"%s",p);
        v[l->n].ollama=ollama;
        l->n++;
    }
    free(p);
}

static const char *locale_campo(const char *s, const char *chiave, const char *fine) {
    const char *p=strstr(s,chiave);
    if(!p || p>=fine) return NULL;
    p+=strlen(chiave); p+=strspn(p," \t\r\n");
    if(*p!=':') return NULL;
    p++; p+=strspn(p," \t\r\n");
    return p<fine && *p=='"'?p+1:NULL;
}

// Formato classico con layers, oppure riferimento v2 a un manifest in blobs.
// Accetta solo digest esadecimali e un singolo layer di pesi senza adapter.
static int locale_manifest(const wchar_t *base, const wchar_t *nome, wchar_t *file, int profondita) {
    FILE *f=_wfopen(nome,L"rb");
    if(!f) return 0;
    char *s=malloc(1024*1024+1);
    if(!s) { fclose(f); return 0; }
    size_t n=fread(s,1,1024*1024,f);
    int ok=0;
    fclose(f); s[n]=0;
    if(n==1024*1024 || strstr(s,"application/vnd.ollama.image.adapter")) goto fine;
    const char *tipo="\"application/vnd.ollama.image.model\"";
    const char *m=strstr(s,tipo), *inizio=s, *fine=s+n;
    if(m) {
        if(strstr(m+strlen(tipo),tipo)) goto fine;
        inizio=m;
        while(inizio>s && *inizio!='{') inizio--;
        fine=strchr(m,'}');
        if(!fine || *inizio!='{' || locale_campo(inizio,"\"mediaType\"",fine)!=m+1) goto fine;
    } else if(profondita || strstr(s,"\"layers\"")) goto fine;
    const char *d=locale_campo(inizio,"\"digest\"",fine);
    if(!d || fine-d<72 || (strncmp(d,"sha256:",7) && strncmp(d,"sha256-",7))) goto fine;
    d+=7;
    if(strspn(d,"0123456789abcdefABCDEF")!=64 || d[64]!='"') goto fine;
    wchar_t blob[MAX_PATH];
    if(swprintf(blob,MAX_PATH,L"%ls\\blobs\\sha256-%.64hs",base,d)<0) goto fine;
    if(m) { lstrcpynW(file,blob,MAX_PATH); ok=1; }
    else ok=locale_manifest(base,blob,file,1);
fine:
    free(s); return ok;
}

static void locale_visita(ElencoLocale *l,const wchar_t *base,const wchar_t *dir,
                          int livello,int ollama,const wchar_t *rel) {
    WIN32_FIND_DATAW fd; wchar_t filtro[MAX_PATH];
    if(swprintf(filtro,MAX_PATH,L"%ls\\*",dir)<0) return;
    HANDLE h=FindFirstFileW(filtro,&fd);
    if(h==INVALID_HANDLE_VALUE) return;
    do {
        const wchar_t *nome=fd.cFileName;
        wchar_t p[MAX_PATH], et[MAX_PATH];
        int cartella=fd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY;
        if(*nome==L'.' || (cartella && (fd.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT))) continue;
        if(swprintf(p,MAX_PATH,L"%ls\\%ls",dir,nome)<0) continue;
        if(cartella) {
            if(livello>=3) continue;
            if(ollama && (!livello || (livello==1 && !lstrcmpiW(nome,L"library")))) et[0]=0;
            else if(swprintf(et,MAX_PATH,L"%ls%ls%ls",rel,*rel?L"/":L"",nome)<0) continue;
            locale_visita(l,base,p,livello+1,ollama,et);
        } else if(ollama && livello==3) {
            wchar_t file[MAX_PATH];
            if(swprintf(et,MAX_PATH,L"%ls:%ls",rel,nome)>=0 && locale_manifest(base,p,file,0))
                locale_aggiungi(l,et,file,1);
        } else if(!ollama && wcslen(nome)>5 && !lstrcmpiW(nome+wcslen(nome)-5,L".gguf")) {
            // Proiettori visivi e parti successive di un GGUF diviso non si aprono da soli.
            const wchar_t *parte=wcsstr(nome,L"-of-");
            if(wcsstr(nome,L"mmproj") || (parte && parte-nome>=6 && wcsncmp(parte-6,L"-00001",6))) continue;
            if(swprintf(et,MAX_PATH,L"%ls%ls%ls",rel,*rel?L"/":L"",nome)>=0)
                { et[wcslen(et)-5]=0; locale_aggiungi(l,et,p,0); }
        }
    } while(FindNextFileW(h,&fd));
    FindClose(h);
}

static void locale_cerca(ElencoLocale *l) {
    free(l->v); *l=(ElencoLocale){0};
    wchar_t base[MAX_PATH], dir[MAX_PATH];
    DWORD k=GetEnvironmentVariableW(L"OLLAMA_MODELS",base,MAX_PATH);
    if(!k) k=ExpandEnvironmentStringsW(L"%USERPROFILE%\\.ollama\\models",base,MAX_PATH);
    if(k && k<MAX_PATH) {
        const wchar_t *tipi[]={L"manifests-v2",L"manifests"};
        for(int i=0;i<2;i++) if(swprintf(dir,MAX_PATH,L"%ls\\%ls",base,tipi[i])>=0)
            locale_visita(l,base,dir,0,1,L"");
    }
    wchar_t *gguf=W(G.dir_modelli);
    if(gguf) { locale_visita(l,NULL,gguf,0,0,L""); free(gguf); }
}
