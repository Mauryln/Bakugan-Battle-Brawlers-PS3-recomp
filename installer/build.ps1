# Build BakuganSetup.exe and its payload folder under diagnostics/installer.
param(
    [string]$BuildDir,
    [string]$OutputDir,
    [string]$ReuseSetupPath,
    [string]$ReuseUninstallerPath
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework64\v4.0.30319\csc.exe'
if (-not (Test-Path $csc)) {
    $csc = Join-Path $env:WINDIR 'Microsoft.NET\Framework\v4.0.30319\csc.exe'
}
if (-not (Test-Path $csc)) { throw 'No se encontró csc.exe (.NET Framework 4)' }
$editbin = Get-ChildItem 'C:\Program Files*\Microsoft Visual Studio\*\*\VC\Tools\MSVC\*\bin\Hostx64\x64\editbin.exe' -ErrorAction SilentlyContinue |
    Sort-Object FullName -Descending | Select-Object -First 1
if (-not $editbin) { throw 'No se encontró editbin.exe para aplicar /GUARD:CF' }

$outDir = if ($OutputDir) { $OutputDir } else { Join-Path $root 'diagnostics\installer' }
$payload = Join-Path $outDir 'payload'
New-Item -ItemType Directory -Force -Path $payload, (Join-Path $payload 'shaders'), (Join-Path $payload 'licenses'), (Join-Path $payload 'assets') | Out-Null

& python (Join-Path $root 'tools\package_bundled_mods.py') --payload $payload
if ($LASTEXITCODE -ne 0) { throw 'No se pudieron preparar los mods PAL.' }

$build = if ($BuildDir) { $BuildDir } else { Join-Path $root 'bakugan-recomp\build' }
$runtimeBins = @(
    'BakuganLauncher.exe',
    'BakuganRecomp.exe',
    'SDL3.dll',
    'dxcompiler.dll',
    'dxil.dll',
    'ffx_fsr3_x64.dll',
    'ffx_fsr3upscaler_x64.dll',
    'ffx_opticalflow_x64.dll',
    'ffx_frameinterpolation_x64.dll',
    'ffx_backend_dx12_x64.dll'
)
foreach ($name in $runtimeBins) {
    $source = Join-Path $build $name
    if (-not (Test-Path $source)) { throw "Falta $source. Compila el port primero." }
    Copy-Item $source $payload -Force
}

$arenaDll = Join-Path $build 'BakuganArena.dll'
$arenaManifest = Join-Path $root 'bakugan-recomp\plugins\arena_continua\mod.json'
if (-not (Test-Path $arenaDll)) { throw "Falta $arenaDll. Compila el port primero." }
$arenaPayloadDir = Join-Path $payload 'bundled_mods\arena_continua'
New-Item -ItemType Directory -Force -Path $arenaPayloadDir | Out-Null
Copy-Item -LiteralPath $arenaDll -Destination (Join-Path $arenaPayloadDir 'BakuganArena.dll') -Force
Copy-Item -LiteralPath $arenaManifest -Destination (Join-Path $arenaPayloadDir 'mod.json') -Force

# NTSC-U (BLUS30356) build. The installer picks it from PARAM.SFO and renames
# it to BakuganRecomp.exe on install; keep both exes in the payload.
$usBuild = Join-Path $root 'bakugan-recomp\build-us'
$usExe = Join-Path $usBuild 'BakuganRecomp-US.exe'
if (Test-Path $usExe) {
    Copy-Item $usExe $payload -Force
} else {
    Write-Warning "No se encontró $usExe; el instalador no podrá instalar discos NTSC-U (BLUS30356). Compila bakugan-recomp\build-us."
}

# Bundle Microsoft-signed VC++ runtime DLLs so dynamic CRT (/MD) builds run on
# clean Windows installs without forcing a separate redistributable setup.
$crtDir = Get-ChildItem 'C:\Program Files*\Microsoft Visual Studio\*\*\VC\Redist\MSVC\*\x64\Microsoft.VC*.CRT' -Directory -ErrorAction SilentlyContinue |
    Where-Object { $_.FullName -notmatch 'onecore' } |
    Sort-Object FullName -Descending |
    Select-Object -First 1
if (-not $crtDir) {
    $crtDir = Get-Item (Join-Path $env:WINDIR 'System32')
}
foreach ($crtDll in @('msvcp140.dll', 'vcruntime140.dll', 'vcruntime140_1.dll')) {
    $srcDll = Join-Path $crtDir.FullName $crtDll
    if (-not (Test-Path $srcDll)) { throw "Falta runtime DLL de Microsoft: $srcDll" }
}
Get-ChildItem -LiteralPath $crtDir.FullName -File | Where-Object {
    $_.Name -match '^(msvcp140.*|vcruntime140.*|concrt140)\.dll$'
} | ForEach-Object { Copy-Item $_.FullName $payload -Force }
$launcherAssets = Join-Path $build 'assets\launcher'
if (-not (Test-Path -LiteralPath (Join-Path $launcherAssets 'Control.png') -PathType Leaf)) {
    throw "Falta $launcherAssets\Control.png. Compila el launcher primero."
}
Copy-Item -LiteralPath $launcherAssets -Destination (Join-Path $payload 'assets') -Recurse -Force
$cardsSource = Join-Path $launcherAssets 'cards'
if (-not (Test-Path -LiteralPath (Join-Path $cardsSource 'hd_anime_card_back_design\0ef18737970963bd.png') -PathType Leaf)) {
    throw "Falta el frente HD en $cardsSource. Ejecuta tools/build_anime_cards.py y recompila el launcher."
}
$bundledCards = Join-Path $payload 'bundled_mods\anime_cards'
if (Test-Path -LiteralPath $bundledCards) {
    Remove-Item -LiteralPath $bundledCards -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $bundledCards | Out-Null
Copy-Item -Path (Join-Path $cardsSource '*') -Destination $bundledCards -Recurse -Force
$cardsPayload = Join-Path $payload 'assets\launcher\cards'
if (Test-Path -LiteralPath $cardsPayload) {
    Remove-Item -LiteralPath $cardsPayload -Recurse -Force
}
Set-Content -LiteralPath (Join-Path $bundledCards '.mod_version') -Encoding ascii -NoNewline -Value @"
version=1.1
sha256=1ba8e64515bf66cc555780fe9a780144fb011b10880ed60781935d4fe3eb628b
"@
Set-Content -LiteralPath (Join-Path $bundledCards 'mod.json') -Encoding ascii -Value @"
{
    "id": "anime_cards",
    "version": "1.1",
    "kind": "anime_cards"
}
"@
$promptAssets = Join-Path $build 'assets\button_prompts'
if (-not (Test-Path -LiteralPath (Join-Path $promptAssets 'xbox\a748b20fa470925a.png') -PathType Leaf) -or
    -not (Test-Path -LiteralPath (Join-Path $promptAssets 'nintendo\a748b20fa470925a.png') -PathType Leaf) -or
    -not (Test-Path -LiteralPath (Join-Path $promptAssets 'keyboard_mouse\a748b20fa470925a.png') -PathType Leaf)) {
    throw "Faltan atlas en $promptAssets. Genera los atlas con tools/build_button_prompts.py y compila el port."
}
foreach ($leftStyle in 0..3) {
    foreach ($rightStyle in 0..3) {
        if ($leftStyle -eq $rightStyle) { continue }
        $duelAtlas = Join-Path $promptAssets "duel\$leftStyle-$rightStyle\a748b20fa470925a.png"
        if (-not (Test-Path -LiteralPath $duelAtlas -PathType Leaf)) {
            throw "Falta $duelAtlas. Genera los atlas con tools/build_button_prompts.py y compila el port."
        }
    }
}
$payloadPrompts = Join-Path $payload 'assets\button_prompts'
if (Test-Path -LiteralPath $payloadPrompts) {
    Remove-Item -LiteralPath $payloadPrompts -Recurse -Force
}
Copy-Item -LiteralPath $promptAssets -Destination (Join-Path $payload 'assets') -Recurse -Force
Copy-Item (Join-Path $build 'shaders\present.hlsl') (Join-Path $payload 'shaders') -Force
Copy-Item (Join-Path $build 'licenses') $payload -Recurse -Force
Remove-Item -LiteralPath (Join-Path $payload 'licenses\RPCS3.txt') -Force -ErrorAction SilentlyContinue
if (Test-Path -LiteralPath (Join-Path $payload 'rpcs3')) {
    Remove-Item -LiteralPath (Join-Path $payload 'rpcs3') -Recurse -Force
}

if (Test-Path -LiteralPath (Join-Path $outDir 'rpcs3')) {
    Remove-Item -LiteralPath (Join-Path $outDir 'rpcs3') -Recurse -Force
}

$icon = Join-Path $root 'bakugan-recomp\assets\bakugan.ico'
$manifest = Join-Path $PSScriptRoot 'app.manifest'
$metadata = Join-Path $PSScriptRoot 'ReleaseMetadata.cs'
$exe = Join-Path $outDir 'BakuganSetup.exe'
if ($ReuseSetupPath) {
    if (-not (Test-Path -LiteralPath $ReuseSetupPath -PathType Leaf)) {
        throw "No se encuentra el instalador que se debe reutilizar: $ReuseSetupPath"
    }
    Copy-Item -LiteralPath $ReuseSetupPath -Destination $exe -Force
} else {
    $setupSources = @((Join-Path $PSScriptRoot 'Installer.cs'), (Join-Path $PSScriptRoot 'SelfExtract.cs'), $metadata)
    $localKeyVault = Join-Path $root 'keys\key_vault.cs'
    if (Test-Path -LiteralPath $localKeyVault -PathType Leaf) {
        Write-Host 'Incluyendo keys\key_vault.cs local (gitignored) para descifrado SELF nativo.'
        $setupSources += $localKeyVault
    }
    & $csc /nologo /target:winexe /platform:x64 /optimize+ /debug- /highentropyva+ /baseaddress:0x140000000 /filealign:4096 /langversion:5 /codepage:65001 `
        /win32icon:$icon /win32manifest:$manifest /out:$exe /r:System.dll /r:System.Windows.Forms.dll /r:System.Drawing.dll `
        /r:System.IO.Compression.dll /r:System.IO.Compression.FileSystem.dll `
        @setupSources
    if ($LASTEXITCODE -ne 0) { throw "csc falló con $LASTEXITCODE" }
}

$uninstaller = Join-Path $payload 'Uninstall.exe'
if ($ReuseUninstallerPath) {
    if (-not (Test-Path -LiteralPath $ReuseUninstallerPath -PathType Leaf)) {
        throw "No se encuentra el desinstalador que se debe reutilizar: $ReuseUninstallerPath"
    }
    Copy-Item -LiteralPath $ReuseUninstallerPath -Destination $uninstaller -Force
} else {
    & $csc /nologo /target:winexe /platform:x64 /optimize+ /debug- /highentropyva+ /baseaddress:0x140000000 /filealign:4096 /warn:4 /langversion:5 /codepage:65001 `
        /win32icon:$icon /win32manifest:$manifest /out:$uninstaller /r:System.dll /r:System.Windows.Forms.dll /r:System.Drawing.dll `
        (Join-Path $PSScriptRoot 'Uninstaller.cs') $metadata
    if ($LASTEXITCODE -ne 0) { throw "csc (Uninstall.exe) falló con $LASTEXITCODE" }
}

# Populate a valid PE header checksum (csc leaves OptionalHeader.CheckSum = 0).
Add-Type -TypeDefinition @"
using System;
using System.IO;
using System.Runtime.InteropServices;
public static class PeChecksumHelper {
    [DllImport("imagehlp.dll", CharSet = CharSet.Unicode)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static extern uint MapFileAndCheckSumW(string filename, out uint headerSum, out uint checkSum);
    private static uint Read(string path, out uint headerSum) {
        uint checkSum;
        uint status = MapFileAndCheckSumW(path, out headerSum, out checkSum);
        if (status != 0 || checkSum == 0)
            throw new InvalidDataException("Cannot calculate PE checksum (status " + status + "): " + path);
        return checkSum;
    }
    public static void Apply(string path) {
        uint headerSum;
        uint newSum = Read(path, out headerSum);
        byte[] bytes = File.ReadAllBytes(path);
        int pe = BitConverter.ToInt32(bytes, 0x3C);
        Buffer.BlockCopy(BitConverter.GetBytes(newSum), 0, bytes, pe + 24 + 64, 4);
        File.WriteAllBytes(path, bytes);
    }
    public static void Verify(string path) {
        uint headerSum;
        if (Read(path, out headerSum) != headerSum)
            throw new InvalidDataException("Invalid PE checksum: " + path);
    }
}
"@
if (-not $ReuseSetupPath) {
    & $editbin.FullName /nologo /GUARD:CF $exe
    if ($LASTEXITCODE -ne 0) { throw "editbin /GUARD:CF falló en BakuganSetup.exe con $LASTEXITCODE" }
    [PeChecksumHelper]::Apply($exe)
}
if (-not $ReuseUninstallerPath) {
    & $editbin.FullName /nologo /GUARD:CF $uninstaller
    if ($LASTEXITCODE -ne 0) { throw "editbin /GUARD:CF falló en Uninstall.exe con $LASTEXITCODE" }
    [PeChecksumHelper]::Apply($uninstaller)
}
[PeChecksumHelper]::Verify($exe)
[PeChecksumHelper]::Verify($uninstaller)
# BakuganLauncher.exe offers the optional HD texture pack and delegates the
# download to this setup, so keep a copy beside the game executables too.
Copy-Item -LiteralPath $exe -Destination (Join-Path $payload 'BakuganSetup.exe') -Force
Write-Host "Instalador: $exe"
Write-Host "Payload:    $payload"
