# DwarfStar per Token Explorer

La finestra di Sonda gira in Windows. Il processo Linux `sonda-ds4` mantiene il modello e la cache della sessione sulla macchina remota. Usa l'API C di [DwarfStar dd23541](https://github.com/antirez/ds4/tree/dd23541a2df726dae82fbba1cbb4fb233a6e5f02) direttamente, senza patch al server HTTP. Il supporto DS4 riguarda soltanto Token Explorer.

## RunPod con il volume AI Lab

1. Il kit presuppone un Pod **già avviato** con SSH TCP diretto, volume AI Lab in `/workspace`, CUDA con `nvcc`, GNU Make, GCC, G++, Python 3.11 o successivo e spazio per la copia locale di Nano Compact (circa 40 GB). Chiudi altre sessioni di inferenza sulla stessa GPU per liberare la memoria.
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
4. Dalla cartella di questo file esegui in PowerShell `./Prepara-DS4.ps1 -AliasSSH sonda-ds4`. Lo script invia al Pod solo i quattro file del kit per la compilazione. Se manca `~/ds4`, usa l'archivio verificato `/workspace/dwarfstar/ds4-dd23541-lab2.tar.gz`. Se manca il modello locale, copia Nano Compact da `/workspace/models/mistral` e verifica il file. Se esiste già `~/ds4/ds4flash.gguf`, usa quel modello. La compilazione CUDA sceglie l'architettura della prima GPU.
5. In **Token Explorer** seleziona **DwarfStar**, indica lo stesso alias e premi **Collega**. Il primo passo carica il modello e trasferisce il dizionario. Puoi usare DS4 anche senza caricare un modello locale.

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

Seleziona **Catalogo** o **Sul PC · Ollama** per chiudere il canale SSH. **La disconnessione non spegne il Pod**. Gestisci l'arresto dalla console RunPod. Il kit non avvia, arresta o elimina risorse cloud.

## Compilazione manuale su Linux

Copia `sonda_ds4.c` e `sonda.mk` nella cartella `~/ds4` di DwarfStar. Assicurati che `ds4flash.gguf` punti a un GGUF supportato. Per la L40S esegui dalla stessa cartella

```sh
make -j6 -f Makefile -f sonda.mk sonda-ds4 CUDA_ARCH=sm_89
./sonda-ds4 --help
```

Per una compilazione CPU usa il target `sonda-ds4-cpu`. Il programma integrato cerca l'eseguibile `~/ds4/sonda-ds4`. Per diagnosticare problemi di avvio, esegui da Windows `ssh -T sonda-ds4 "cd ~/ds4 && ./sonda-ds4 --help && ls -lhL ds4flash.gguf"`.

## Verifiche disponibili senza GPU

- Con DwarfStar in `$DS4`, compila da questa cartella sotto WSL il sostituto del modello con `gcc -O2 -I"$DS4" sonda_ds4.c prova_ds4.c -o simulatore`.
- Compila da Windows `gcc -O2 -municode prova_canale.c -o prova_canale.exe` e passa come argomento a `prova_canale.exe` il percorso assoluto Linux del simulatore. La prova verifica il protocollo con dati sintetici e richiede WSL.
- Da `c` esegui `gcc -O2 prova_token.c -o prova_token.exe -lm` e poi `./prova_token.exe` per controllare i calcoli.
- La prova grafica locale `Sonda.exe --prova 9 --modello 0 --foto prova.bmp` salva anche i primi candidati in `prova.bmp.txt`.

Il protocollo è stato verificato tra Windows e WSL con dati sintetici. Su RunPod la prova con DwarfStar dd23541 e Mistral Nano Compact su NVIDIA L40S (CUDA 13.2, sm_89) ha verificato la compilazione, i 262144 token, il contesto da 4096 posizioni, le tre modalità di input, i cutoff A/B e il ritorno alla previsione iniziale dopo aver annullato un token.

Il kit legge i sorgenti e il modello da /workspace e lavora sul disco temporaneo del pod in ~/ds4. Dopo uno stop controlla indirizzo e porta TCP, aggiorna l’alias SSH se necessario e ripeti la preparazione se la cartella temporanea non esiste più.
