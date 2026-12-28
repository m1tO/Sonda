// ssh -G calcola la configurazione effettiva senza aprire una sessione.
// La risposta resta in memoria e non passa per i campi salvati del profilo.
#pragma once
enum { SSH_TIMER_LEGGI=2, SSH_TIMER_ATTESA=3 };
typedef struct {
    HANDLE processo, lettura;
    ULONGLONG avvio;
    DWORD n;
    char testo[65536];
} LetturaSSH;

static void ssh_ferma_lettura(HWND h,LetturaSSH *l) {
    KillTimer(h,SSH_TIMER_LEGGI); KillTimer(h,SSH_TIMER_ATTESA);
    if(l->processo){
        if(WaitForSingleObject(l->processo,0)==WAIT_TIMEOUT)TerminateProcess(l->processo,1);
        CloseHandle(l->processo);
    }
    if(l->lettura)CloseHandle(l->lettura);
    SecureZeroMemory(l,sizeof *l);
}
static void ssh_attesa(HWND h,LetturaSSH *l,UINT ritardo){
    ssh_ferma_lettura(h,l);
    for(int id=SSH_EFF_HOST;id<=SSH_EFF_CHIAVE;id++)SetDlgItemTextW(h,id,L"");
    SetDlgItemTextW(h,SSH_RIEPILOGO,TR(L"OpenSSH · lettura…",L"OpenSSH · reading…"));
    SetTimer(h,SSH_TIMER_LEGGI,ritardo,NULL);
}
static void ssh_mancante(HWND h,LetturaSSH *l) {
    for(int id=SSH_EFF_HOST;id<=SSH_EFF_CHIAVE;id++)SetDlgItemTextW(h,id,L"");
    ssh_ferma_lettura(h,l);
    SetDlgItemTextW(h,SSH_RIEPILOGO,TR(L"OpenSSH · dati non disponibili",L"OpenSSH · unavailable"));
}
static void ssh_avvia_lettura(HWND h,LetturaSSH *l,const ServerSSH *campi) {
    // Solo i campi SSH influenzano -G, anche a profilo ancora senza nome.
    ServerSSH p=ssh_base();
    wcscpy(p.nome,L"SSH"); wcscpy(p.host,campi->host); wcscpy(p.porta,campi->porta);
    wcscpy(p.utente,campi->utente); wcscpy(p.chiave,campi->chiave);
    ssh_ferma_lettura(h,l);
    if(!*p.host){
        SetDlgItemTextW(h,SSH_RIEPILOGO,TR(L"OpenSSH · inserisci un host o alias",L"OpenSSH · enter a host or alias"));
        return;
    }
    wchar_t cmd[SSH_CMD],exe[MAX_PATH];
    if(!ssh_comando(&p,SSH_CONFIG,exe,cmd)){ssh_mancante(h,l);return;}
    SECURITY_ATTRIBUTES sa={sizeof sa,NULL,TRUE};
    STARTUPINFOW si={0};si.cb=sizeof si;si.dwFlags=STARTF_USESTDHANDLES;
    si.hStdInput=si.hStdError=CreateFileW(L"NUL",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
                                           &sa,OPEN_EXISTING,0,NULL);
    PROCESS_INFORMATION pi={0};
    int ok=si.hStdInput!=INVALID_HANDLE_VALUE && CreatePipe(&l->lettura,&si.hStdOutput,&sa,16384) &&
        SetHandleInformation(l->lettura,HANDLE_FLAG_INHERIT,0) &&
        CreateProcessW(exe,cmd,NULL,NULL,TRUE,CREATE_NO_WINDOW,NULL,NULL,&si,&pi);
    if(si.hStdOutput)CloseHandle(si.hStdOutput);
    if(si.hStdInput!=INVALID_HANDLE_VALUE)CloseHandle(si.hStdInput);
    if(!ok){ssh_mancante(h,l);return;}
    CloseHandle(pi.hThread);
    l->processo=pi.hProcess;l->avvio=GetTickCount64();
    if(!SetTimer(h,SSH_TIMER_ATTESA,40,NULL))ssh_mancante(h,l);
}
static int ssh_mostra_effettivi(HWND h,char *testo) {
    wchar_t chiavi[4096]=L"",val[1024];
    int trovati=0;
    char *stato=NULL;
    for(char *r=strtok_s(testo,"\r\n",&stato);r;r=strtok_s(NULL,"\r\n",&stato)){
        char *s=strchr(r,' ');
        if(!s)continue;
        *s++=0;
        if(!*s || !MultiByteToWideChar(CP_UTF8,0,s,-1,val,_countof(val)))continue;
        if(!strcmp(r,"hostname")){SetDlgItemTextW(h,SSH_EFF_HOST,val);trovati|=1;}
        else if(!strcmp(r,"port")){SetDlgItemTextW(h,SSH_EFF_PORTA,val);trovati|=2;}
        else if(!strcmp(r,"user")){SetDlgItemTextW(h,SSH_EFF_UTENTE,val);trovati|=4;}
        else if(!strcmp(r,"identityfile") && wcslen(chiavi)+wcslen(val)+3<_countof(chiavi)){
            if(*chiavi)wcscat(chiavi,L" · ");
            wcscat(chiavi,val);
        }
    }
    if(trovati!=7)return 0;
    SetDlgItemTextW(h,SSH_EFF_CHIAVE,chiavi);
    SetDlgItemTextW(h,SSH_RIEPILOGO,TR(L"Valori effettivi di OpenSSH · sola lettura",L"Effective OpenSSH settings · read only"));
    return 1;
}
static void ssh_attendi_lettura(HWND h,LetturaSSH *l) {
    if(!l->processo)return;
    DWORD esito=0,disponibili=0,letti;
    if(GetTickCount64()-l->avvio>4000 || !GetExitCodeProcess(l->processo,&esito)){
        ssh_mancante(h,l);return;
    }
    while(PeekNamedPipe(l->lettura,NULL,0,NULL,&disponibili,NULL) && disponibili){
        if(disponibili>=sizeof l->testo-l->n || !ReadFile(l->lettura,l->testo+l->n,disponibili,&letti,NULL) || !letti){
            ssh_mancante(h,l);return;
        }
        l->n+=letti;
    }
    if(esito==STILL_ACTIVE)return;
    if(esito || !ssh_mostra_effettivi(h,l->testo))ssh_mancante(h,l);
    else ssh_ferma_lettura(h,l);
}
