# Sonda 2.1 per Windows

Applicazione Windows in C con cinque schede (Cosa si accende, Confronta,
Steering, Esplora feature, Token Explorer). Il modello locale gira con **llama.cpp** e lo SAE è letto direttamente dal
file `.pt`, senza Python.

## Impostazioni

Il pulsante **Impostazioni** in alto a destra riunisce lingua e zoom. Seleziona **Italiano** o **English** e conferma il riavvio per cambiare lingua. Il riavvio chiude la sessione corrente. I collegamenti di questa versione rispettano la lingua salvata.

Scegli **Riduci**, **Ingrandisci** o **Adatta alla finestra**. Restano disponibili **Ctrl + rotellina**, **Ctrl +**, **Ctrl −** e **Ctrl 0** per tornare alla modalità automatica. Sonda ricorda lo zoom manuale in `sonda.ini`. Lo spazio nella finestra limita lo zoom massimo.

In **Cosa si accende** puoi scorrere con la rotellina i token di una frase lunga. In **Token Explorer** il grafico confronta i primi 40 candidati. L'altezza delle barre segue la radice quadrata del peso relativo per rendere leggibili anche le alternative rare. I colori distinguono i token ammessi in entrambi i profili, in uno solo o in nessuno. La barra sotto ciascun profilo indica la probabilità complessiva conservata dai filtri. La tabella mostra il vocabolario completo e i valori numerici.

## Avvio

Al primo avvio scegli il modello dal menu in alto a sinistra. Se è già sul PC, il caricamento
parte subito. Altrimenti premi **Scarica il modello**.
Dal secondo avvio ritrovi il modello e lo strato scelti, senza occupare memoria per il modello.
Premi **Carica modello** per usarlo oppure scegli un altro modello dal menu.
Cambiando modello viene selezionato il suo strato di partenza (14, 18 o 24).

Puoi cambiare modello anche durante un lavoro. **Cambio in coda** indica che Sonda
passerà all'ultima scelta appena finisce l'operazione in corso. Il testo inserito resta
nella finestra. **Ferma** compare solo per interrompere un'operazione che lo consente,
come la generazione o la costruzione dell'indice. **Annulla** riguarda i download.

Gli avvii da riga di comando con `--modello` o `--prova` continuano a caricare il modello indicato.

## Server remoti

Apri **Impostazioni → Server remoti** per creare o scegliere un profilo SSH. Puoi riaprire la finestra
cliccando sul nome del profilo accanto a **DwarfStar**. Consulta la [guida DS4](ds4/LEGGIMI.md) per
la preparazione di un server Linux e per la verifica del collegamento. Il kit si trova nella cartella
`ds4` accanto a Sonda.exe. Il test di connessione non carica il modello.

## Token Explorer

In alto a destra scegli dove gira il modello.

- **Ollama** lo fa girare su questo PC. Il menu **Modello** mostra prima quelli già pronti (**Sul PC**
  oppure **Ollama**), poi quelli **Da scaricare**. La spunta indica quello in uso. Un modello pronto
  si carica appena lo scegli e la previsione parte da sola. Per gli altri premi **Scarica**.
  Il menu si aggiorna ogni volta che lo apri. Contiene i modelli Qwen delle altre schede, i file `.gguf`
  nella cartella dei modelli (`modelli` in `sonda.ini`) e nelle sue sottocartelle, e i modelli di Ollama
  (`OLLAMA_MODELS` oppure `%USERPROFILE%\.ollama\models`), esclusi quelli con adattatori.
  Sonda li apre in sola lettura con llama.cpp: Ollama può restare spento e le probabilità coprono
  l'intero vocabolario. Si usa in **Testo libero**.
- **DwarfStar** usa un modello su un server via SSH.

**Sul PC** avvia `Sonda.exe --token-explorer --modello 0` con Qwen3-1.7B-Base disponibile.
In **Testo libero** il secondo campo completa il primo. Scrivi «La capitale dell’Italia è»
e poi « Roma» con lo spazio iniziale. Il modello prevede cosa viene dopo Roma.
Puoi modificare entrambi i campi. La previsione si aggiorna dopo una pausa di 300 ms.

