# Sonda

*[English](#english) · [Italiano](#italiano)*

## English

**Sonda** is a Windows x64 app for looking inside Qwen3 and Qwen3.5 language models. Type a sentence and see which
features of a sparse autoencoder (SAE) light up on each token; compare two groups of sentences; steer the
model by adding a feature's direction while it writes, or switch a feature off exactly where it fires; browse the strongest examples of any feature on a
built-in corpus, a sample of web text, or your own text files. A small local model (Qwen3-4B-Instruct) can suggest a
name for a feature from its examples; for one layer of each Qwen3.5 model, the names already written by
[Neuronpedia](https://www.neuronpedia.org/qwen-scope) are downloaded and shown, marked [NP]. It is written in C on top of llama.cpp and
uses the [Qwen-Scope](https://huggingface.co/Qwen) SAEs. Everything runs locally, on the CPU or on a
compatible NVIDIA GPU, unless you select DwarfStar for Token Explorer or Directional steering. The interface is in English or Italian (it follows the Windows
language; *Settings* at the top right switches it and sets the zoom).

**[Download Sonda-installa.exe](https://github.com/m1tO/Sonda/releases/latest/download/Sonda-installa.exe)**
(Windows 10/11 x64, about 770 MB because the NVIDIA libraries are included). It installs for the current
user, no admin rights needed, and runs on any Intel or AMD x86-64 processor. SmartScreen may warn that the
program is not signed: «More info» → «Run anyway».

Models and SAEs are downloaded from inside the app when you pick them: Qwen3-1.7B is 3.4 GB, each layer of
its SAE 537 MB. Plan for about 8 GB of RAM for the 1.7B, 16 GB for the compressed 8B, 32 GB for the 8B and
the 30B-A3B.

**A first try:** pick Qwen3-1.7B-Base and layer 14, press *Load model*, type a sentence in *What lights up*
and press *Analyze*. Click a token to see everything that fires on it. Then in *Steering* try feature 1790
with the prompt «Today at the fish market I saw». Feature numbers only mean something for one model, layer
and SAE: feature 1790 of layer 14 has nothing to do with feature 1790 of layer 15.

### Remote servers

Open **Settings → Remote servers**. Choose **New**, enter a profile name and an SSH host or alias.
Set the port, user and private key path if OpenSSH defaults do not apply. The Linux server needs the
[sonda-ds4 helper](c/ds4/LEGGIMI.md) and a compatible GGUF model. Set the directory and model paths,
then choose **Test connection**. Verify the host fingerprint before accepting it. **Save and use** selects
the profile in both tools. Choose **DwarfStar** in Token Explorer or in Directional steering with paired
prompts. The latter requires a patched Mistral 5 server on a single GPU and has been tested with a simulator.

Up to 16 profiles are stored in `%LOCALAPPDATA%\Sonda\server-ssh.ini`. Only the key path is stored.
Use ssh-agent for encrypted keys. Remote inference sends your prompts and any comparison groups to the selected server.

### Token Explorer

Version 2.1 includes Token Explorer and Directional steering in the Windows installer.

Write a text and see the probability of every possible next token, over the whole vocabulary. Two sampling
profiles, A and B, share the same temperature. Each has its own Min-P. The coloured **Cutoff A** and
**Cutoff B** lines show where each one stops. Type the values or use the sliders, pick a token by hand, undo it,
or generate up to 8 continuations per profile and compare them. The model runs in one of two places:

- **Ollama**: on this PC. One menu lists the models you already have (Sonda's Qwen models, any GGUF in the
  models folder, everything pulled with Ollama) and then the ones you can download. Sonda opens the files
  directly with llama.cpp, so Ollama does not need to be running.
- **DwarfStar**: a model on your own Linux GPU server, over SSH ([guide](c/ds4/LEGGIMI.md), in Italian).
  Tested with Mistral Nano on an L40S.

There is also a Linux terminal app in the style of btop (`c/sonda_tui.c`, built by
`c/compila_linux.sh`) with the four SAE tabs, mouse and keyboard.
More on how it works and what it shows, in Italian: [Sonda, un giocattolo per curiosare dentro un LLM](https://mithole.com/blog/sonda-un-giocattolo-per-curiosare-dentro-un-llm).
MIT license; see [Licenza](#licenza) for the licenses of the models, SAEs and data it downloads.

## Italiano

**Sonda 2.1** è un'applicazione per Windows x64 che permette di esplorare come i modelli Qwen3 e Qwen3.5 elaborano un testo. L'interfaccia è in italiano o in inglese: segue la lingua di Windows e si cambia da **Impostazioni**, in alto a destra, dove trovi anche lo zoom. È scritta in C e usa llama.cpp e gli sparse autoencoder (SAE) di Qwen-Scope. L'analisi avviene sul PC, con la CPU o con una GPU NVIDIA compatibile. Token Explorer e Directional steering possono usare un modello sul tuo server Linux via SSH.

Come funziona e cosa ci ho trovato: [Sonda, un giocattolo per curiosare dentro un LLM](https://mithole.com/blog/sonda-un-giocattolo-per-curiosare-dentro-un-llm), sul mio blog.

## Scaricala

**[Sonda-installa.exe](https://github.com/m1tO/Sonda/releases/latest/download/Sonda-installa.exe)** (Windows 10/11 x64, circa 770 MB per le librerie NVIDIA incluse) dalla pagina [Releases](https://github.com/m1tO/Sonda/releases). Si installa per il solo utente, senza permessi di amministratore. Funziona su qualsiasi processore Intel o AMD x86-64; se c'è una scheda NVIDIA compatibile la usa da sola.

Windows SmartScreen può avvisare che il programma non è firmato: «Ulteriori informazioni» → «Esegui comunque».

Modelli e SAE si scaricano dalla app quando li scegli: il Qwen3-1.7B pesa 3,4 GB, ogni strato del suo SAE 537 MB. Servono circa 8 GB di RAM per il 1.7B, 16 GB per l'8B compresso, 32 GB per l'8B e il 30B.

## Una prima prova

1. Avvia Sonda dal menu Start o dal Desktop.
2. Scegli Qwen3-1.7B-Base. Se manca, premi **Scarica il modello**. Seleziona lo strato 14 e scarica il relativo SAE se necessario.
3. In **Cosa si accende**, scrivi «Oggi al mercato il tonno rosso costava 38 euro al chilo, una follia.» e premi **Analizza**. Il riepilogo mostra le prime 50 feature per intensità. **Mostra tutte** espande l'elenco.
4. Clicca su `so` di `rosso` per vedere le attivazioni di quel pezzo di parola. Cerca la feature 29746 e prova a sostituire «tonno rosso» con «peperone rosso» o «peperone verde».

Gli esempi aiutano a formulare ipotesi sul significato delle feature. I numeri delle feature valgono per la combinazione di modello, strato e SAE scelta.

## Server remoti

Apri **Impostazioni → Server remoti** e premi **Nuovo**. Inserisci un nome e un host o alias SSH.
Puoi lasciare vuoti porta, utente e chiave per usare le impostazioni di OpenSSH.
Sul server Linux servono [sonda-ds4 e un modello GGUF compatibile](c/ds4/LEGGIMI.md).
Indica cartella e modello, premi **Prova connessione** e verifica l’impronta al primo accesso.
Con **Salva e usa** selezioni il profilo per entrambe le schede. Scegli poi **DwarfStar**.

Sonda conserva fino a 16 profili sul PC in `%LOCALAPPDATA%\Sonda\server-ssh.ini`. Della chiave salva
solo il percorso. Per chiavi con passphrase usa ssh-agent. Con DwarfStar invii al server il prompt e gli eventuali gruppi di confronto.
Lo steering remoto richiede Mistral 5 con la patch su una GPU singola. La verifica del protocollo è stata eseguita sul simulatore.

## Token Explorer

Dalla versione 2.1 trovi Token Explorer e Directional steering anche nell’installer.

Scrivi un testo e vedi la probabilità di ogni possibile token successivo, su tutto il vocabolario. I due profili di campionamento A e B condividono la temperatura e hanno ciascuno il proprio Min-P. Le righe colorate **Cutoff A** e **Cutoff B** mostrano dove si ferma ognuno. I valori si scrivono a mano o si regolano coi cursori. Puoi scegliere tu un token, annullarlo, oppure generare fino a 8 continuazioni per profilo e confrontarle.

In alto scegli dove gira il modello:

- **Ollama**: su questo PC. Un solo menu mostra prima i modelli che hai già (i Qwen di Sonda, i GGUF nella cartella dei modelli e quelli scaricati con Ollama) e poi quelli da scaricare. Sonda apre i file direttamente con llama.cpp, quindi Ollama può restare spento.
- **DwarfStar**: un modello su un tuo server Linux con GPU, via SSH ([guida](c/ds4/LEGGIMI.md)). Provato con Mistral Nano su una L40S.

## Le altre schede

- **Confronta** mostra quali feature distinguono due gruppi di frasi.
- **Directional steering** confronta due risposte. Con gruppi A−B della stessa lunghezza puoi attenuare una direzione su più strati. In locale puoi anche aggiungere una feature SAE. La modalità precedente resta disponibile con `--classico`.
- **Esplora feature** cerca esempi nelle 544 frasi incluse, in un campione dal web o nei file di testo importati sul PC.
  **Proponi un nome** fa leggere gli esempi a un piccolo modello locale (Qwen3-4B-Instruct, 2,5 GB) che propone un nome per la feature: lo controlli e lo salvi tu.
- **Qwen3.5 (2B, 9B, 27B)**: per uno strato di ciascuno ci sono già i nomi di quasi tutte le feature, scritti da [Neuronpedia](https://www.neuronpedia.org/qwen-scope). Sonda li scarica e li mostra con davanti **[NP]**; nel menu quello strato è segnato «con i nomi».

## Compilarla

Servono w64devkit e i sorgenti di llama.cpp: i passi sono nella [guida completa](c/LEGGIMI.md#compilare).

## File e download

Il repository contiene i sorgenti della versione Windows, le prove, le frasi di esempio e gli script per compilare il programma e creare l'installer. I modelli, gli SAE e il corpus web vengono scaricati separatamente. Per impostazione predefinita i dati locali sono in `%LOCALAPPDATA%\Sonda`.

Consulta la [guida completa](c/LEGGIMI.md) per i modelli supportati, i requisiti CUDA, la gestione dei dati e le prove da riga di comando.

## Licenza

Sonda è distribuita con licenza [MIT](LICENSE).

Quello che Sonda usa o scarica ha le sue licenze:

- [llama.cpp](https://github.com/ggml-org/llama.cpp): MIT, inclusa nell'installer.
- [DwarfStar](https://github.com/antirez/ds4) di antirez (The ds4.c authors): MIT. Il Directional steering ne riprende il metodo, `c/ds4/steering.patch` contiene parti del suo codice. La licenza completa è in [LICENSE-ds4.txt](c/ds4/LICENSE-ds4.txt), inclusa nell'installer.
- [termbox2](https://github.com/termbox/termbox2) (versione da terminale): MIT.
- `puff.c` di Mark Adler (decompressione gzip, dalla distribuzione di [zlib](https://github.com/madler/zlib)): licenza zlib.
- Modelli [Qwen3 e Qwen3.5](https://huggingface.co/Qwen) e SAE [Qwen-Scope](https://huggingface.co/Qwen/SAE-Res-Qwen3-1.7B-Base-W32K-L0_50): Apache 2.0. I file GGUF vengono da [mradermacher](https://huggingface.co/mradermacher); quello del modello che propone i nomi (Qwen3-4B-Instruct-2507, Apache 2.0) da [unsloth](https://huggingface.co/unsloth/Qwen3-4B-Instruct-2507-GGUF).
- Testo dal web: Wikipedia (CC BY-SA 4.0), FineWeb e FineWeb-2 (ODC-By 1.0), codeparrot (licenze dei singoli file). L'elenco esatto viene salvato accanto al corpus scaricato.
- Nomi delle feature dei Qwen3.5: scaricati quando servono dall'archivio pubblico di [Neuronpedia](https://www.neuronpedia.org) (scritti da un modello), non inclusi nell'installer.
- Le librerie NVIDIA CUDA incluse nell'installer seguono la licenza di NVIDIA.
