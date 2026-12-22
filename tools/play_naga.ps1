param(
    [ValidateSet('white', 'silent', 'vanilla')]
    [string]$Variant = 'white',
    [switch]$CheckOnly,
    [switch]$CheckLog
)

$ErrorActionPreference = 'Stop'
$repo = Split-Path -Parent $PSScriptRoot
$launcher = Join-Path $repo 'BakuganBrawlers.cmd'
$modDir = ''
$enabled = '0'

if ($Variant -ne 'vanilla') {
    $sfo = Join-Path $repo 'game\PS3_GAME\PARAM.SFO'
    if (-not (Test-Path -LiteralPath $sfo -PathType Leaf) -or
        -not [Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes($sfo)).Contains('BLES00758')) {
        throw 'White/Silent Naga require the PAL BLES00758 game data.'
    }

    $modDir = Join-Path $repo "mods\$Variant-naga"
    $marker = Join-Path $modDir 'build-info.json'
    $manifestPath = Join-Path $modDir 'manifest.json'
    if (-not (Test-Path -LiteralPath $marker -PathType Leaf) -or
        -not (Test-Path -LiteralPath $manifestPath -PathType Leaf)) {
        throw "The $Variant Naga package is missing. Run python tools/build_white_naga_assets.py first."
    }
    $info = Get-Content -LiteralPath $marker -Raw | ConvertFrom-Json
    if ($info.variant -ne $Variant -or $info.title_id -ne 'BLES00758') {
        throw "Unexpected mod variant or region in $marker"
    }
    $manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json
    $indices = @('811', '812', '813', '814', '815', '816', '3599', '4016')
    $expectedFiles = @($indices | ForEach-Object { "$_.bin" } | Sort-Object)
    $actualFiles = @(Get-ChildItem -LiteralPath $modDir -File -Filter '*.bin' |
        Select-Object -ExpandProperty Name | Sort-Object)
    if (Compare-Object $expectedFiles $actualFiles) {
        throw "Unexpected D00 entries in $modDir"
    }
    foreach ($index in $indices) {
        $entry = $manifest.PSObject.Properties[$index].Value
        $file = Get-Item -LiteralPath (Join-Path $modDir "$index.bin")
        if ($file.Length -ne $entry.size -or $file.Length -gt 0x00400000 -or
            (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant() -ne $entry.sha256) {
            throw "The mod file $($file.Name) does not match the generated manifest."
        }
    }
    $enabled = '1'
}

Write-Host "Naga variant: $Variant"
Write-Host "PS3_MOD_NAGA=$enabled"
Write-Host "PS3_MOD_NAGA_DIR=$modDir"
if ($CheckLog) {
    $log = Join-Path $env:LOCALAPPDATA 'BakuganRecomp\BakuganRecomp.out.log'
    $messages = @(Select-String -LiteralPath $log -SimpleMatch '[naga]' | ForEach-Object { $_.Line })
    if ($Variant -eq 'vanilla') {
        throw 'CheckLog requires an active Naga variant.'
    }
    $expected = "[naga] D00 overlay active (8 entries from $modDir)"
    $shop = '[naga] store/stats patch applied (sp=66 Darkus, slot 38, 500 BP, 470G)'
    if ($messages -notcontains $expected -or $messages -notcontains $shop) {
        throw "The last port log does not confirm both $Variant Naga and the store patch. Check $log and BakuganRecomp.log."
    }
    Write-Host $expected
    Write-Host $shop
    return
}
if ($CheckOnly) {
    return
}

$previousEnabled = $env:PS3_MOD_NAGA
$previousDirectory = $env:PS3_MOD_NAGA_DIR
Push-Location $repo
try {
    $env:PS3_MOD_NAGA = $enabled
    $env:PS3_MOD_NAGA_DIR = $modDir
    & $launcher
    $result = $LASTEXITCODE
} finally {
    $env:PS3_MOD_NAGA = $previousEnabled
    $env:PS3_MOD_NAGA_DIR = $previousDirectory
    Pop-Location
}
exit $result