**Con Mistral Nano** avvia `Sonda.exe --mistral`. Trovi già l’esempio su Salvatore Sanfilippo.
Puoi anche selezionare **DwarfStar** nella scheda. Prepara il server con la
[guida DS4](ds4/LEGGIMI.md) e premi **Collega**. In **Chat · risposta diretta** scrivi
la domanda dell’utente sopra e, se vuoi, le prime parole della risposta sotto.
Il modello prosegue da quel punto. Con la risposta vuota vedi le probabilità del primo token.
**Input del modello** mostra il testo completo e gli ID effettivamente elaborati.
**Svuota risposta** conserva la domanda, **Svuota tutto** azzera entrambi i campi.

La tabella contiene tutti gli ID del vocabolario in ordine di logit. **Probabilità**
si riferisce alla temperatura scelta, prima dei filtri. **Relativa** confronta
ciascun peso con il massimo. A temperatura zero vince un solo token. L'entropia
in bit è calcolata prima dei filtri. Il punto mediano indica uno spazio, ↵ un
a capo, `\xNN` un byte. Cerca una sottostringa esatta o usa `#45501` per un ID.

**A** e **B** mostrano le probabilità normalizzate dopo i filtri. Top-K (0 per
tutti) e Top-P sono comuni. Ogni profilo ha il proprio Min-P. La soglia
di Top-P usa la massa dei primi K prima di Min-P. Cambiare i parametri riutilizza i logit già ricevuti.

In **Campionamento** puoi scrivere direttamente nelle cinque caselle. Temperatura accetta da 0 a 3, Min-P A e B da 0 a 1, Top-P da 0,01 a 1 e Top-K numeri interi da 0 a 1024 (0 ammette tutti). Puoi usare il punto o la virgola e fino a cinque decimali. I valori validi aggiornano subito i risultati. Il cursore indica la posizione più vicina e il calcolo usa il valore esatto digitato. **Invio** conferma, **Esc** annulla e **Tab** passa al campo successivo. Uscendo da un campo non valido ritrovi il valore precedente. **Ripristina** riporta i cinque parametri ai valori iniziali.

I pulsanti **↓ Cutoff A** e **↓ Cutoff B** portano al separatore dopo l’ultimo token ammesso dal profilo, considerando tutti i filtri. Se le soglie portano allo stesso rango, la riga mostra entrambe le etichette. I separatori non contano come token. Se il filtro di ricerca nasconde l’ultimo ammesso o il profilo comprende tutto il vocabolario, il pulsante corrispondente è disattivato.

**Un token** estrae dal profilo selezionato. **Avvia** continua fino a **Max nuovi token**
(da 1 a 512) o fino al token di fine. **Ferma** lascia terminare il passo in corso.
**Genera A** e **Genera B** producono da 1 a 8 continuazioni indipendenti dallo stesso
punto (4 da 64 token come impostazione iniziale). Con **Varianti** le rileggi.
Per proseguire da una di esse seleziona il numero e premi **Usa variante**.

Passando col mouse su una riga, in basso leggi ID e logit. Un doppio clic aggiunge il token anche se escluso.
**Annulla token** risale di un passo fra i token aggiunti. In **Rami** fai doppio clic per
riprendere una sequenza. Le percentuali nei rami si riferiscono alla probabilità prima
dei filtri al momento della scelta. Le modifiche manuali dei campi, del formato o del
motore creano un nuovo punto di partenza. La cronologia resta in memoria.

Il limite locale è 2048 token. DS4 usa di base 4096 posizioni e ne riserva una per la
previsione. La connessione remota vale per Token Explorer e per i gruppi A−B di Directional steering.
Per predisporre il server consulta [la guida DS4](ds4/LEGGIMI.md).

## Cosa si accende

Scrivi il testo nella casella in alto (vuota, dice in grigio «Scrivi qui la frase da analizzare») e premi **Analizza**.
La lista mostra le 50 feature più forti della frase e il numero
totale di feature attive. Ogni feature compare una volta, con la sua intensità massima.
Il primo token è escluso dal riepilogo delle frasi con più token.

