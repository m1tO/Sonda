// Profili locali condivisi fra Token Explorer e Directional steering.
// Nessun segreto: per la chiave conserviamo soltanto il percorso.
#pragma once
#include <windows.h>
#include <stdio.h>
#include <wchar.h>

typedef struct {
    wchar_t nome[41], host[254], porta[6], utente[65], chiave[MAX_PATH];
    wchar_t cartella[257], modello[257];
} ServerSSH;
enum { SSH_MAX = 16, SSH_CMD = 2048 };
typedef struct { int n, attivo; ServerSSH v[SSH_MAX]; } ProfiliSSH;

static ServerSSH ssh_base(void) {
    ServerSSH p = {0};
    wcscpy(p.cartella,L"~/ds4");
    wcscpy(p.modello,L"ds4flash.gguf");
    return p;
}
static void ssh_predefiniti(ProfiliSSH *s) {
    *s = (ProfiliSSH){0};
    s->n = 1;
    s->v[0] = ssh_base();
    wcscpy(s->v[0].nome,L"sonda-ds4");
    wcscpy(s->v[0].host,L"sonda-ds4");
}

static int ssh_parola(const wchar_t *v, const wchar_t *extra) {
    if (!*v || *v == L'-') return 0;
    for (; *v; v++)
        if (!((*v >= 'a' && *v <= 'z') || (*v >= 'A' && *v <= 'Z') ||
              (*v >= '0' && *v <= '9') || wcschr(L"_.-",*v) || wcschr(extra,*v))) return 0;
    return 1;
}
static int ssh_percorso(const wchar_t *v) {
    if (v[0]=='~' && v[1]=='/') v+=2;
    return ssh_parola(v,L"/+");
}
static int ssh_valido(const ServerSSH *p) {
    if (!*p->nome || wcspbrk(p->nome,L"\r\n\t\"'&") || *p->nome==' ' || p->nome[wcslen(p->nome)-1]==' ') return 0;
    if (!ssh_parola(p->host,L":") || (*p->utente && !ssh_parola(p->utente,L""))) return 0;
    if (*p->porta && (wcsspn(p->porta,L"0123456789")!=wcslen(p->porta) ||
        _wtoi(p->porta)<1 || _wtoi(p->porta)>65535)) return 0;
    if (*p->chiave && (!((p->chiave[0]>='A' && p->chiave[0]<='Z') ||
        (p->chiave[0]>='a' && p->chiave[0]<='z')) || p->chiave[1]!=':' || p->chiave[2]!='\\' ||
        wcspbrk(p->chiave,L"\"\r\n%$") || p->chiave[wcslen(p->chiave)-1]=='\\')) return 0;
    return ssh_percorso(p->cartella) && ssh_percorso(p->modello);
}

// Gli argomenti locali vanno direttamente a CreateProcessW. I due percorsi remoti
// passano anche dalla shell Linux, perciò accettano solo caratteri semplici.
enum { SSH_SESSIONE, SSH_CONTROLLO, SSH_CONFIG };
static int ssh_comando(const ServerSSH *p, int modo, wchar_t *exe, wchar_t *cmd) {
    int prova=modo==SSH_CONTROLLO, config=modo==SSH_CONFIG;
    if (!ssh_valido(p)) return 0;
    UINT n=GetSystemDirectoryW(exe, MAX_PATH-24);
    if (!n || n>=MAX_PATH-24) return 0;
    wcscat(exe,L"\\OpenSSH\\ssh.exe");
    wchar_t remoto[1024];
    int k = swprintf(remoto,1024,prova ?
        L"cd %ls || exit 41; test -x ./sonda-ds4 || exit 42; test -f %ls && test -r %ls || exit 43" :
        L"cd %ls && exec ./sonda-ds4 %ls",p->cartella,p->modello,p->modello);
    if (k<=0 || k>=1024) return 0;
    k=swprintf(cmd,SSH_CMD,
        L"ssh.exe %ls-T -a -x -o ClearAllForwardings=yes -o PermitLocalCommand=no "
        L"-o ConnectTimeout=12 -o ServerAliveInterval=15 -o ServerAliveCountMax=3 "
        L"-o PreferredAuthentications=publickey %ls %ls%ls %ls%ls %ls%ls%ls %ls %ls%ls%ls",
        config ? L"-G " : L"",
        prova ? L"-o BatchMode=no -o StrictHostKeyChecking=ask" :
                L"-o BatchMode=yes -o StrictHostKeyChecking=yes",
        *p->porta ? L"-p " : L"", p->porta, *p->utente ? L"-l " : L"", p->utente,
        *p->chiave ? L"-o IdentitiesOnly=yes -i \"" : L"", p->chiave, *p->chiave ? L"\"" : L"",
        p->host,config ? L"" : L"\"",config ? L"" : remoto,config ? L"" : L"\"");
    return k>0 && k<SSH_CMD;
}

