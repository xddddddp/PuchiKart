# Puchi Kart - Windows PowerShell 5.1 / PowerShell 7
[CmdletBinding()]
param(
    [ValidateSet('Play','Test','Package','Host','Join','Local')]
    [string] $Mode = 'Play',
    [string] $EngineRoot = '',
    [string] $SessionFlags = '',
    [ValidateSet('Canyon','Meteoro','Polvito','Banshee','Turnpike','Chorros','Kalimari','London')]
    [string] $DemoTrack = 'Canyon',
    [switch] $DetectOnly
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$project = Join-Path $root 'PuchiKart.uproject'
$importer = Join-Path $PSScriptRoot 'import_ue.py'
$marker = Join-Path $root 'Saved\PKReady.txt'
$logs = Join-Path $root 'Saved\Logs'
$transcribing = $false
. (Join-Path $PSScriptRoot 'Integrity.ps1')

function Get-PKEnginePaths {
    # An explicit path is authoritative. Do not silently switch installations.
    if ($EngineRoot) {
        $EngineRoot
        return
    }
    if ($env:UE_ROOT) { $env:UE_ROOT }
    if ($env:ProgramData) {
        $launcher = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
        if (Test-Path -LiteralPath $launcher -PathType Leaf) {
            try {
                $entries = (Get-Content -LiteralPath $launcher -Raw -Encoding UTF8 | ConvertFrom-Json).InstallationList
                foreach ($entry in $entries) {
                    if ($entry.AppName -like 'UE_5.*') { $entry.InstallLocation }
                }
            } catch { Write-Warning 'No se pudo leer el inventario de Epic Games Launcher.' }
        }
    }
    foreach ($registry in @('HKLM:\SOFTWARE\EpicGames\Unreal Engine','HKLM:\SOFTWARE\WOW6432Node\EpicGames\Unreal Engine')) {
        foreach ($key in (Get-ChildItem -LiteralPath $registry -ErrorAction SilentlyContinue)) {
            if ($key.PSChildName -like '5.*') { $key.GetValue('InstalledDirectory') }
        }
    }
    $custom = Get-Item -LiteralPath 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue
    if ($custom) {
        foreach ($key in $custom.GetValueNames()) { $custom.GetValue($key) }
    }
    foreach ($folder in @('C:\Program Files\Epic Games','D:\Program Files\Epic Games',
        'C:\Epic Games','D:\Epic Games','C:\Unreal Engine','D:\Unreal Engine','C:\','D:\')) {
        if (!(Test-Path -LiteralPath $folder -PathType Container -ErrorAction SilentlyContinue)) { continue }
        foreach ($match in (Get-ChildItem -LiteralPath $folder -Filter 'UE_5.*' -ErrorAction SilentlyContinue)) {
            if ($match.PSIsContainer) { $match.FullName }
        }
    }
}

function Find-PKEngine {
    param([string] $Preferred)
    $found = foreach ($candidate in (Get-PKEnginePaths | Sort-Object -Unique)) {
        if (!$candidate) { continue }
        try {
            $base = (Get-Item -LiteralPath $candidate).FullName
            if ((Split-Path -Leaf $base) -eq 'Engine') { $base = Split-Path -Parent $base }
            $versionFile = Join-Path $base 'Engine\Build\Build.version'
            $version = Get-Content -LiteralPath $versionFile -Raw -Encoding UTF8 | ConvertFrom-Json
            if ([int]$version.MajorVersion -ne 5 -or [int]$version.MinorVersion -lt 6) { continue }
            $minor = [int]$version.MinorVersion
            $build = Join-Path $base 'Engine\Build\BatchFiles\Build.bat'
            $uat = Join-Path $base 'Engine\Build\BatchFiles\RunUAT.bat'
            $editor = Join-Path $base 'Engine\Binaries\Win64\UnrealEditor.exe'
            $cmd = Join-Path $base 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
            if (!(Test-Path -LiteralPath $build -PathType Leaf) -or
                !(Test-Path -LiteralPath $editor -PathType Leaf) -or
                !(Test-Path -LiteralPath $cmd -PathType Leaf) -or
                !(Test-Path -LiteralPath $uat -PathType Leaf)) { continue }
            [pscustomobject]@{
                Path = $base
                Minor = $minor
                Patch = [int]$version.PatchVersion
                Exact = ($minor -eq 6 -and [int]$version.PatchVersion -eq 1)
                Preferred = ("5.$minor" -eq $Preferred)
                Build = $build
                Uat = $uat
                Editor = $editor
                Cmd = $cmd
            }
        } catch { continue }
    }
    $found | Sort-Object -Property Exact,Preferred,Minor,Patch -Descending | Select-Object -First 1
}

try {
    $descriptor = Get-Content -LiteralPath $project -Raw -Encoding UTF8 | ConvertFrom-Json
    $ue = Find-PKEngine -Preferred $descriptor.EngineAssociation
    if (!$ue) {
        throw 'No se encontro una instalacion completa de Unreal Engine 5.6 o posterior de la serie 5. Indica la carpeta raiz, por ejemplo Preparar_y_jugar.cmd "D:\Epic Games\UE_5.6".'
    }
    Write-Host ("UE 5.{0}.{1} | {2}" -f $ue.Minor,$ue.Patch,$ue.Path)
    if (!$ue.Exact) { Write-Warning "La version de referencia es UE 5.6.1." }
    Write-Host ("Proyecto | {0}" -f $project)
    if ($DetectOnly) { exit 0 }
    if (!(Test-Path -LiteralPath $importer -PathType Leaf)) { throw "Falta $importer" }
    if (!($descriptor.Plugins | Where-Object { $_.Name -eq 'PythonScriptPlugin' -and $_.Enabled })) {
        throw 'Activa PythonScriptPlugin en PuchiKart.uproject para preparar los recursos.'
    }
    [void][System.IO.Directory]::CreateDirectory($logs)
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
    $log = Join-Path $logs "PK-$Mode-$stamp.txt"
    try {
        Start-Transcript -LiteralPath $log -NoClobber | Out-Null
        $transcribing = $true
    } catch { Write-Warning "No se pudo crear la transcripcion $log" }
    Test-PKContent -GameRoot $root
    Write-Host "[1/3] Compilar PuchiKartEditor en UE 5.$($ue.Minor)"
    $buildArgs = @('PuchiKartEditor','Win64','Development',"-Project=$project",'-WaitMutex','-NoHotReloadFromIDE')
    $buildLogPK = Join-Path $logs "PK-Build-$stamp.log"
    & $ue.Build @buildArgs | Tee-Object -FilePath $buildLogPK
    $exitPK = $LASTEXITCODE
    if ($exitPK -ne 0) {
        $causePK = Select-String -LiteralPath $buildLogPK -Pattern 'error (C|LNK|MSB|CS)[0-9]+|fatal error|[Ee]rror:' | Select-Object -First 1
        if ($causePK) {
            Write-Host $causePK.Line -ForegroundColor Red
            if ($causePK.Line -match 'C4458') {
                Write-Host 'C4458: una declaracion local oculta un miembro. Conserva tambien la linea note del compilador. Si menciona Fps, comprueba que no hayas mezclado fuentes de versiones anteriores con V6.'
            }
        }
        throw "Build.bat devolvio $exitPK. Detalles en $buildLogPK. Revisa el primer error antes de cambiar herramientas."
    }

    Write-Host '[2/3] Preparar materiales, texturas y sonidos'
    $previous = $null
    if (Test-Path -LiteralPath $marker -PathType Leaf) {
        $previous = (Get-Item -LiteralPath $marker).LastWriteTimeUtc
    }
    $importLog = Join-Path $logs "PK-Import-$stamp.log"
    # Use explicit inner quotes for Unreal's parser, including paths with spaces.
    # Keep the BINKA decoder available while importing WAVs, with playback muted.
    $pythonArgs = '"{0}" -run=pythonscript -AllowCommandletRendering -AllowCommandletAudio -script="{1}" -unattended -NoSplash -MuteAudio -ABSLOG="{2}"' -f $project,$importer,$importLog
    $proc = Start-Process -FilePath $ue.Cmd -ArgumentList $pythonArgs -WorkingDirectory $root -WindowStyle Hidden -PassThru
    [void]$proc.Handle
    $proc.WaitForExit()
    if ($proc.ExitCode -ne 0) { throw "Importacion fallida ($($proc.ExitCode)). Revisa $importLog" }
    if (!(Test-Path -LiteralPath $marker -PathType Leaf) -or
        ($null -ne $previous -and (Get-Item -LiteralPath $marker).LastWriteTimeUtc -le $previous)) {
        throw "No se actualizo Saved\PKReady.txt. Revisa $importLog"
    }

    Test-PKImport -GameRoot $root -LogFile $importLog
    if ($Mode -eq 'Package') {
        $archive = Join-Path $root 'EntregaWin64'
        if ((Test-Path -LiteralPath $archive) -and (Get-ChildItem -LiteralPath $archive -Force | Select-Object -First 1)) {
            $archive = Join-Path $archive "PuchiKart-$stamp"
        }
        Write-Host "[3/3] Empaquetar Windows Development en $archive"
        $uatArgs = @('BuildCookRun',"-project=$project",'-noP4','-platform=Win64','-clientconfig=Development',
            '-build','-cook','-stage','-pak','-iostore','-package','-prereqs','-crashreporter',
            '-archive',"-archivedirectory=$archive",'-unattended','-utf8output')
        & $ue.Uat @uatArgs
        if ($LASTEXITCODE -ne 0) { throw "RunUAT devolvio $LASTEXITCODE. Revisa $log" }
        if (!(Get-ChildItem -LiteralPath $archive -Filter 'PuchiKart.exe' -File -Recurse | Select-Object -First 1)) {
            throw "No se encontro PuchiKart.exe en $archive. Revisa $log"
        }
        $exe = Get-ChildItem -LiteralPath $archive -Filter 'PuchiKart.exe' -File -Recurse | Sort-Object { $_.FullName.Length } | Select-Object -First 1
        foreach ($launcher in @('Crear_partida.cmd','Unirse.cmd','Local_2P.cmd','Tools\Session.ps1','LEEME.md','Crear_online.cmd','Unirse_online.cmd','Tools\Online.ps1','Informes\Online.md')) {
            Copy-Item -LiteralPath (Join-Path $root $launcher) -Destination $exe.DirectoryName
        }
        Write-Host "Listo. Comparte la carpeta completa de $archive"
    } else {
        $gameLog = Join-Path $logs "PK-Game-$stamp.log"
        $gameArgs = '"{0}" -game -log -windowed -ResX=1280 -ResY=720 -ABSLOG="{1}"' -f $project,$gameLog
        if ($SessionFlags) { $gameArgs += " $SessionFlags" }
        if ($Mode -eq 'Test') {
            $gameArgs += " -PKTest -PKDemo=$DemoTrack"
            Write-Host "[3/3] Piloto automatico. Cierra el juego al terminar. Registro en $gameLog"
        } else { Write-Host '[3/3] Abrir Puchi Kart' }
        $proc = Start-Process -FilePath $ue.Editor -ArgumentList $gameArgs -WorkingDirectory $root -PassThru
        [void]$proc.Handle
        $proc.WaitForExit()
        if ($proc.ExitCode -ne 0) { throw "El juego termino con codigo $($proc.ExitCode). Consulta $gameLog" }
    }
} catch {
    Write-Host "[ERROR] $($_.Exception.Message)" -ForegroundColor Red
    exit 1
} finally {
    if ($transcribing) { Stop-Transcript | Out-Null }
}
