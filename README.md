# Sonda

**Sonda 1.7** è un'applicazione per Windows x64 che permette di esplorare come i modelli Qwen3 elaborano un testo. È scritta in C e usa llama.cpp e gli sparse autoencoder (SAE) di Qwen-Scope. L'analisi avviene sul PC, con la CPU o con una GPU NVIDIA compatibile.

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

## Le altre schede

- **Confronta** mostra quali feature distinguono due gruppi di frasi.
- **Steering** affianca il testo generato dal modello originale a quello generato modificando le attivazioni.
- **Esplora feature** cerca esempi nelle 544 frasi incluse, in un campione dal web o nei file di testo importati sul PC.

## Compilarla

Servono w64devkit e i sorgenti di llama.cpp: i passi sono nella [guida completa](c/LEGGIMI.md#compilare).

## File e download

Il repository contiene i sorgenti della versione Windows, le prove, le frasi di esempio e gli script per compilare il programma e creare l'installer. I modelli, gli SAE e il corpus web vengono scaricati separatamente. Per impostazione predefinita i dati locali sono in `%LOCALAPPDATA%\Sonda`.

Consulta la [guida completa](c/LEGGIMI.md) per i modelli supportati, i requisiti CUDA, la gestione dei dati e le prove da riga di comando.

## Licenza

Sonda è distribuita con licenza [MIT](LICENSE).

Quello che Sonda usa o scarica ha le sue licenze:

- [llama.cpp](https://github.com/ggml-org/llama.cpp): MIT, inclusa nell'installer.
- Modelli [Qwen3](https://huggingface.co/Qwen) e SAE [Qwen-Scope](https://huggingface.co/Qwen/SAE-Res-Qwen3-1.7B-Base-W32K-L0_50): Apache 2.0. I file GGUF vengono da [mradermacher](https://huggingface.co/mradermacher).
- Testo dal web: Wikipedia (CC BY-SA 4.0), FineWeb e FineWeb-2 (ODC-By 1.0), codeparrot (licenze dei singoli file). L'elenco esatto viene salvato accanto al corpus scaricato.
- Le librerie NVIDIA CUDA incluse nell'installer seguono la licenza di NVIDIA.
