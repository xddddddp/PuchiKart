# Works both inside Tools in a source checkout and beside the packaged executable.
[CmdletBinding()]
param([ValidateSet('Host','Join','Local')][string]$Mode='Local',
      [string]$Address='', [ValidateRange(1,65535)][int]$Port=7777, [switch]$PrintOnly)
$ErrorActionPreference='Stop'
$flags = switch ($Mode) {
    Host { "-PKHost -PKPort=$Port" }
    Local { '-PKLocal' }
    Join {
        if (!$Address) { $Address=Read-Host 'IPv4 del anfitrion (ejemplo 192.168.1.20)' }
        $ip=$null
        if ($Address -notmatch '^\d{1,3}(\.\d{1,3}){3}$' -or
            ![Net.IPAddress]::TryParse($Address,[ref]$ip) -or $ip.AddressFamily -ne 'InterNetwork') {
            throw 'Se necesita una direccion IPv4 valida.'
        }
        "-PKJoin=$($ip.IPAddressToString) -PKPort=$Port"
    }
}
if ($PrintOnly) { Write-Output $flags; exit 0 }
$game=Join-Path $PSScriptRoot 'PuchiKart.exe'
if (Test-Path -LiteralPath $game -PathType Leaf) {
    Start-Process -FilePath $game -ArgumentList "$flags -windowed -ResX=1280 -ResY=720" -WorkingDirectory $PSScriptRoot
} else {
    & (Join-Path $PSScriptRoot 'UE.ps1') -Mode $Mode -SessionFlags $flags
    if (!$?) { exit 1 }
}
