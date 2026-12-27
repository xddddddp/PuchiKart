# Shared preflight for the source distribution. Ignore local Unreal caches.
function Test-PKContent {
    param([Parameter(Mandatory=$true)][string]$GameRoot)
    $file = Join-Path $GameRoot 'Tools\ContentManifest.json'
    $data = Get-Content -LiteralPath $file -Encoding UTF8 -Raw | ConvertFrom-Json
    if ($data.version -ne 4 -or @($data.assets).Count -lt 200) { throw 'Manifiesto incompleto de Puchi Kart V4.' }
    foreach ($entry in $data.assets) {
        $name = $entry.name
        $path = Join-Path $GameRoot $name
        if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Falta $name. Extrae la entrega completa." }
        if ((Get-Item -LiteralPath $path).Length -ne $entry.bytes -or
            (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $entry.sha256) {
            throw "Contenido distinto en $name. Verifica que la carpeta corresponda a la V4."
        }
    }
    Write-Host ("Integridad OK | {0} recursos de la V4" -f @($data.assets).Count)
}
function Test-PKImport {
    param([string]$GameRoot, [string]$LogFile)
    $report = Get-Content -LiteralPath (Join-Path $GameRoot 'Saved\PKMaterials.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    $marker = Get-Content -LiteralPath (Join-Path $GameRoot 'Saved\PKReady.txt') -Raw -Encoding UTF8
    if (!$report.complete -or $report.version -ne 4 -or $marker -notmatch '34 sounds \| 6 probes \| 8 materials') {
        throw "Importacion incompleta. Revisa $LogFile"
    }
    foreach ($key in @('Shell','Track','Road','Glow','Sky','Cutout','Haze','Shadow')) {
        if ($report.materials.$key.nodes -lt 5) { throw "Material M_$key incompleto. Revisa $LogFile" }
    }
    foreach ($key in @('Chavoltepec','Castle','Rocky','Canyon','Galaxy','Misty')) {
        if (!$report.probes.$key) { throw "Reflejo ausente para $key. Revisa $LogFile" }
    }
    if (Select-String -LiteralPath $LogFile -Pattern 'Failed to compile Material.*(PKGenerated|M_(Shell|Road|Track|Glow|Sky|Cutout|Haze|Shadow))|LogShaderCompilers: Error:' -Quiet) {
        throw "Fallo al compilar shaders. Revisa $LogFile"
    }
    Write-Host 'Importacion OK | 8 materiales, 6 sondas, 34 sonidos'
}
