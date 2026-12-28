#!/usr/bin/env bash
# Da eseguire sul Pod già acceso. Non lancia la chat e non tocca il volume.
set -euo pipefail
export PATH="/usr/local/cuda/bin:$PATH"
kit=$(cd "$(dirname "$0")" && pwd)
app="$HOME/ds4"
pkg=/workspace/dwarfstar/ds4-dd23541-lab2.tar.gz
sha=ec787b7e97b04522d0bda04a72d3e6287afa51857be7c3485891fecffce2bd0d
for strumento in make gcc g++ patch nvcc nvidia-smi; do
    command -v "$strumento" >/dev/null || { echo "Manca $strumento nel template CUDA." >&2; exit 1; }
done
sm=$(nvidia-smi --query-gpu=compute_cap --format=csv,noheader,nounits -i 0 | tr -d '. ')
[[ $sm =~ ^[0-9]{2,3}$ ]] || { echo "GPU non rilevata." >&2; exit 1; }
if pgrep -x 'ds4|ds4-agent|ds4-server|sonda-ds4' >/dev/null; then
    echo "Chiudi prima la sessione DwarfStar attiva." >&2
    exit 1
fi
if [[ ! -e "$app" ]]; then
    echo "$sha  $pkg" | sha256sum -c -
    temp=$(mktemp -d "$HOME/sonda-src.XXXXXX")
    tar xzf "$pkg" -C "$temp"
    printf '%s\n' "$sha" > "$temp/.lab-source"
    mv -T "$temp" "$app"
fi
cd "$app"
if [[ ! -f .lab-source || $(<.lab-source) != "$sha" ]]; then
    [[ $(git rev-parse HEAD 2>/dev/null || true) == dd23541a2df726dae82fbba1cbb4fb233a6e5f02 ]] ||
        { echo "Sorgenti diversi da DwarfStar dd23541. Cartella lasciata intatta." >&2; exit 1; }
fi
if [[ ! -r ds4flash.gguf ]]; then
    if [[ -L ds4flash.gguf || -e ds4flash.gguf ]]; then
        echo "Controlla il collegamento ds4flash.gguf." >&2; exit 1
    fi
    mkdir -p gguf
    python3 "$kit/modello.py" "$app/gguf"
    ln -s "$app/gguf/NemoChonk-Nano-95B-A7B-Preview-Q8_0-Q2_K.gguf" ds4flash.gguf
fi
# Steering per Mistral 5: piccola aggiunta al motore, applicata una volta sola (originali in ds4.c.orig e ds4.h.orig).
if ! grep -q ds4_session_sonda_strength ds4.h; then
    tr -d '\r' < "$kit/steering.patch" > "$kit/steering.lf"
    patch -p1 --dry-run --silent < "$kit/steering.lf" ||
        { echo "La patch dello steering non si applica a questi sorgenti. Cartella lasciata intatta." >&2; exit 1; }
    patch -p1 --backup < "$kit/steering.lf"
fi
install -m 644 "$kit/sonda_ds4.c" "$kit/sonda.mk" .
make -j6 -f Makefile -f sonda.mk sonda-ds4 CUDA_ARCH="sm_$sm"
./sonda-ds4 --help
echo "Compilazione completata per sm_$sm. Ora puoi premere Collega in Sonda."
