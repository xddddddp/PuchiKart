[CmdletBinding()]
param([ValidateSet('Host','Join')][string]$Mode='Host',[string]$RoomCode='',[switch]$PrintOnly)
$ErrorActionPreference='Stop'
$flags='-PKOnlineHost'
if($Mode -eq 'Join') {
    if(!$RoomCode){$RoomCode=[string](Get-Clipboard -Raw)}
    $RoomCode=$RoomCode.Trim()
    if($RoomCode -cnotmatch '^PK10\.[0-9a-f]{32}\.[0-9a-f]{32}$') {
        throw 'Copia el codigo completo de la sala antes de ejecutar Unirse_online.cmd.'
    }
    $flags="-PKRoom=$RoomCode"
}
if($PrintOnly){if($Mode -eq 'Host'){'Online host'}else{'Online invitation validated'};exit 0}
$root=Split-Path -Parent $PSScriptRoot
foreach($folder in @($PSScriptRoot,$root)) {
    $exe=Join-Path $folder 'PuchiKart.exe'
    if(Test-Path -LiteralPath $exe -PathType Leaf) {
        Start-Process -FilePath $exe -ArgumentList "$flags -windowed -ResX=1280 -ResY=720" -WorkingDirectory $folder
        exit 0
    }
}
& (Join-Path $PSScriptRoot 'UE.ps1') -Mode Play -SessionFlags $flags
if(!$?){exit 1}
