// Dialogo modale: solo "Salva e usa" sostituisce i profili sul disco.
#pragma once
#include "server_ids.h"
#include "server_riepilogo.h"
typedef struct { ProfiliSSH copia; int i; HANDLE prova; LetturaSSH lettura; } ModificaSSH;
static const wchar_t *ssh_nota(void) {
    return TR(L"Lascia vuoti i campi facoltativi per usare i valori di OpenSSH. Prova connessione verifica i file sul server. Controlla l’impronta al primo accesso.",
              L"Leave optional fields blank to use OpenSSH settings. Test connection checks the files on the server. Verify the fingerprint on first use.");
}
static void ssh_mostra(HWND h, ModificaSSH *m) {
    HWND lista=GetDlgItem(h,SSH_ELENCO);
    ComboBox_ResetContent(lista);
    for(int j=0;j<m->copia.n;j++)ComboBox_AddString(lista,m->copia.v[j].nome);
    int nuovo=m->i==m->copia.n;
    if(nuovo)ComboBox_AddString(lista,TR(L"Nuovo profilo",L"New profile"));
    ComboBox_SetCurSel(lista,m->i);
    ServerSSH p=nuovo ? ssh_base() : m->copia.v[m->i];
#define SSH_CAMPO(id,k) SendDlgItemMessageW(h,id,EM_SETLIMITTEXT,_countof(p.k)-1,0); SetDlgItemTextW(h,id,p.k)
    SSH_CAMPO(SSH_NOME,nome); SSH_CAMPO(SSH_HOST,host); SSH_CAMPO(SSH_PORTA,porta); SSH_CAMPO(SSH_UTENTE,utente);
    SSH_CAMPO(SSH_CHIAVE,chiave); SSH_CAMPO(SSH_CARTELLA,cartella); SSH_CAMPO(SSH_MODELLO,modello);
#undef SSH_CAMPO
    EnableWindow(GetDlgItem(h,SSH_ELIMINA),!nuovo);
    EnableWindow(GetDlgItem(h,SSH_NUOVO),!nuovo && m->copia.n<SSH_MAX);
    SetDlgItemTextW(h,SSH_NOTA,ssh_nota());
    ssh_attesa(h,&m->lettura,15);
}
static ServerSSH ssh_leggi_dialogo(HWND h) {
    ServerSSH p={0};
#define SSH_CAMPO(id,k) GetDlgItemTextW(h,id,p.k,_countof(p.k))
    SSH_CAMPO(SSH_NOME,nome); SSH_CAMPO(SSH_HOST,host); SSH_CAMPO(SSH_PORTA,porta); SSH_CAMPO(SSH_UTENTE,utente);
    SSH_CAMPO(SSH_CHIAVE,chiave); SSH_CAMPO(SSH_CARTELLA,cartella); SSH_CAMPO(SSH_MODELLO,modello);
#undef SSH_CAMPO
    return p;
}
static int ssh_valida_dialogo(HWND h,ModificaSSH *m,ServerSSH *p) {
    *p=ssh_leggi_dialogo(h);
    const wchar_t *errore=NULL;
    if(!*p->nome || !*p->host)
        errore=TR(L"Inserisci il nome del profilo e l’host o alias SSH.",L"Enter a profile name and an SSH host or alias.");
    else if(!ssh_parola(p->host,L":") || (*p->utente && !ssh_parola(p->utente,L"")))
        errore=TR(L"Scrivi solo l’host o l’alias. Indica utente e porta nei campi separati.",L"Enter just the host or alias. Use the separate fields for the user and port.");
    else if(*p->porta && (_wtoi(p->porta)<1 || _wtoi(p->porta)>65535))
        errore=TR(L"La porta va da 1 a 65535.",L"Port must be between 1 and 65535.");
    else if(!ssh_percorso(p->cartella) || !ssh_percorso(p->modello))
        errore=TR(L"Specifica cartella e modello Linux senza spazi. Sono ammessi lettere ASCII, cifre, /, _, -, +, . e il prefisso ~/.",
                  L"Enter Linux paths without spaces. Use ASCII letters, digits, /, _, -, +, . and the optional ~/ prefix.");
    else if(!ssh_valido(p))
        errore=TR(L"Controlla nome, porta e percorso locale della chiave.",L"Check the name, port and local key path.");
    else if(*p->chiave && (GetFileAttributesW(p->chiave)&FILE_ATTRIBUTE_DIRECTORY))
        errore=TR(L"Seleziona un file di chiave privata locale esistente.",L"Select an existing local private key file.");
    for(int j=0;!errore && j<m->copia.n;j++) if(j!=m->i && !_wcsicmp(p->nome,m->copia.v[j].nome))
        errore=TR(L"Questo nome è già in uso.",L"This name is already in use.");
    if(errore)SetDlgItemTextW(h,SSH_NOTA,errore);
    return !errore;
}
static void ssh_test_fine(HWND h,ModificaSSH *m,DWORD codice) {
    KillTimer(h,1);
    CloseHandle(m->prova); m->prova=NULL;
    for(int i=SSH_ELENCO;i<=SSH_PROVA;i++)EnableWindow(GetDlgItem(h,i),TRUE);
    EnableWindow(GetDlgItem(h,SSH_NUOVO),m->i<m->copia.n && m->copia.n<SSH_MAX);
    EnableWindow(GetDlgItem(h,SSH_ELIMINA),m->i<m->copia.n);
    EnableWindow(GetDlgItem(h,IDOK),TRUE);
    EnableWindow(GetDlgItem(h,SSH_RILEGGI),TRUE);
    SetDlgItemTextW(h,SSH_NOTA,
        codice==0 ? TR(L"Connessione riuscita. Programma e modello presenti.",L"Connected. Program and model found.") :
        codice==41 ? TR(L"SSH riuscito. Cartella remota non accessibile.",L"Connected. Remote directory is not accessible.") :
        codice==42 ? TR(L"SSH riuscito. Verifica che sonda-ds4 sia eseguibile nella cartella.",L"Connected. Check the sonda-ds4 executable in the directory.") :
        codice==43 ? TR(L"SSH riuscito. Modello assente o non leggibile.",L"Connected. Model missing or unreadable.") :
        TR(L"Connessione non riuscita. Controlla host, porta, utente, chiave e impronta SSH.",L"Connection failed. Check host, port, user, key and SSH fingerprint."));
}
static INT_PTR CALLBACK ssh_dialogo(HWND h,UINT msg,WPARAM wp,LPARAM lp) {
    ModificaSSH *m=(ModificaSSH *)GetWindowLongPtrW(h,DWLP_USER);
    if(msg==WM_INITDIALOG){
        m=(ModificaSSH *)lp; SetWindowLongPtrW(h,DWLP_USER,lp);
        SetWindowTextW(h,TR(L"Sonda  /  Server remoti",L"Sonda  /  Remote servers"));
        if(pt_inglese){
            const wchar_t *etichette[]={L"Profile",L"Profile name",L"SSH host or alias",L"Port",L"User",L"Private key (optional path)",L"Server directory",L"GGUF model on server",L"Address",L"Port",L"User",L"Identity file paths"};
            for(int j=0;j<12;j++)SetDlgItemTextW(h,SSH_TLS+j,etichette[j]);
            SetDlgItemTextW(h,SSH_RILEGGI,L"Refresh");
            SetDlgItemTextW(h,SSH_NUOVO,L"New");SetDlgItemTextW(h,SSH_ELIMINA,L"Delete");
            SetDlgItemTextW(h,SSH_SFOGLIA,L"Browse...");SetDlgItemTextW(h,SSH_PROVA,L"Test connection");
            SetDlgItemTextW(h,IDOK,L"Save and use");SetDlgItemTextW(h,IDCANCEL,L"Cancel");
        }
        ssh_mostra(h,m);return TRUE;
    }
    if(!m)return FALSE;
    if(msg==WM_DESTROY){ssh_ferma_lettura(h,&m->lettura);return FALSE;}
    if(msg==WM_TIMER && wp==SSH_TIMER_LEGGI){
        ServerSSH p=ssh_leggi_dialogo(h);
        ssh_avvia_lettura(h,&m->lettura,&p);return TRUE;
    }
    if(msg==WM_TIMER && wp==SSH_TIMER_ATTESA){ssh_attendi_lettura(h,&m->lettura);return TRUE;}
    if(msg==WM_TIMER && wp==1 && m->prova){
        DWORD codice;
        if(GetExitCodeProcess(m->prova,&codice) && codice!=STILL_ACTIVE)ssh_test_fine(h,m,codice);
        return TRUE;
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(wp)==IDCANCEL)){
        if(m->prova){TerminateProcess(m->prova,1);CloseHandle(m->prova);m->prova=NULL;}
        EndDialog(h,IDCANCEL);return TRUE;
    }
    if(msg!=WM_COMMAND || m->prova)return FALSE;
    int id=LOWORD(wp);
    if(id==SSH_RILEGGI){ssh_attesa(h,&m->lettura,15);return TRUE;}
    if(id==SSH_ELENCO && HIWORD(wp)==CBN_SELCHANGE){
        int j=ComboBox_GetCurSel(GetDlgItem(h,id));
        if(j>=0 && j<m->copia.n){m->i=j;ssh_mostra(h,m);}
    } else if(id==SSH_NUOVO && m->copia.n<SSH_MAX){
        m->i=m->copia.n;ssh_mostra(h,m); SetFocus(GetDlgItem(h,SSH_NOME));
    } else if(id==SSH_ELIMINA && m->i<m->copia.n){
        if(MessageBoxW(h,TR(L"Rimuovere il profilo locale? Il server e la chiave restano invariati.",L"Remove this local profile? The server and key are unchanged."),
                       L"Sonda",MB_YESNO|MB_ICONQUESTION|MB_DEFBUTTON2)==IDYES){
            int n=--m->copia.n;
            memmove(&m->copia.v[m->i],&m->copia.v[m->i+1],(n-m->i)*sizeof(ServerSSH));
            if(!n)ssh_predefiniti(&m->copia);
            m->i=0;ssh_mostra(h,m);
            SetDlgItemTextW(h,SSH_NOTA,TR(L"Premi Salva e usa per confermare. Senza profili personali resta l’alias di esempio.",L"Save and use to confirm. Without custom profiles the example alias remains."));
        }
    } else if(id==SSH_SFOGLIA) {
        wchar_t file[MAX_PATH]=L"";
        OPENFILENAMEW of={0};of.lStructSize=sizeof of;of.hwndOwner=h;of.lpstrFile=file;of.nMaxFile=MAX_PATH;
        of.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR|OFN_PATHMUSTEXIST;
        if(GetOpenFileNameW(&of))SetDlgItemTextW(h,SSH_CHIAVE,file);
    } else if(id==IDOK || id==SSH_PROVA) {
        ServerSSH p;
        if(!ssh_valida_dialogo(h,m,&p))return TRUE;
        if(id==SSH_PROVA){
            wchar_t exe[MAX_PATH],cmd[SSH_CMD];STARTUPINFOW si={0};si.cb=sizeof si;PROCESS_INFORMATION pi={0};
            if(!ssh_comando(&p,1,exe,cmd) || !CreateProcessW(exe,cmd,NULL,NULL,FALSE,CREATE_NEW_CONSOLE,NULL,NULL,&si,&pi)){
                SetDlgItemTextW(h,SSH_NOTA,TR(L"Impossibile avviare OpenSSH di Windows.",L"Could not start Windows OpenSSH."));return TRUE;
            }
            CloseHandle(pi.hThread);m->prova=pi.hProcess;
            for(int i=SSH_ELENCO;i<=SSH_PROVA;i++)EnableWindow(GetDlgItem(h,i),FALSE);
            EnableWindow(GetDlgItem(h,IDOK),FALSE);
            EnableWindow(GetDlgItem(h,SSH_RILEGGI),FALSE);
            SetDlgItemTextW(h,SSH_NOTA,TR(L"Verifica in corso nella finestra OpenSSH…",L"Checking in the OpenSSH window…"));
            SetTimer(h,1,200,NULL);
        } else {
            wchar_t file[MAX_PATH];
            m->copia.v[m->i]=p;
            if(m->i==m->copia.n)m->copia.n++;
            m->copia.attivo=m->i;
            if(!ssh_file(file) || !ssh_salva(&m->copia,file)){
                SetDlgItemTextW(h,SSH_NOTA,TR(L"Impossibile salvare i profili locali.",L"Could not save local profiles."));return TRUE;
            }
            EndDialog(h,IDOK);
        }
    } else if(HIWORD(wp)==EN_CHANGE && id>=SSH_NOME && id<=SSH_MODELLO){
        SetDlgItemTextW(h,SSH_NOTA,ssh_nota());
        if(id>=SSH_HOST && id<=SSH_CHIAVE)ssh_attesa(h,&m->lettura,350);
    }
    else return FALSE;
    return TRUE;
}
static void server_impostazioni(void) {
    if(G.occupato || X.busy || X.batch || X.altri)return;
    if(x_remoto()){KillTimer(G.win,TIMER_X);X.attesa=0;}
    ModificaSSH m={.copia=profili_ssh,.i=profili_ssh.attivo};
    INT_PTR r=DialogBoxParamW(GetModuleHandleW(NULL),MAKEINTRESOURCEW(SSH_DIALOG),G.win,ssh_dialogo,(LPARAM)&m);
    if(r==IDOK){
        if(x_remoto()){KillTimer(G.win,TIMER_X);X.attesa=0;x_svuota(1);}
        profili_ssh=m.copia;
        SetWindowTextW(X.host,server_attivo()->nome);
        aggiorna_tasti();
        stato(TR(L"Profilo SSH salvato. Seleziona DwarfStar per usare il server.",L"SSH profile saved. Select DwarfStar to use the server."));
    } else if(r==-1)stato(TR(L"Impossibile aprire le impostazioni SSH.",L"Could not open SSH settings."));
}
