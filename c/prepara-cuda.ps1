# Moduli Windows x64 della stessa revisione di llama.cpp usata da Sonda.
# Non richiede una GPU, il CUDA Toolkit o Visual Studio sulla macchina di build.
$ErrorActionPreference = 'Stop'
$tag = 'b12977'
$commit = '1579b02545274244eb159d204218d8dfab37baf0'
$sorgenti = Join-Path $PSScriptRoot 'llama.cpp'
if ((git -C $sorgenti rev-parse HEAD) -ne $commit) {
    throw "Revisione llama.cpp diversa da $tag. Aggiornare insieme backend e impronte."
}
$cache = Join-Path $PSScriptRoot 'obj\cuda'
$dest = Join-Path $PSScriptRoot 'dist\cuda'
New-Item -ItemType Directory -Force -Path $cache,$dest | Out-Null
Add-Type -AssemblyName System.IO.Compression.FileSystem

function Import-SondaCudaPackage([string]$Nome, [string]$Sha256, [string[]]$Librerie) {
    $zip = Join-Path $cache $Nome
    if (!(Test-Path -LiteralPath $zip) -or (Get-FileHash -LiteralPath $zip).Hash -ne $Sha256) {
        $parziale = "$zip.part"
        curl.exe --fail --location --retry 3 --output $parziale "https://github.com/ggml-org/llama.cpp/releases/download/$tag/$Nome"
        if ($LASTEXITCODE -or (Get-FileHash -LiteralPath $parziale).Hash -ne $Sha256) {
            throw "Download incompleto o SHA-256 errato per $Nome"
        }
        Move-Item -LiteralPath $parziale -Destination $zip -Force
    }
    $archivio = [IO.Compression.ZipFile]::OpenRead($zip)
    try {
        foreach ($dll in $Librerie) {
            $voce = $archivio.GetEntry($dll)
            if (!$voce) { throw "Manca $dll in $Nome" }
            [IO.Compression.ZipFileExtensions]::ExtractToFile($voce, (Join-Path $dest $dll), $true)
        }
    } finally { $archivio.Dispose() }
}

Import-SondaCudaPackage "llama-$tag-bin-win-cuda-12.4-x64.zip" '0a95aeee1a1289fb88b982f40885d9a404a5d924d127c8f8b75e6242a24a9591' @('ggml-cuda.dll')
Import-SondaCudaPackage 'cudart-llama-bin-win-cuda-12.4-x64.zip' '8c79a9b226de4b3cacfd1f83d24f962d0773be79f1e7b75c6af4ded7e32ae1d6' @('cudart64_12.dll','cublas64_12.dll','cublasLt64_12.dll')
