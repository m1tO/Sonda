#!/bin/sh
# Compila Sonda per QUALSIASI processore x86-64 (Intel o AMD, dal 2008 in poi).
# Esce la cartella dist/: Sonda.exe + le librerie di llama.cpp, una variante per famiglia di processori.
# --cuda aggiunge il backend opzionale per GPU NVIDIA. --test compila la prova numerica.
# Serve w64devkit nel PATH e llama.cpp compilato in llama.cpp/build-gen (vedi LEGGIMI.md).
set -e
cd "$(dirname "$0")"
if [ -d "$HOME/tools/w64devkit/bin" ]; then
    export PATH="$HOME/tools/w64devkit/bin:$PATH"
fi
L=llama.cpp
B=$L/build-gen
FL="-O2 -Wall -Wno-unused-result -Wno-format-truncation -Wno-deprecated-declarations"
mkdir -p obj dist
gcc $FL -O3 -DSUFFISSO=_avx512 -mavx512f -mavx2 -mfma -c sae_kern.c -o obj/k512.o
gcc $FL -O3 -DSUFFISSO=_avx2 -mavx2 -mfma -c sae_kern.c -o obj/k2.o
gcc $FL -O3 -DSUFFISSO=_base -c sae_kern.c -o obj/k0.o
windres sonda.rc -O coff -o obj/sonda_res.o
gcc $FL -fopenmp -municode -mwindows -I$L/include -I$L/ggml/include \
    sonda.c motore.c sae.c dati.c scarica.c corpus.c piattaforma.c nomi.c puff.c obj/k512.o obj/k2.o obj/k0.o obj/sonda_res.o -o dist/Sonda.exe \
    $B/src/libllama.dll.a $B/ggml/src/libggml.dll.a $B/ggml/src/libggml-base.dll.a \
    -lwinhttp -lcomctl32 -lcomdlg32 -lgdi32 -lshell32 -static-libgcc -Wl,-Bstatic -lgomp -lpthread -Wl,-Bdynamic -lm
cp $B/bin/*.dll dist/
cp ../corpus.txt dist/
for opzione in "$@"; do
    case "$opzione" in
        --cuda)
            unset PSModulePath # Windows PowerShell deve usare i propri moduli, anche da Git Bash
            powershell.exe -NoProfile -File ./prepara-cuda.ps1
            ;;
        --test)
            gcc $FL -fopenmp -I$L/include -I$L/ggml/include \
                prova_cuda.c motore.c sae.c piattaforma.c obj/k512.o obj/k2.o obj/k0.o -o dist/prova_cuda.exe \
                $B/src/libllama.dll.a $B/ggml/src/libggml.dll.a $B/ggml/src/libggml-base.dll.a \
                -static-libgcc -Wl,-Bstatic -lgomp -lpthread -Wl,-Bdynamic -lm
            ;;
        *) echo "Opzione sconosciuta: $opzione" >&2; exit 1 ;;
    esac
done
ls -la dist | awk '{print $5, $9}'
