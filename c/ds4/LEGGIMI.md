# DwarfStar per Token Explorer e Directional steering

La finestra di Sonda gira in Windows. Il processo Linux `sonda-ds4` mantiene il modello e la cache della sessione sulla macchina remota. Usa l'API C di [DwarfStar dd23541](https://github.com/antirez/ds4/tree/dd23541a2df726dae82fbba1cbb4fb233a6e5f02) direttamente, senza patch al server HTTP. Lo usano Token Explorer e i gruppi A−B di Directional steering.

## Collegare un server Linux

Un server Linux con accesso SSH, l’eseguibile `sonda-ds4` e un modello GGUF compatibile può essere
in rete locale o presso un provider. Per prepararlo segui la [compilazione manuale](#compilazione-manuale-su-linux).
Se hai già un eseguibile compatibile puoi riusarlo. Una normale API HTTP non parla il protocollo SND2.

1. In Sonda apri **Impostazioni → Server remoti → Nuovo**. Dai un nome al profilo. Come host scrivi un nome DNS, un indirizzo IP o un alias di OpenSSH. Utente e porta hanno campi separati. Lascia vuoti i campi facoltativi per usare i valori di OpenSSH.
2. **Sfoglia** seleziona il percorso della chiave privata sul PC. Per una chiave protetta usa ssh-agent. La generazione richiede l’autenticazione non interattiva a chiave pubblica.
3. **Cartella sul server** contiene l’eseguibile `sonda-ds4` e vale inizialmente `~/ds4`. **Modello GGUF sul server** accetta un percorso assoluto oppure relativo a quella cartella. Il valore iniziale è `ds4flash.gguf`. Per cartelle con spazi crea sul server un collegamento simbolico con un nome semplice.
4. **Prova connessione** apre OpenSSH, verifica che il programma sia eseguibile e il modello leggibile. Al primo accesso confronta l’impronta mostrata con quella comunicata dall’amministratore del server prima di accettarla. Il test non carica il modello né verifica la compatibilità della GPU.
5. Con **Salva e usa** salvi i profili, chiudi l’eventuale connessione precedente e scegli quello attivo. **Annulla** scarta le modifiche. **Elimina** rimuove il profilo solo dal PC dopo la conferma con **Salva e usa**. Sonda conserva fino a 16 profili in `%LOCALAPPDATA%\Sonda\server-ssh.ini`. Il file contiene indirizzi e percorsi privati. Tienilo fuori dal repository.
6. Scegli **DwarfStar**. In Token Explorer premi **Collega**. In Directional steering usa gruppi A e B di uguale lunghezza e premi **Genera**. Verifica prima di inviare che il profilo sia quello desiderato. I testi vengono elaborati dal server selezionato.

Il profilo iniziale usa l’alias di esempio `sonda-ds4` per compatibilità con installazioni precedenti.

## Esempio RunPod con volume già predisposto

1. Il kit presuppone un Pod **già avviato** con SSH TCP diretto, volume dati con i file descritti al punto 4 in `/workspace`, CUDA con `nvcc`, GNU Make, GCC, G++, Python 3.11 o successivo e spazio per la copia locale di Nano Compact (circa 40 GB). Chiudi altre sessioni di inferenza sulla stessa GPU per liberare la memoria.
2. Configura un alias SSH in `%USERPROFILE%\.ssh\config` con i dati TCP del Pod. Esempio da completare con i propri valori.

   ```text
   Host sonda-ds4
       HostName INDIRIZZO_TCP_DEL_POD
       Port PORTA_SSH_DEL_POD
       User root
       IdentityFile ~/.ssh/id_ed25519
       IdentitiesOnly yes
   ```

3. Verifica l'impronta del server e l'accesso con `ssh sonda-ds4`. La chiave deve essere utilizzabile in modalità non interattiva. Il client richiede un host già conosciuto e usa OpenSSH di Windows.
4. Dalla cartella di questo file esegui in PowerShell `./Prepara-DS4.ps1 -AliasSSH sonda-ds4`. Lo script invia al Pod solo i cinque file del kit per la compilazione. Se manca `~/ds4`, usa l'archivio verificato `/workspace/dwarfstar/ds4-dd23541-lab2.tar.gz`. Se manca il modello locale, copia Nano Compact da `/workspace/models/mistral` e verifica il file. Se esiste già `~/ds4/ds4flash.gguf`, usa quel modello. La compilazione CUDA sceglie l'architettura della prima GPU.
5. In **Token Explorer** seleziona **DwarfStar**, scegli il profilo con lo stesso alias e premi **Collega**. Il primo passo carica il modello e trasferisce il dizionario. Puoi usare DS4 anche senza caricare un modello locale.

Il collegamento **Apri Mistral Nano** seleziona già **Chat · risposta diretta**.
L’apertura della finestra lascia il Pod nello stato corrente. Dopo **Collega**, le
modifiche ai due campi vengono inviate al server per aggiornare le probabilità.
Il client e il processo sul Pod devono usare entrambi il protocollo SND2. Se hai
installato una versione precedente, ricompila con il kit incluso.

- In **Chat · risposta diretta** DS4 prepara il messaggio utente con il formato
  Mistral e inserisce `[THINK][/THINK]` prima della risposta parziale.
- In **Chat · ragionamento** apre solo `[THINK]`.
- In **Testo libero** i due campi vengono tokenizzati insieme, senza messaggi di chat.

I token generati sono passati per ID. Il server restituisce la sequenza di ID elaborata
e i logit in float32, circa 4 byte per token del vocabolario a ogni passo.
Temperatura, filtri e scelta del token sono gestiti da Sonda, senza penalità di ripetizione.
Il contesto predefinito è 4096. Il processo sul Pod legge la variabile d’ambiente
`SONDA_CTX` (da 4096 a 32768) se definita nella sessione SSH non interattiva.
Aumentare il contesto richiede memoria aggiuntiva. La schermata mostra la capacità
dichiarata dal processo all’avvio.

## Directional steering

DwarfStar ha lo steering per DeepSeek, GLM e Qwen ma non per Mistral 5. `steering.patch` lo aggiunge a Mistral 5 su una GPU:
dopo ogni blocco applica la stessa funzione GPU di DwarfStar a ciascun flusso del residuale, come fa DeepSeek V4.1, e
permette di leggere il residuale dell'ultimo token. `prepara.sh` applica la patch una volta sola e conserva gli originali in
`ds4.c.orig` e `ds4.h.orig`. Con forza zero il calcolo resta quello di DwarfStar. La patch contiene parti di DwarfStar, distribuito
con licenza MIT: vedi [LICENSE-ds4.txt](LICENSE-ds4.txt).

La patch è stata compilata senza GPU e il protocollo provato con un modello simulato. **Non è ancora stata verificata su un
Pod vero.** Chi ha preparato il Pod prima dello steering deve rilanciare `Prepara-DS4.ps1`. Una Sonda precedente continua a
funzionare con il programma nuovo.

Seleziona **Ollama** per chiudere il canale SSH. **La disconnessione non spegne il Pod**. Gestisci l'arresto dalla console RunPod. Il kit non avvia, arresta o elimina risorse cloud.

## Compilazione manuale su Linux

Copia `sonda_ds4.c`, `sonda.mk` e `steering.patch` nella cartella `~/ds4` di DwarfStar e applica la patch con `patch -p1 < steering.patch`. Assicurati che `ds4flash.gguf` punti a un GGUF supportato. Per la L40S esegui dalla stessa cartella

```sh
make -j6 -f Makefile -f sonda.mk sonda-ds4 CUDA_ARCH=sm_89
./sonda-ds4 --help
```

Per una compilazione CPU usa il target `sonda-ds4-cpu`. Per impostazione predefinita Sonda cerca l'eseguibile `~/ds4/sonda-ds4`. Per diagnosticare problemi di avvio, esegui da Windows `ssh -T sonda-ds4 "cd ~/ds4 && ./sonda-ds4 --help && ls -lhL ds4flash.gguf"`.

## Verifiche disponibili senza GPU

I test seguenti si trovano nei sorgenti su GitHub.

- Da `c/ds4` su Windows usa `gcc -O2 prova_profili.c -o prova_profili.exe` e avvia il test per verificare alias, validazione e salvataggio senza contattare un server.

- Con DwarfStar in `$DS4`, applica prima `steering.patch`, poi compila da questa cartella sotto WSL il sostituto del modello con `gcc -O2 -I"$DS4" sonda_ds4.c prova_ds4.c -o simulatore`.
- Compila da Windows `gcc -O2 -municode prova_canale.c -o prova_canale.exe` e passa come argomento a `prova_canale.exe` il percorso assoluto Linux del simulatore. La prova verifica il protocollo con dati sintetici e richiede WSL.
- Da `c` esegui `gcc -O2 prova_token.c -o prova_token.exe -lm` e poi `./prova_token.exe` per controllare i calcoli.
- La prova grafica locale `Sonda.exe --prova 9 --modello 0 --foto prova.bmp` salva anche i primi candidati in `prova.bmp.txt`.

Il protocollo è stato verificato tra Windows e WSL con dati sintetici. Su RunPod la prova con DwarfStar dd23541 e Mistral Nano Compact su NVIDIA L40S (CUDA 13.2, sm_89) ha verificato la compilazione, i 262144 token, il contesto da 4096 posizioni, le tre modalità di input, i cutoff A/B e il ritorno alla previsione iniziale dopo aver annullato un token.

Il kit legge i sorgenti e il modello da /workspace e lavora sul disco temporaneo del pod in ~/ds4. Dopo uno stop controlla indirizzo e porta TCP, aggiorna l’alias SSH se necessario e ripeti la preparazione se la cartella temporanea non esiste più.
