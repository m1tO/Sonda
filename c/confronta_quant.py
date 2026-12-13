"""Quanto la compressione cambia quello che legge lo SAE?

Confronta i vettori letti da misura.exe sul modello originale (bf16) e su quelli compressi.
Per ogni strato: quanto si sposta il vettore, la materia oscura dello SAE, e quante delle
50 feature accese restano le stesse.

Uso: python confronta_quant.py cartella_sae riferimento.bin altro.bin [altro2.bin ...]
"""
import struct
import sys
from pathlib import Path

import numpy as np
import torch


def leggi(path):
    raw = open(path, "rb").read()
    o = 0
    ns, = struct.unpack_from("i", raw, o); o += 4
    strati = list(struct.unpack_from(f"{ns}i", raw, o)); o += 4 * ns
    d, = struct.unpack_from("i", raw, o); o += 4
    frasi = []
    while o < len(raw):
        n, = struct.unpack_from("i", raw, o); o += 4
        tok = np.frombuffer(raw, np.int32, n, o); o += 4 * n
        per = {}
        for s in strati:
            per[s] = torch.from_numpy(np.frombuffer(raw, np.float32, n * d, o).reshape(n, d).copy()); o += 4 * n * d
        frasi.append((tok, per))
    return strati, frasi


def codifica(sd, h, k=50):
    pre = h @ sd["W_enc"].T + sd["b_enc"]
    v, i = pre.topk(k, dim=-1)
    out = torch.zeros_like(pre)
    out.scatter_(-1, i, v.clamp(min=0))
    return out


sae_dir = Path(sys.argv[1])
strati, rif = leggi(sys.argv[2])
altri = [(Path(p).stem, leggi(p)[1]) for p in sys.argv[3:]]
for s in strati:
    sd = {k: v.float() for k, v in torch.load(sae_dir / f"layer{s}.sae.pt", map_location="cpu", weights_only=True).items()}
    print(f"\n=== strato {s} ===")
    righe = [("originale bf16", rif)] + altri
    base_feat = None
    for nome, fr in righe:
        cos, err_rel, e_num, e_den, stesse, tot = [], [], 0.0, 0.0, 0, 0
        feats = []
        for j, (tok, per) in enumerate(fr):
            h = per[s][1:]                              # primo token escluso
            a = codifica(sd, h)
            ric = a @ sd["W_dec"].T + sd["b_dec"]
            e_num += (h - ric).pow(2).sum().item(); e_den += (h - h.mean(0)).pow(2).sum().item()
            feats.append(a)
            h0 = rif[j][1][s][1:]
            cos.append(torch.nn.functional.cosine_similarity(h, h0, dim=-1))
            err_rel.append((h - h0).norm(dim=-1) / h0.norm(dim=-1))
        if base_feat is None:
            base_feat = feats
        for a, b in zip(feats, base_feat):
            for t in range(len(a)):
                A = set((a[t] > 0).nonzero().flatten().tolist()); B = set((b[t] > 0).nonzero().flatten().tolist())
                stesse += len(A & B); tot += len(B)
        c = torch.cat(cos); e = torch.cat(err_rel)
        print(f"{nome:16} direzione {c.mean():.5f} (peggiore {c.min():.4f})  spostamento {e.mean():6.2%}  "
              f"materia oscura {e_num / e_den:6.1%}  feature uguali all'originale {stesse / tot:6.1%}")
