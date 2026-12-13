"""Prova del nove: il vettore letto da llama.cpp (C) e' lo stesso che legge PyTorch?

Uso: python confronta.py file.bin strato "frase" [modello_hf]
"""
import struct
import sys

import numpy as np
import torch
from transformers import AutoModelForCausalLM, AutoTokenizer

path, layer, text = sys.argv[1], int(sys.argv[2]), sys.argv[3]
model_id = sys.argv[4] if len(sys.argv) > 4 else "Qwen/Qwen3-1.7B-Base"
dtype = torch.float32 if "1.7B" in model_id else torch.bfloat16

raw = open(path, "rb").read()
n, d = struct.unpack("ii", raw[:8])
ids_c = np.frombuffer(raw, np.int32, n, 8)
h_c = torch.from_numpy(np.frombuffer(raw, np.float32, n * d, 8 + 4 * n).reshape(n, d).copy())

tok = AutoTokenizer.from_pretrained(model_id)
model = AutoModelForCausalLM.from_pretrained(model_id, dtype=dtype).eval()
ids_py = tok(text, return_tensors="pt")["input_ids"]
print("token uguali:", ids_py[0].tolist() == ids_c.tolist())

cap = {}
model.model.layers[layer].register_forward_hook(lambda m, i, o: cap.__setitem__("h", (o[0] if isinstance(o, tuple) else o)))
with torch.no_grad():
    model(ids_py)
h_py = cap["h"][0].float()

pieces = [tok.decode([i]) for i in ids_c]
print(f"\n{'token':>10} {'lunghezza C':>12} {'lunghezza Py':>13} {'differenza max':>15} {'stessa direzione':>17}")
for i in range(n):
    a, b = h_c[i], h_py[i]
    cos = torch.nn.functional.cosine_similarity(a, b, dim=0).item()
    print(f"{pieces[i]!r:>10} {a.norm():12.2f} {b.norm():13.2f} {(a - b).abs().max():15.6f} {cos:17.7f}")
