# Sonda

**Sonda 1.7** è un'applicazione per Windows x64 che permette di esplorare come i modelli Qwen3 elaborano un testo. È scritta in C e usa llama.cpp e gli sparse autoencoder (SAE) di Qwen-Scope. L'analisi avviene sul PC, con la CPU o con una GPU NVIDIA compatibile.

## Una prima prova

1. [Compila Sonda](c/LEGGIMI.md#compilare) e avvia `c\dist\Sonda.exe`.
2. Scegli Qwen3-1.7B-Base. Se manca, premi **Scarica il modello**. Seleziona lo strato 14 e scarica il relativo SAE se necessario.
3. In **Cosa si accende**, scrivi «Oggi al mercato il tonno rosso costava 38 euro al chilo, una follia.» e premi **Analizza**. Il riepilogo mostra le prime 50 feature per intensità. **Mostra tutte** espande l'elenco.
4. Clicca su `so` di `rosso` per vedere le attivazioni di quel pezzo di parola. Cerca la feature 29746 e prova a sostituire «tonno rosso» con «peperone rosso» o «peperone verde».

Gli esempi aiutano a formulare ipotesi sul significato delle feature. I numeri delle feature valgono per la combinazione di modello, strato e SAE scelta.

## Le altre schede

- **Confronta** mostra quali feature distinguono due gruppi di frasi.
- **Steering** affianca il testo generato dal modello originale a quello generato modificando le attivazioni.
- **Esplora feature** cerca esempi nelle 544 frasi incluse, in un campione dal web o nei file di testo importati sul PC.

## File e download

Il repository contiene i sorgenti della versione Windows, le prove, le frasi di esempio e gli script per compilare il programma e creare l'installer. I modelli, gli SAE e il corpus web vengono scaricati separatamente. Per impostazione predefinita i dati locali sono in `%LOCALAPPDATA%\Sonda`.

Consulta la [guida completa](c/LEGGIMI.md) per i modelli supportati, i requisiti CUDA, la gestione dei dati e le prove da riga di comando.
