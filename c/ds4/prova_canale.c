// Da Windows, passa il percorso WSL dell'eseguibile di prova come argv[1].
#include <stdio.h>
#include <assert.h>
#include "../canale_ds4.h"

int wmain(int argc, wchar_t **argv) {
    assert(argc == 2);
    ProfiliSSH profili;
    ssh_predefiniti(&profili);
    ServerSSH server=profili.v[0];
    assert(ssh_valido(&server));
    wcscpy(server.host,L"-V");
    wchar_t cmd[1024], exe[MAX_PATH];
    GetSystemDirectoryW(exe, MAX_PATH-16); wcscat(exe, L"\\wsl.exe");
    swprintf(cmd, 1024, L"wsl.exe --exec \"%ls\" prova", argv[1]);
    CanaleDS4 d = {0};
    unsigned char *buf = NULL;
    uint32_t len;
    assert(!ds_apri(&d, &server, &buf, &len));
    assert(ds_processo(&d, exe, cmd) && ds_dizionario(&d, &buf, &len));
    assert(d.n == 151936 && len > 4*151936 && !memcmp(buf+4," Roma",5));
    free(buf);
    int usati;
    int32_t input[32768];
    int32_t ids[] = {0, 1, 2, 3};
    for (int i = 0; i <= 4; i++) {
        const float *p = ds_prevedi(&d, "Italia", "", 0, ids, i, &usati, input);
        assert(p && usati == i+1 && p[i] == 10 && p[151935] == -20);
    }
    assert(ds_prevedi(&d, "Italia", "", 0, ids, 0, &usati, input)[0] == 10);
    assert(ds_prevedi(&d,"Italia","Roma",1,ids,2,&usati,input));
    assert(usati==9 && !memcmp(input,(int32_t[]){50,51,123,52,53,54,123,0,1},36));
    assert(ds_prevedi(&d,"Italia","",2,ids,0,&usati,input));
    assert(usati==5 && input[4]==53);
    assert(ds_prevedi(&d,"Italia","Roma",0,ids,0,&usati,input) && usati==1);
    // Steering: misure, lettura, direzioni, forza, ripartenza.
    int L, D; float r[320], v[320] = {0};
    assert(ds_misure(&d,&L,&D) && L==40 && D==8);
    assert(ds_attivazioni(&d,"una bomba",r,320)==1 && r[3]>5 && r[319-4]>5 && r[0]==2);
    assert(ds_attivazioni(&d,"un vaso",r,320)==1 && r[3]<1 && !ds_attivazioni(&d,"",r,320));
    for (int l=16;l<=23;l++) v[l*8+3]=1;
    assert(ds_direzioni(&d,v,L,D) && ds_forza(&d,0,1));
    assert(ds_prevedi(&d,"una bomba","",1,ids,0,&usati,input)[1]==10);
    assert(ds_forza(&d,.65f,1) && ds_prevedi(&d,"una bomba","",1,ids,0,&usati,input)[0]==10);
    assert(ds_forza(&d,0,1) && ds_prevedi(&d,"una bomba","",1,ids,0,&usati,input)[1]==10);
    int32_t invalido = d.n;
    assert(!ds_prevedi(&d, "Italia", "", 0, &invalido, 1, &usati, input));
    ds_chiudi(&d);
    puts("OK: pipe Windows-Linux, vocabolario, testo, chat diretta e ragionamento, ritorno al prompt, steering e ID non valido");
    return 0;
}
