param([ValidatePattern('^[a-zA-Z0-9_][a-zA-Z0-9_.-]{0,79}$')][string]$AliasSSH = "sonda-ds4")
$ErrorActionPreference = 'Stop'
$opzioni = @('-o','BatchMode=yes','-o','StrictHostKeyChecking=yes','-o','ClearAllForwardings=yes','-o','ConnectTimeout=12')
$cartella = 'sonda-kit-' + [Guid]::NewGuid().ToString('N')
& ssh.exe @opzioni -T $AliasSSH "mkdir -m 700 $cartella"
if ($LASTEXITCODE) { throw 'Controlla alias, chiave e impronta SSH del Pod.' }
$files = @('sonda.mk','sonda_ds4.c','prepara.sh','modello.py','steering.patch') | ForEach-Object { Join-Path $PSScriptRoot $_ }
& scp.exe @opzioni @files ($AliasSSH + ':' + $cartella + '/')
if ($LASTEXITCODE) { throw 'Copia del kit non riuscita.' }
& ssh.exe @opzioni -T $AliasSSH "bash $cartella/prepara.sh"
if ($LASTEXITCODE) { throw 'Preparazione non riuscita. Leggi il messaggio del Pod.' }
