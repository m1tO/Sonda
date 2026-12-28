// I modelli che Sonda conosce: file GGUF, SAE Qwen-Scope, da dove scaricarli, nomi di Neuronpedia.
// Condiviso dalla finestra di Windows (sonda.c) e dalla versione da terminale (sonda_tui.c).
#pragma once
#include <stdint.h>

typedef struct {
    const char *nome;
    const char *gguf[4];      // file cercati nella cartella modelli, in ordine
    const char *repo;         // SAE su Hugging Face
    int strati, k, strato_base;
    double gb_strato;
    const char *pref;         // prefisso delle etichette ("" = formato della app Python)
    const char *dl_url;       // da dove scaricarlo (NULL = solo se c'e' gia')
    const char *dl_file;
    uint64_t dl_byte;
    const char *dl_sha;       // impronta SHA-256 pubblicata, per controllare il file scaricato
    // nomi gia' scritti da Neuronpedia (solo per uno strato): modello e SAE come li chiama Neuronpedia
    const char *np_modello, *np_sae;
    int np_strato;
    int chat_qwen3;  // formato delle risposte dirette per Qwen3 post-addestrato
} Voce;

#define MRAD "https://huggingface.co/mradermacher/"
static const Voce CAT[] = {
    {"Qwen3-1.7B-Base", {"Qwen3-1.7B-Base-f32.gguf", "Qwen3-1.7B-Base.f16.gguf"},
     "Qwen/SAE-Res-Qwen3-1.7B-Base-W32K-L0_50", 28, 50, 14, 0.537, "",
     MRAD "Qwen3-1.7B-Base-GGUF/resolve/main/Qwen3-1.7B-Base.f16.gguf", "Qwen3-1.7B-Base.f16.gguf", 3447349376ull,
     "5ada5af2a560bc048fab183284b3bd515cca90477d3c380d62968e740415669e"},
    {"Qwen3-8B-Base", {"Qwen3-8B-Base-bf16.gguf", "Qwen3-8B-Base.f16.gguf"},
     "Qwen/SAE-Res-Qwen3-8B-Base-W64K-L0_50", 36, 50, 18, 2.15, "Qwen3-8B-Base/",
     MRAD "Qwen3-8B-Base-GGUF/resolve/main/Qwen3-8B-Base.f16.gguf", "Qwen3-8B-Base.f16.gguf", 16388044032ull,
     "a873e7193654953a475d8a42cf85441ce8040246b3d9cf1c5932e1e18412346f"},
    // per i PC con 16 GB di RAM: meta' peso, quasi la stessa lettura (misurato il 13/12)
    {"Qwen3-8B-Base compresso", {"Qwen3-8B-Base.Q8_0.gguf"},
     "Qwen/SAE-Res-Qwen3-8B-Base-W64K-L0_50", 36, 50, 18, 2.15, "Qwen3-8B-Base/",
     MRAD "Qwen3-8B-Base-GGUF/resolve/main/Qwen3-8B-Base.Q8_0.gguf", "Qwen3-8B-Base.Q8_0.gguf", 8709518592ull,
     "2b28cadaea98be2506e289e786b531bc0d7a8acf6026bab67eca78a5da2e8456"},
    // compresso: le 10 feature piu' forti di ogni token restano le stesse nel 99-100% dei casi (misurato il 13/12)
    {"Qwen3-30B-A3B-Base", {"Qwen3-30B-A3B-Base-Q4_K_M.gguf", "Qwen3-30B-A3B-Base.Q4_K_M.gguf", "Qwen3-30B-A3B-Base-Q5_K_M.gguf"},
     "Qwen/SAE-Res-Qwen3-30B-A3B-Base-W32K-L0_50", 48, 50, 24, 0.537, "Qwen3-30B-A3B-Base/",
     MRAD "Qwen3-30B-A3B-Base-GGUF/resolve/main/Qwen3-30B-A3B-Base.Q4_K_M.gguf", "Qwen3-30B-A3B-Base.Q4_K_M.gguf", 18556686336ull,
     "9f993bc986dfe1fc93e7064fd4b6aba4dd45a57a0f881a9b3b28e254ca150228"},
    // Qwen3.5: 3 strati su 4 hanno l'attenzione lineare. SAE con k = 100; per uno strato
    // Neuronpedia ha gia' dato un nome a quasi tutte le feature.
    {"Qwen3.5-2B-Base", {"Qwen3.5-2B-Base.f16.gguf"},
     "Qwen/SAE-Res-Qwen3.5-2B-Base-W32K-L0_100", 24, 100, 11, 0.537, "Qwen3.5-2B-Base/",
     MRAD "Qwen3.5-2B-Base-GGUF/resolve/main/Qwen3.5-2B-Base.f16.gguf", "Qwen3.5-2B-Base.f16.gguf", 3775709312ull,
     "38ad628a6bce73b4848b2ce9e247ef7d16d635e0ebc9cf5be9b03293e1e794cd",
     "qwen3.5-2b-pt", "11-qwenscope-res-32k", 11},
    {"Qwen3.5-9B-Base", {"Qwen3.5-9B-Base.Q8_0.gguf"},
     "Qwen/SAE-Res-Qwen3.5-9B-Base-W64K-L0_100", 32, 100, 15, 2.15, "Qwen3.5-9B-Base/",
     MRAD "Qwen3.5-9B-Base-GGUF/resolve/main/Qwen3.5-9B-Base.Q8_0.gguf", "Qwen3.5-9B-Base.Q8_0.gguf", 9527501888ull,
     "ab09888213f2c7fc9fac39cb4ed35a220c38a3eb8d4519d5ffb0ffbff478d697",
     "qwen3.5-9b-pt", "15-qwenscope-res-64k", 15},
    // non e' un modello "Base": e' gia' addestrato a rispondere
    {"Qwen3.5-27B", {"Qwen3.5-27B.Q4_K_M.gguf"},
     "Qwen/SAE-Res-Qwen3.5-27B-W80K-L0_100", 64, 100, 31, 3.36, "Qwen3.5-27B/",
     MRAD "Qwen3.5-27B-GGUF/resolve/main/Qwen3.5-27B.Q4_K_M.gguf", "Qwen3.5-27B.Q4_K_M.gguf", 16540272320ull,
     "7d206d0d8002c6ebf2233f3ae0b143539483e5cdbf4ed4f7198d6bbf6a1e0316",
     "qwen3.5-27b", "31-qwenscope-res-80k", 31},
    // Checkpoint Qwen/Qwen3-1.7B (chat). Dizionario SAE del Base, etichette e indici separati.
    {"Qwen3-1.7B-Instruct", {"Qwen3-1.7B.f16.gguf"},
     "Qwen/SAE-Res-Qwen3-1.7B-Base-W32K-L0_50", 28, 50, 14, 0.537, "Qwen3-1.7B-Instruct/",
     .chat_qwen3 = 1},
};
#define N_CAT ((int)(sizeof CAT / sizeof CAT[0]))