static int ssh_file(wchar_t *file) {
    DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",file,MAX_PATH);
    if (!n || n>=MAX_PATH-30) return 0;
    wcscat(file,L"\\Sonda\\server-ssh.ini");
    return 1;
}

#define SSH_CAMPI(F) F(nome) F(host) F(porta) F(utente) F(chiave) F(cartella) F(modello)
static int ssh_carica(ProfiliSSH *s,const wchar_t *file) {
    ProfiliSSH t={0};
    t.n=GetPrivateProfileIntW(L"ssh",L"profili",0,file);
    t.attivo=GetPrivateProfileIntW(L"ssh",L"attivo",0,file);
    if(t.n<1 || t.n>SSH_MAX || t.attivo<0 || t.attivo>=t.n) return 0;
    for(int j=0;j<t.n;j++){
        wchar_t sez[20]; swprintf(sez,20,L"server%d",j);
        ServerSSH *p=&t.v[j];
        wchar_t b[MAX_PATH+2];
#define LEGGI(k) if(GetPrivateProfileStringW(sez,L ## #k,L"",b,MAX_PATH+2,file)>=_countof(p->k))return 0; wcscpy(p->k,b);
        SSH_CAMPI(LEGGI)
#undef LEGGI
        if(!ssh_valido(p))return 0;
    }
    *s=t;return 1;
}
static int ssh_salva(const ProfiliSSH *s,const wchar_t *file) {
    wchar_t tmp[MAX_PATH],num[20];
    if(s->n<1 || s->n>SSH_MAX || s->attivo<0 || s->attivo>=s->n || wcslen(file)>=MAX_PATH-16)return 0;
    swprintf(tmp,MAX_PATH,L"%ls.%08lx.tmp",file,GetCurrentProcessId());
    HANDLE h=CreateFileW(tmp,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
    if(h==INVALID_HANDLE_VALUE)return 0;
    DWORD scritti=0;
    int ok=WriteFile(h,"\xff\xfe",2,&scritti,NULL) && scritti==2;
    CloseHandle(h);
    swprintf(num,20,L"%d",s->n);
    ok=ok && WritePrivateProfileStringW(L"ssh",L"profili",num,tmp);
    swprintf(num,20,L"%d",s->attivo);
    ok=ok && WritePrivateProfileStringW(L"ssh",L"attivo",num,tmp);
    for(int j=0;ok && j<s->n;j++) {
        const ServerSSH *p=&s->v[j];
        wchar_t sez[20];swprintf(sez,20,L"server%d",j);
        ok=ssh_valido(p);
#define SCRIVI(k) ok=ok && WritePrivateProfileStringW(sez,L ## #k,p->k,tmp);
        SSH_CAMPI(SCRIVI)
#undef SCRIVI
    }
    WritePrivateProfileStringW(NULL,NULL,NULL,tmp);
    if(ok && MoveFileExW(tmp,file,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return 1;
    DeleteFileW(tmp);
    return 0;
}
#undef SSH_CAMPI