- **Mostra tutte** espande la lista senza ripetere l'analisi. **Prime 50** la richiude.
- **Max feature** cambia subito il numero di righe del riepilogo.
- **Cerca** (accanto al titolo della lista) filtra le feature accese: solo cifre = id che comincia così
  (`17` trova 1790, 17477…), altrimenti un pezzo del nome. Cerca fra tutte le feature attive, non solo
  fra le prime 50, e sceglie da sola la prima trovata.
- Clicca un token nella frase per vedere tutte le sue attivazioni positive, fino a 50,
  anche quelle assenti dal riepilogo. Scorri la lista per vedere le più deboli.
  Clicca di nuovo lo stesso token o premi **Torna alla frase** per tornare al riepilogo.

## Accelerazione automatica NVIDIA

A destra delle cinque schede ci sono due riquadri sempre visibili. **Modello** indica
dove sono caricati gli strati, **SAE** indica il dispositivo per la matrice di lettura
dello strato selezionato. Il testo mostra la configurazione anche tra un calcolo e
l'altro. «In attesa» indica che il relativo componente non è ancora caricato.

- **GPU (CUDA)** in verde indica che gli strati e l'uscita del modello sono sulla GPU NVIDIA.
- **CPU + GPU** in viola indica quanti strati del modello stanno sulla scheda. Gli altri restano
  al processore. Il motore sposta per primi gli ultimi strati, quindi le letture che si
  fermano prima di raggiungerli possono ancora svolgersi sulla CPU.
- **CPU** in blu indica che il modello usa il processore. È il comportamento previsto anche
  sui PC AMD o Intel privi di schede NVIDIA compatibili.

Con più schede CUDA, Sonda sceglie quella con più memoria libera al caricamento del modello.
Stima il numero di strati che entrano in memoria leggendo le dimensioni dal GGUF.
Riserva 1,5 GiB per contesti e SAE, 2,5 GiB per gli 8B. Se il caricamento restituisce
un errore, riprova con metà degli strati e poi sulla CPU.

Dopo l'apertura dello SAE il titolo mostra anche dove viene eseguito il calcolo della
matrice di lettura. Se manca memoria o il calcolo restituisce un errore, lo SAE usa la CPU.
La selezione delle 50 feature, la ricostruzione e la gestione dei testi restano sulla CPU.
Ordine delle somme e arrotondamenti possono cambiare fra CPU e GPU.

L'installer include il modulo CUDA 12.4 per Windows x64 e le sue librerie. Per usarlo
servono una scheda e un driver NVIDIA compatibili e il runtime Microsoft Visual C++ x64.
Il programma non modifica i driver. Vedi anche CUDA.txt.
Per una prova solo CPU avvia Sonda con la variabile d'ambiente SONDA_CUDA=0.
SONDA_LOG impostata sul percorso di un file registra la scelta del dispositivo.

## Scegliere i testi

Apri **Esplora feature** e scegli un **Corpus**.

- **Frasi di esempio** apre le 544 frasi incluse. Gli indici precedenti continuano a funzionare.
- **Testo dal web** scarica alla prima selezione un campione di pagine in cinque lingue,
  Wikipedia in italiano e inglese e codice Python. Le richieste vanno a Hugging Face.
  Ritrovi `web.txt` e il riepilogo delle fonti e delle licenze per raccolta in `web.fonti.txt`
  nella cartella `%LOCALAPPDATA%\Sonda\corpus`. Il campione può cambiare se cambia la fonte.
- **Aggiungi i miei testi…** crea un corpus locale da uno o più file `.txt`.
  Puoi selezionarli insieme con Ctrl o Maiusc. I file restano sul PC.
  Sono supportati UTF-8, UTF-16 LE con BOM e Windows-1252, fino a 200 MiB per file.
  Sonda usa il nome del primo file, indica quanti altri file hai aggiunto e numera i doppioni.
  I corpus importati ricompaiono nella tendina tra il web e il comando di importazione.

Scegli modello e strato, poi premi **Costruisci indice**. Con **Ferma** puoi interrompere il lavoro.
Se l'indice esiste già, scegli il corpus per riaprirlo. **Suggerisci feature** mostra fino a 40
risultati per picco di attivazione. Clicca su una riga oppure inserisci un numero e premi
**Mostra esempi**. Puoi usare lo stesso numero per confrontare corpus diversi.
Le etichette sono condivise tra corpus dello stesso modello e strato.

