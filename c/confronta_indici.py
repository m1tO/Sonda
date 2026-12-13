"""Confronta le attivazioni di due corpus dello stesso modello e strato."""
from argparse import ArgumentParser
from collections import Counter
import csv
from pathlib import Path
from struct import unpack


def leggi(percorso, con_esempi=False):
    with percorso.open("rb") as f:
        formato, dimensione, top, testi = unpack("<8siii", f.read(20))
        if formato not in (b"SONDAIX1", b"SONDAIX2"):
            raise ValueError(f"Formato sconosciuto in {percorso}")
        token = unpack("<q", f.read(8))[0] if formato == b"SONDAIX2" else None
        frasi = []
        for _ in range(testi):
            lunghezza, = unpack("<i", f.read(4))
            if con_esempi:
                frasi.append(f.read(lunghezza).decode("utf-8"))
            else:
                f.seek(lunghezza, 1)
        conteggi = unpack(f"<{dimensione}i", f.read(4 * dimensione))
        if percorso.stat().st_size != f.tell() + dimensione * top * 12:
            raise ValueError(f"Indice incompleto in {percorso}")
        posizioni = f.read() if con_esempi else None
    attive = {i for i, n in enumerate(conteggi) if n}
    print(percorso.name, testi, "testi,", token or "?", "token,", len(attive), "feature attive")
    return conteggi, attive, (frasi, posizioni, top, token)


def ipotesi(tokenizer, destinazione, nuove, conteggi, dati):
    """Cerca un token ricorrente fra gli esempi di picco. Nessuna modifica alle etichette."""
    from tokenizers import Tokenizer

    frasi, posizioni, top, token = dati
    t = Tokenizer.from_file(str(tokenizer))
    testi = [r.ids[:512] for r in t.encode_batch(frasi)]
    if sum(max(0, len(r) - 1) for r in testi) != token:
        raise ValueError("Il numero di token non coincide. Controlla indice e tokenizer.")
    righe = []
    for i in nuove:
        campione = []
        for j in range(top):
            v, testo, pos = unpack("<fii", posizioni[(i*top+j)*12:(i*top+j+1)*12])
            if v > 0:
                campione.append((t.decode([testi[testo][pos]]).strip(), testo))
        if len(campione) < 5:
            continue
        nome, n = Counter(s for s, _ in campione).most_common(1)[0]
        documenti = len({d for s, d in campione if s == nome})
        if nome.isalpha() and len(nome) >= 3 and n >= 0.8 * len(campione) and documenti >= 5:
            righe.append((i, nome, n, len(campione), documenti, conteggi[i]))
    with destinazione.open("w", newline="", encoding="utf-8-sig") as f:
        w = csv.writer(f, delimiter=";")
        w.writerow(["Feature", "Token candidato", "Corrispondenze", "Esempi esaminati", "Testi distinti con il token", "Attivazioni totali"])
        w.writerows(sorted(righe, key=lambda x: (-x[4], -x[2], x[0])))
    print("Nuove con un token ricorrente", len(righe))


if __name__ == "__main__":
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("prima", type=Path)
    parser.add_argument("dopo", type=Path)
    parser.add_argument("--tokenizer", type=Path, help="tokenizer.json dello stesso modello")
    parser.add_argument("--ipotesi", type=Path, help="CSV dei token candidati, richiede tokenizers")
    args = parser.parse_args()
    if bool(args.ipotesi) != bool(args.tokenizer):
        parser.error("--ipotesi e --tokenizer vanno indicati insieme")
    a, prima, _ = leggi(args.prima)
    b, dopo, dati = leggi(args.dopo, bool(args.ipotesi))
    if len(a) != len(b):
        parser.error("I due SAE hanno dimensioni diverse")
    nuove = dopo - prima
    print("Mai viste nel primo corpus", len(a) - len(prima))
    print("Nuove nel secondo", len(nuove))
    print("Nuove con almeno 5 attivazioni", sum(b[i] >= 5 for i in nuove))
    print("Comuni", len(prima & dopo))
    print("Solo nel primo", len(prima - dopo))
    print("Mai viste nei due corpus", len(a) - len(prima | dopo))
    if args.ipotesi:
        ipotesi(args.tokenizer, args.ipotesi, nuove, b, dati)
