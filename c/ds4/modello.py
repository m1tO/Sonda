#!/usr/bin/env python3
"""Copia verificata dal Global Volume. Usa un solo file locale, riprende dopo interruzioni."""
import hashlib,os,shutil,sys,time
from pathlib import Path
src=Path('/workspace/models/mistral/NemoChonk-Nano-95B-A7B-Preview-Q8_0-Q2_K.gguf')
dst=Path(sys.argv[1])/src.name
part=dst.with_suffix('.gguf.part')
expected='24db6b0a66070b27be69cdd73a6a8604e86de53a7bc2af3f26129d45223ba2b2'
size=39535805824
chunk=8<<20
def check(msg):
    raise SystemExit('AI Lab / '+msg)
dst.parent.mkdir(parents=True,exist_ok=True)
if dst.exists():
    if dst.stat().st_size!=size:check('Il file locale ha una dimensione imprevista. Lo lascio intatto.')
    print('Verifica del modello locale...',flush=True)
    with dst.open('rb') as f:
        if hashlib.file_digest(f,'sha256').hexdigest()!=expected:check('SHA-256 locale errato. File lasciato intatto.')
    print('Mistral Nano locale verificato.')
    sys.exit(0)
if not src.is_file() or src.stat().st_size!=size:check('Modello assente o incompleto su ai-lab.')
if part.is_symlink():check('File temporaneo non valido.')
n=part.stat().st_size if part.exists() else 0
if n>size:check('File parziale troppo grande.')
if shutil.disk_usage(dst.parent).free<size-n+1024**3:check('Spazio insufficiente. Serve un Container disk da almeno 50 GB.')
digest=hashlib.sha256()
if n:
    print('Riprendo la copia dal file parziale.',flush=True)
    with part.open('rb') as f:
        for buf in iter(lambda:f.read(chunk),b''):digest.update(buf)
prev=0
with src.open('rb') as remote,part.open('ab') as local:
    remote.seek(n)
    while n<size:
        buf=remote.read(min(chunk,size-n))
        if not buf:check('Copia interrotta. Rilancia lo script.')
        local.write(buf)
        digest.update(buf)
        n+=len(buf)
        if time.monotonic()-prev>3 or n==size:
            print(f'Mistral Nano   {n/size:5.1%}   {n/2**30:.2f} / {size/2**30:.2f} GiB',flush=True)
            prev=time.monotonic()
    local.flush()
    os.fsync(local.fileno())
if digest.hexdigest()!=expected:
    part.rename(part.with_name(part.name+'.errore-'+str(time.time_ns())))
    check('SHA-256 errato. Copia isolata, verifica il volume prima di riprovare.')
part.rename(dst)
print('Mistral Nano verificato con SHA-256.',flush=True)