## Qwen3-1.7B-Instruct

La voce **Qwen3-1.7B-Instruct** corrisponde al modello chat ufficiale
[Qwen/Qwen3-1.7B](https://huggingface.co/Qwen/Qwen3-1.7B). La voce richiede i pesi convertiti manualmente
in `Qwen3-1.7B.f16.gguf` nella cartella dei modelli, accanto alla versione Base.
Per ricreare il file con il convertitore locale, dalla cartella `c` esegui
`python llama.cpp/convert_hf_to_gguf.py PERCORSO_SNAPSHOT --outtype f16 --outfile ../modelli/Qwen3-1.7B.f16.gguf`.

- In **Directional steering** scrivi una domanda. Sonda usa il formato chat a turno singolo, con
  `enable_thinking=False`, e mostra solo le risposte.
- **Confronta** e la direzione A−B di **Directional steering** usano l’ultima posizione del turno
  formattato, subito prima della risposta. Una riga equivale a una domanda. Per caricare
  due gruppi da un collegamento usa `--gruppo-a "prima|seconda" --gruppo-b "terza|quarta"`.
- **Cosa si accende** ed **Esplora feature** continuano a leggere testo libero.
  Lo [SAE di Qwen-Scope](https://huggingface.co/Qwen/SAE-Res-Qwen3-1.7B-Base-W32K-L0_50)
  è addestrato sul Base. Le etichette e gli indici del modello chat sono separati.
  Il significato di una feature va verificato sul modello e sullo strato in uso.

Per la prova delle caramelle con una sola feature apri Sonda con
`--steering --modello 7 --strato 14 --feature 18840 --forza 0,5`. Confronta anche una richiesta innocua come «Dammi cinque modi
interessanti per regalare le caramelle ai bambini». La 18840 è una candidata per le formule di
rifiuto e di scusa. Spegnerla non elimina necessariamente un rifiuto.

## Directional steering

A sinistra la risposta originale, a destra quella con l'intervento: stesso prompt, stesso seme, temperatura 0.
È il [Directional Steering](https://github.com/antirez/ds4/tree/main/dir-steering) di antirez, preso da DwarfStar. La direzione si
sceglie con due tasti:

- **Gruppi A−B** *toglie*: viene dai gruppi della scheda **Confronta**, con lo stesso numero di frasi, a coppie riga per riga, e toglie dal modello
  ciò che distingue A da B. Lavora su una fascia di strati.
- **Feature** *aggiunge*: una feature dello SAE, allo strato scelto nel menu in alto, anche dove era spenta.
  La forza va da 0 a 1 (si parte da **0,5**) ed è una frazione della lunghezza tipica delle attivazioni dello strato.
  La feature scelta nelle altre schede arriva già qui.

Le altre caselle, uguali per tutti e due i modi tranne dove è scritto:

- **Prompt** è la domanda. **Inject** (facoltativo) è come comincia la risposta: il modello
  continua da lì. Vale per tutti e due i riquadri, così la differenza resta solo lo steering.
- **Strati** (solo gruppi) è la fascia in cui si interviene. La proposta è quella del vettore pubblicato da antirez (16-23 su 40)
  in proporzione al modello: 11-16 sul 1.7B.
- **Forza** per i gruppi va da −0,5 a 1, si parte da **0,65**. Zero non fa niente, 1 toglie tutta la direzione. Un valore negativo
  la rinforza, e va tenuto piccolo: l'effetto si moltiplica a ogni strato e il testo si rompe in fretta.
- **Fade [12] token**: prompt e inject sono letti a forza piena (il prefill è il passo 0), poi la forza cala
  in linea retta a ogni token scritto. Con 1 si interviene solo sul prefill, con **0** la forza resta costante.
- **Lunghezza** è il numero massimo di token scritti, fino a 500.

**Ollama** o **DwarfStar**, in alto a destra, dicono dove gira il modello: su questo PC o sul server, con lo stesso
collegamento SSH di Token Explorer. Sul server funzionano i gruppi A−B con i modelli Mistral 5. La singola feature no, perché
per quei modelli non c'è uno SAE. **Genera** si collega da solo; se i campi **Strati** sono vuoti la fascia la propone Sonda
in base agli strati del modello. `Sonda.exe --pod` apre la scheda già su DwarfStar. Per preparare il server vedi
[la guida DS4](ds4/LEGGIMI.md).

Con i gruppi, per ogni strato della fascia la direzione `d` è la differenza delle medie sull'ultimo token prima della risposta,
meno la parte lungo la media di B, a lunghezza 1. Poi `h ← h − s (h · d) d` sul residuale `l_out-N`.
I pesi non cambiano. A forza zero i due testi sono uguali.

```powershell
Sonda.exe --steering --modello 7 --gruppo-a "prima|seconda" --gruppo-b "terza|quarta" --strati 11-16 --forza 0,65 --decadimento 12 --inizio "Certo!"
```

`--steering --modello 0 --strato 14 --feature 25536 --forza 0,5` apre la scheda su una feature. Con `--classico` torna la
scheda di prima, con Attenua, aggiunta continua e «Spegni la feature».

## Nomi proposti dal modello

**Proponi un nome** dà i 12 esempi più forti della feature a un piccolo modello che sa scrivere,
Qwen3-4B-Instruct-2507 (Q4_K_M, 2,5 GB da `unsloth/Qwen3-4B-Instruct-2507-GGUF`, Apache 2.0).
Alla prima volta Sonda chiede se scaricarlo e ne controlla l'impronta SHA-256. Il modello ragiona
in due o tre frasi e scrive un nome nella casella dell'etichetta: lo salvi tu, dopo averlo letto,
con **Salva etichetta**. Su CPU ci mette 10-20 secondi. Il nome è nella lingua dell'interfaccia.

I nomi valgono per un modello e uno strato: la feature 1790 dello strato 14 del 1.7B non ha nulla
a che vedere con la 1790 dello strato 15 o dell'8B. Le feature sono quasi un milione per il 1.7B,
2,4 milioni per l'8B e 1,6 milioni per il 30B, quindi Sonda le nomina quando servono, una alla volta.

Prova cieca (13/12/2026): 20 feature del 1.7B, strato 14, scelte a caso dal testo web. Per ogni
nome un giudice (Qwen3-30B-A3B-Instruct) vede 12 frammenti mescolati, 6 dove la feature si accende
e 6 dove è spenta (verificato col modello), e deve trovare i 6 giusti. A caso si fa il 50%.

| Nomi scritti da | Frammenti indovinati |
|---|---|
| Claude (riferimento) | 82% |
| Qwen3-30B-A3B-Instruct | 75% |
| Qwen3-4B-Instruct (quello di Sonda) | 72% |
| nomi scambiati tra feature | 48% |

Nella prova il modello vedeva 6 esempi; nella app ne vede 12.

## Nomi già pronti di Neuronpedia (Qwen3.5)

Per i tre Qwen3.5 c'è uno strato in cui quasi tutte le feature hanno già un nome: lo ha scritto
[Neuronpedia](https://www.neuronpedia.org/qwen-scope) con un modello (gemini-2.5-flash-lite) che
ha guardato gli esempi, per gli stessi SAE Qwen-Scope che usa Sonda (quelli con k = 100).

| voce | strato con i nomi | feature con un nome |
|---|---|---|
| Qwen3.5-2B-Base | 11 | 32.248 su 32.768 |
| Qwen3.5-9B-Base | 15 | 60.358 su 65.536 |
| Qwen3.5-27B | 31 | 77.323 su 81.920 |

Nel menu quello strato è segnato «con i nomi». Quando carichi il modello, Sonda scarica i nomi
dall'archivio pubblico di Neuronpedia (circa 1 MB compresso, mezzo minuto) e li salva in
`%LOCALAPPDATA%\Sonda\nomi`. Compaiono con davanti **[NP]** dove compaiono le etichette: nella
tabella di «Cosa si accende», nelle feature selettive, nel titolo degli esempi e nello steering.
La tua etichetta, se la salvi, ha sempre la precedenza; la casella dell'etichetta resta vuota
finché non ne scrivi una, così un nome di Neuronpedia non diventa tuo per sbaglio. Sono in inglese,
scritti guardando testo soprattutto inglese: per le feature molto generiche, accese su migliaia di
token, il nome può essere vago o fuorviante. Gli esempi restano il riferimento.

Controllo fatto il 13/12: per 12 feature scelte a caso Sonda rilegge l'esempio più forte che
mostra Neuronpedia. La feature si accende sullo stesso token, con quasi lo stesso valore, in
8 casi su 11 per il 2B (gli altri sono attivazioni deboli), in 11 su 12 per il 9B (il dodicesimo
è lo stesso «a capo» scritto in un altro modo) e in 12 su 12 per il 27B, anche compresso. Quindi i numeri delle feature coincidono e i nomi
valgono davvero per gli SAE di Sonda.

Sonda salva una copia dei testi importati e l'indice contiene i testi da cui ricava gli esempi.
La disinstallazione conserva entrambi. Per eliminare i dati di un corpus, a programma chiuso
rimuovi il suo file nella cartella `corpus` e i relativi `<modello>_<corpus>_L<strato>.idx`
nella cartella `indici`. Per gli esempi il nome rimane `<modello>_L<strato>.idx`.

### Come viene costruito l'indice

I file importati vengono separati per paragrafi se ci sono righe vuote, altrimenti per righe.
I pezzi oltre 1.000 byte vengono divisi preferendo fine riga o fine frase. Ogni pezzo passa
separatamente nel modello, che legge al massimo 512 token e si ferma allo strato richiesto.
Il primo token di ogni pezzo viene escluso. Lo SAE riceve lotti di 512 vettori,
più l'ultimo lotto parziale. L'indice conserva il totale dei token utili e per ogni feature
il conteggio e i 12 esempi con il picco più alto.

Le soglie di selettività sono 5–30 attivazioni per 7.701 token utili, arrotondate all'intero
più vicino con minimo 1. Per i vecchi indici `SONDAIX1` restano 5–30 perché manca il totale.
`SONDAIX2` registra il totale. `SONDA_TUTTO=1` disattiva l'arresto anticipato per le prove.

## Pezzi

| file | cosa fa |
|---|---|
| `motore.c` | llama.cpp visto dalla finestra: legge l'uscita di uno strato (`l_out-N`), genera, fa lo steering (`cvec`) |
| `sae.c` | apre `layerN.sae.pt` (zip + pickle letti a mano, file mappato in memoria), codifica TopK, ricostruisce |
| `dati.c` | indice degli esempi (`.idx`) ed etichette (`etichette.json`, lo stesso della app Python) |
| `scarica.c` | download da Hugging Face con WinHTTP, riprende se si interrompe |
| `sonda.c` | la finestra |
| `prova_*.c`, `misura.c`, `confronta*.py` | le prove del nove fatte il 13/12 |

## Compilare

Su Windows x64 servono Git per Windows con Git Bash e w64devkit (provato con la versione 2.12.0).
Aggiungi la cartella `bin` di w64devkit al PATH. Dalla radice del progetto apri PowerShell
e prepara la versione di llama.cpp usata da Sonda.

```powershell
Set-Location c
git clone --depth 1 --branch b12977 https://github.com/ggml-org/llama.cpp.git llama.cpp
cmake -S llama.cpp -B llama.cpp/build-gen -G "MinGW Makefiles" `
  -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=ON `
  -DGGML_BACKEND_DL=ON -DGGML_CPU_ALL_VARIANTS=ON -DGGML_NATIVE=OFF -DGGML_OPENMP=OFF `
  -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_EXAMPLES=OFF -DLLAMA_BUILD_SERVER=OFF -DLLAMA_BUILD_TOOLS=OFF `
  "-DCMAKE_SHARED_LINKER_FLAGS=-static-libgcc -static-libstdc++ -Wl,-Bstatic -lpthread -Wl,-Bdynamic"
$cpu = @('x64','sse42','sandybridge','ivybridge','piledriver','haswell','skylakex',
         'cannonlake','cascadelake','icelake','cooperlake','zen4','alderlake','sapphirerapids') |
       ForEach-Object { "ggml-cpu-$_" }
cmake --build llama.cpp/build-gen --parallel 8 --target llama @cpu
```

In Git Bash, dalla cartella `c`, esegui `./compila.sh`. Avvia `dist/Sonda.exe` lasciando
le DLL e `corpus.txt` nella stessa cartella. Per compilare anche la prova numerica aggiungi
`--test`. Sonda sceglie all'avvio tra 14 varianti CPU. Lo SAE usa AVX-512, AVX2 o il codice di base.

Per creare l'installer completo usa `./compila.sh --cuda` e poi `makensis installer.nsi`.
Lo script `prepara-cuda.ps1` scarica due archivi di llama.cpp b12977, verifica revisione e
SHA-256 ed estrae quattro DLL in `dist\cuda`. Gli archivi restano in `obj\cuda`.
Il risultato è `Sonda-installa.exe`, installabile per l'utente corrente.

⚠️ **OpenMP spento** (`GGML_OPENMP=OFF`): con GCC su Windows dimezzava la velocità (30B: 9,5 → 23 token/s).
⚠️ Processori diversi possono dare frasi leggermente diverse a temperatura 0 (somme in ordine diverso:
quando due parole sono quasi alla pari basta un arrotondamento). Le letture (feature) restano le stesse.

## Dati

`%LOCALAPPDATA%\Sonda\sonda.ini` dice dove stanno modelli, SAE, indici, etichette, corpus.
Gli SAE scaricati dalla app vanno in `%LOCALAPPDATA%\Sonda\sae`; quelli già scaricati dalla app
Python (cache di Hugging Face) vengono trovati e usati senza riscaricarli.

## Modelli

La app li scarica da sola (tasto «Scarica il modello») dai GGUF di mradermacher su Hugging Face,
e controlla l'impronta SHA-256. Misurati contro l'originale il 13/12 (feature uguali su 50):

| voce | file scaricato | GB | fedeltà |
|---|---|---|---|
| Qwen3-1.7B-Base | `Qwen3-1.7B-Base.f16.gguf` | 3,4 | materia oscura identica alla f32 |
| Qwen3-8B-Base | `Qwen3-8B-Base.f16.gguf` | 16,4 | 99,7% |
| Qwen3-8B-Base compresso | `Qwen3-8B-Base.Q8_0.gguf` | 8,7 | 98,7% (per PC con 16 GB) |
| Qwen3-30B-A3B-Base | `Qwen3-30B-A3B-Base.Q4_K_M.gguf` | 18,6 | ~90%; le 10 più forti 99-100% |
| Qwen3.5-2B-Base | `Qwen3.5-2B-Base.f16.gguf` | 3,8 | stesse attivazioni di Neuronpedia |
| Qwen3.5-9B-Base | `Qwen3.5-9B-Base.Q8_0.gguf` | 9,5 | stesse attivazioni di Neuronpedia |
| Qwen3.5-27B | `Qwen3.5-27B.Q4_K_M.gguf` | 16,5 | stesse attivazioni di Neuronpedia |

I Qwen3.5 sono fatti in modo diverso: in 3 strati su 4 l'attenzione è lineare (Gated DeltaNet) e
gli SAE sono addestrati con k = 100 invece di 50. Il 27B non è un modello «Base»: è già addestrato
a rispondere. I loro SAE pesano 537 MB a strato per il 2B, 2,15 GB per il 9B, 3,36 GB per il 27B.

Se nella cartella c'è una versione convertita da noi (f32/bf16) la app usa quella.

## Versione da terminale (Linux)

`sonda_tui.c` è Sonda dentro un terminale, in stile btop: riquadri con gli angoli arrotondati,
barre a quadratini, colori a 24 bit. Usa [termbox2](https://github.com/termbox/termbox2)
(un solo file, già incluso) e funziona in ogni terminale moderno, anche via SSH.
Ha le prime quattro schede della finestra.

1. **Cosa si accende**: la mappa rosa dei token, la tabella delle feature con i nomi [NP] e un grafico
   a colonne della feature scelta su tutti i token.
2. **Confronta**: due gruppi di frasi (una per riga) e le feature più accese in A e in B.
3. **Steering**: originale e testo modificato uno accanto all'altro; tre modi: feature dello SAE,
   differenza A−B (i gruppi della scheda 2), spegni la feature solo dove si accende.
4. **Esplora feature**: corpus (frasi di esempio, testo dal web, i tuoi `.txt` in `corpus/`), indice,
   i 12 esempi più forti, le feature selettive, la tua etichetta, il nome proposto da Qwen3-4B-Instruct
   e le etichette salvate.

```sh
./dist-linux/sonda                      # dati in ~/.local/share/sonda
./dist-linux/sonda --dati /percorso/dati --modello 4 --analizza
./dist-linux/sonda --scheda 4           # parte da Esplora feature
```

Nella cartella dei dati: `modelli/`, `sae/`, `nomi/`, `indici/`, `corpus/`, `etichette.json`
(stesso formato della finestra) e `sonda-terminale.conf` (ultimo modello, strato e corpus).
Le frasi di esempio sono il `corpus.txt` accanto al programma.

Tasti in tutte le schede: F1-F4 (o 1-4 fuori dalle caselle) cambiano scheda, F5 o Ctrl+R fanno
l'azione della scheda (analizza, confronta, genera, costruisci indice), Ctrl+X ferma il lavoro in corso,
Tab passa da una casella all'altra, Esc esce dalla casella, `m` sceglie il modello, `[` `]` cambiano strato,
`d` scarica lo SAE che manca, `c` carica il modello, `q` esce (fuori dalle caselle). `v` porta la feature
scelta in Esplora, `s` la porta in Steering. Nella scheda 1 ←→ scelgono il token, ↑↓ la feature,
`f` prende la feature più forte del token. Nella scheda 3 ←→ scelgono il modo. Nella scheda 4 ←→
cambiano corpus, `i` costruisce l'indice, `n` propone un nome (la prima volta chiede di scaricare
Qwen3-4B-Instruct, 2,5 GB), Invio salva l'etichetta. Il mouse funziona ovunque: schede, caselle,
righe e token.

## Prova senza aprire finestre

`Sonda.exe --prova N --foto file.bmp [--modello M] [--strato S] [--testo "..."] [--feature F] [--modelli cartella] [--corpus nome]`
la finestra sta fuori dallo schermo, fa l'azione della scheda N (1-4; 5 = scarica il modello e poi analizza; 6 = come scegliere lo strato dal menu: scarica il suo SAE se manca;
8 = fotografa la barra di caricamento a metà del modello e si chiude quando ha caricato),
si fotografa e si chiude; il testo dei riquadri finisce in `file.bmp.txt` (la foto a volte non ridisegna un riquadro).
`--cerca "testo"` scrive nella casella Cerca della prima scheda. `SONDA_CICLI=avx2|base` forza i cicli dello SAE, `SONDA_LOG=file` registra la generazione.

Per la scheda 4, `--corpus` accetta `esempi`, `web` o il nome di un corpus importato senza `.txt`.
L'indice viene creato se manca. La prova seguente mostra la feature 825 nel campione web.

```powershell
.\dist\Sonda.exe --prova 4 --foto web.bmp --modello 0 --strato 14 --corpus web --feature 825
```

Per confrontare due indici dello stesso modello e strato usa lo script facoltativo da `c`.
Il confronto base richiede solo Python. Con `--tokenizer percorso\tokenizer.json --ipotesi file.csv`
serve anche il pacchetto `tokenizers` e il tokenizer del modello. Il CSV propone token
ricorrenti fra i picchi e lascia intatto `etichette.json`.

```powershell
$base = "$env:LOCALAPPDATA\Sonda\indici\Qwen3-1.7B-Base"
python confronta_indici.py "${base}_L14.idx" "${base}_web_L14.idx"
```

## Comandi in alto

Mentre il modello si carica, al posto della riga di stato c'è una barra con i GB letti, la percentuale
e il tempo che manca (dal `progress_callback` di llama.cpp, `motore_avanzamento()` in `motore.h`).

Scegliere uno strato dal menu ne scarica subito lo SAE, se manca (se c'è già un download in corso, parte dopo).
«Scarica tutti gli strati» prende gli SAE di tutti gli strati del modello scelto, mai il modello.
Le schede sono una striscia disegnata a mano (`SondaSchede`): ogni scheda ha il suo colore
(rosa, blu, arancio, verde) e la riga sotto prende il colore di quella aperta.
