#!/bin/sh
# Compila Sonda per Linux x86-64 (qualsiasi processore Intel o AMD, come su Windows).
# Esce la cartella dist-linux/: i programmi + le librerie di llama.cpp, una variante per famiglia
# di processori (caricata all'avvio). Le librerie si cercano accanto al programma (rpath $ORIGIN).
#
# Serve llama.cpp v1.1.1 (b12977) compilato con le librerie condivise, per esempio:
#   cmake -S llama.cpp -B llama.cpp/build-linux -DCMAKE_BUILD_TYPE=Release -DBUILD_SHARED_LIBS=ON \
#     -DGGML_BACKEND_DL=ON -DGGML_CPU_ALL_VARIANTS=ON -DGGML_NATIVE=OFF -DLLAMA_CURL=OFF \
#     -DLLAMA_BUILD_TESTS=OFF -DLLAMA_BUILD_EXAMPLES=OFF -DLLAMA_BUILD_SERVER=OFF -DLLAMA_BUILD_TOOLS=OFF \
#     -DCMAKE_INSTALL_RPATH='$ORIGIN' -DCMAKE_BUILD_WITH_INSTALL_RPATH=ON
#   cmake --build llama.cpp/build-linux -j
# Pacchetti (Debian/Ubuntu): build-essential cmake pkg-config libcurl4-openssl-dev libgtk-4-dev
#
# Variabili: LLAMA_SRC (sorgenti, default llama.cpp), LLAMA_BUILD (default $LLAMA_SRC/build-linux),
#            OUT (default dist-linux).
set -e
cd "$(dirname "$0")"
L=${LLAMA_SRC:-llama.cpp}
B=${LLAMA_BUILD:-$L/build-linux}
OUT=${OUT:-dist-linux}
O=${OBJ:-obj-linux}
FL="-O2 -Wall -Wno-unused-result -Wno-format-truncation -Wno-deprecated-declarations -D_GNU_SOURCE"
mkdir -p "$O" "$OUT"

# lo SAE in tre versioni, scelte all'avvio come su Windows
gcc $FL -O3 -DSUFFISSO=_avx512 -mavx512f -mavx2 -mfma -c sae_kern.c -o "$O/k512.o"
gcc $FL -O3 -DSUFFISSO=_avx2 -mavx2 -mfma -c sae_kern.c -o "$O/k2.o"
gcc $FL -O3 -DSUFFISSO=_base -c sae_kern.c -o "$O/k0.o"

MOTORE="motore.c sae.c dati.c scarica.c corpus.c piattaforma.c nomi.c puff.c $O/k512.o $O/k2.o $O/k0.o"
INC="-I$L/include -I$L/ggml/include"
LIBS="-L$B/bin -lllama -lggml -lggml-base -lcurl -fopenmp -lm -ldl -Wl,-rpath,\$ORIGIN"

# le prove del motore (le stesse fatte su Windows)
for p in prova_strato prova_sae prova_steering prova_cuda; do
    gcc $FL -fopenmp $INC $p.c $MOTORE -o "$OUT/$p" $LIBS
done

# la finestra (GTK 4), quando c'e'
if [ -f sonda_gtk.c ]; then
    gcc $FL -fopenmp $INC $(pkg-config --cflags gtk4) sonda_gtk.c $MOTORE -o "$OUT/sonda" $LIBS $(pkg-config --libs gtk4)
fi

cp -P "$B"/bin/*.so* "$OUT"/
cp ../corpus.txt "$OUT"/
ls -la "$OUT" | awk '{print $5, $9}'
