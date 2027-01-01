# Preparación local. Conserva la configuración privada fuera de Git.
param([string]$PK9)
$ErrorActionPreference = 'Stop'
$gameRoot = Split-Path -Parent $PSScriptRoot
$target = Join-Path $gameRoot 'Config\DefaultOnline.ini'
if (Test-Path -LiteralPath $target -PathType Leaf) {
    $source = $target
} else {
    if (!$PK9) { $PK9 = Join-Path (Split-Path -Parent $gameRoot) 'PuchiKart-Online-PK9-Windows' }
    $paths = @(
        (Join-Path $PK9 'PuchiKart\Config\DefaultOnline.ini'),
        (Join-Path $PK9 'PuchiKart-Online-PK9-Windows\PuchiKart\Config\DefaultOnline.ini')
    )
    $source = $paths | Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } | Select-Object -First 1
    if (!$source) { throw 'Coloca PuchiKart-Online-PK9-Windows junto a PuchiKart o arrastra la carpeta de PK9 sobre Preparar_online_PK13.cmd.' }
}
$data = Get-Content -LiteralPath $source -Encoding UTF8 -Raw
foreach ($key in 'ProductId','SandboxId','DeploymentId','ClientId','ClientSecret') {
    if ($data -notmatch ('(?im)^\s*' + $key + '[ \t]*=[ \t]*[^\s;#]')) {
        throw 'Falta un campo de EOS. Revisa el DefaultOnline.ini local antes de compilar.'
    }
}
if ($source -ne $target) {
    [System.IO.File]::Copy($source,$target,$false)
}
Write-Host 'Configuracion local de EOS disponible. Compila con Empaquetar.cmd en el equipo que tiene Unreal.'
