# Shared preflight for the source distribution. Ignore local Unreal caches.
function Test-PKContent {
    param([Parameter(Mandatory=$true)][string]$GameRoot)
    $file = Join-Path $GameRoot 'Tools\ContentManifest.json'
    $data = Get-Content -LiteralPath $file -Encoding UTF8 -Raw | ConvertFrom-Json
    if ($data.version -ne 6 -or @($data.assets).Count -lt 200) { throw 'Manifiesto incompleto de Puchi Kart PK13.' }
    foreach ($entry in $data.assets) {
        $name = $entry.name
        $path = Join-Path $GameRoot $name
        if (!(Test-Path -LiteralPath $path -PathType Leaf)) { throw "Falta $name. Extrae la entrega completa." }
        if ((Get-Item -LiteralPath $path).Length -ne $entry.bytes -or
            (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -ne $entry.sha256) {
            throw "Contenido distinto en $name. Verifica que la carpeta corresponda a PK13."
        }
    }
    Write-Host ("Integridad OK | {0} recursos de PK13" -f @($data.assets).Count)
}
function Test-PKImport {
    param([string]$GameRoot, [string]$LogFile)
    $report = Get-Content -LiteralPath (Join-Path $GameRoot 'Saved\PKMaterials.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    $marker = Get-Content -LiteralPath (Join-Path $GameRoot 'Saved\PKReady.txt') -Raw -Encoding UTF8
    $inventory = Get-Content -LiteralPath (Join-Path $GameRoot 'Tools\Models\inventory.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    $models = @(Get-ChildItem -LiteralPath (Join-Path $GameRoot 'Content\Puchi\Models') -Filter '*.pkm' -File)
    if ($models.Count -ne @($inventory.PSObject.Properties).Count) { throw 'El inventario de modelos esta incompleto.' }
    $expectedAlbedos = 0
    foreach ($model in $models) {
        $entry = $inventory.PSObject.Properties[$model.BaseName]
        if (!$entry) { throw "Falta el modelo $($model.Name) en el inventario." }
        $reader = [System.IO.BinaryReader]::new($model.OpenRead())
        try {
            $magic = [System.Text.Encoding]::ASCII.GetString($reader.ReadBytes(4))
            $count = $reader.ReadUInt32()
        } finally { $reader.Dispose() }
        if ($magic -ne 'PKM1' -or $null -eq $entry.Value.textures -or $entry.Value.textures -ne $count) {
            throw "Inventario de texturas incorrecto para $($model.Name)."
        }
        $expectedAlbedos += $count
    }
    if (!$report.complete -or $report.version -ne 6 -or $expectedAlbedos -le 0 -or $report.albedos -ne $expectedAlbedos -or $marker -notmatch '44 sounds \| 12 probes \| 8 materials') {
        throw "Importacion incompleta. Revisa $LogFile"
    }
    foreach ($key in @('Shell','Track','Road','Glow','Sky','Cutout','Haze','Shadow')) {
        if ($report.materials.$key.nodes -lt 5) { throw "Material M_$key incompleto. Revisa $LogFile" }
    }
    foreach ($key in @('Chavoltepec','Castle','Rocky','Canyon','Galaxy','Misty','Meteoro','Banshee','Turnpike','Chorros','Kalimari','London')) {
        $bakeFile = Join-Path $GameRoot ("Content\Puchi\Baked\" + $key + ".pkb")
        if (!$report.baked.$key -or !(Test-Path -LiteralPath $bakeFile -PathType Leaf) -or
            (Get-Item -LiteralPath $bakeFile).Length -ne (12 + 4 * $report.baked.$key)) {
            throw "Iluminacion ausente o incompleta para $key. Revisa $LogFile"
        }
        if (!$report.probes.$key) { throw "Reflejo ausente para $key. Revisa $LogFile" }
    }
    if (Select-String -LiteralPath $LogFile -Pattern 'Failed to compile Material.*(PKGenerated|M_(Shell|Road|Track|Glow|Sky|Cutout|Haze|Shadow))|LogShaderCompilers: Error:' -Quiet) {
        throw "Fallo al compilar shaders. Revisa $LogFile"
    }
    Write-Host "Importacion OK | 8 materiales, $expectedAlbedos texturas, 12 sondas, 12 precalculos de luz, 44 sonidos"
}
