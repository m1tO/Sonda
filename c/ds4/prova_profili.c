// gcc -O2 -Wall prova_profili.c -o prova_profili.exe && ./prova_profili.exe
#include <assert.h>
#include "../server_ssh.h"

int main(void) {
    wchar_t file[MAX_PATH],dir[MAX_PATH],exe[MAX_PATH],cmd[SSH_CMD];
    assert(ssh_file(file));
    assert(GetTempPathW(MAX_PATH,dir) && GetTempFileNameW(dir,L"ssh",0,file));
    ProfiliSSH s,t;
    ssh_predefiniti(&s);
    assert(ssh_comando(&s.v[0],0,exe,cmd));
    assert(wcsstr(cmd,L"StrictHostKeyChecking=yes") && wcsstr(cmd,L"BatchMode=yes"));
    assert(wcsstr(cmd,L"sonda-ds4 \"cd ~/ds4 && exec ./sonda-ds4 ds4flash.gguf\""));
    s.v[1]=ssh_base();s.attivo=1;s.n=2;
    ServerSSH *p=&s.v[1];
    wcscpy(p->nome,L"Città");
    wcscpy(p->host,L"server.example");
    wcscpy(p->utente,L"utente");
    wcscpy(p->porta,L"2222");
    wcscpy(p->chiave,L"C:\\Le mie chiavi\\id_ed25519");
    wcscpy(p->modello,L"/models/esempio-1.gguf");
    assert(ssh_comando(p,1,exe,cmd));
    assert(wcsstr(cmd,L"-p 2222 -l utente") && wcsstr(cmd,L"StrictHostKeyChecking=ask"));
    assert(wcsstr(cmd,L"-i \"C:\\Le mie chiavi\\id_ed25519\" server.example"));
    assert(wcsstr(cmd,L"test -r /models/esempio-1.gguf"));
    assert(ssh_salva(&s,file) && ssh_carica(&t,file));
    assert(t.n==2 && t.attivo==1 && !wcscmp(t.v[1].nome,p->nome) && !wcscmp(t.v[1].chiave,p->chiave));
    assert(ssh_comando(p,SSH_CONFIG,exe,cmd));
    assert(wcsstr(cmd,L"ssh.exe -G ") && wcsstr(cmd,L"-p 2222 -l utente") && !wcsstr(cmd,L"exec ./sonda-ds4"));
    wcscpy(p->host,L"2001:db8::1");
    assert(ssh_valido(p));
    wcscpy(p->porta,L"65536");assert(!ssh_valido(p));
    wcscpy(p->porta,L"0");assert(!ssh_valido(p));
    wcscpy(p->porta,L"22");wcscpy(p->cartella,L"~/a b");assert(!ssh_valido(p));
    wcscpy(p->cartella,L"~/ds4;");assert(!ssh_valido(p));
    wcscpy(p->cartella,L"~/ds4");wcscpy(p->modello,L"-V");assert(!ssh_valido(p));
    wcscpy(p->modello,L"modello.gguf");wcscpy(p->host,L"-V");assert(!ssh_valido(p));
    assert(!ssh_salva(&s,file) && ssh_carica(&t,file) && t.n==2);
    ssh_predefiniti(&s);
    assert(ssh_salva(&s,file) && ssh_carica(&t,file) && t.n==1 && t.attivo==0);
    assert(DeleteFileW(file));
    puts("OK: alias, host, porta, utente, chiave, percorsi, profili Unicode, salvataggio e ripristino.");
    return 0;
}
