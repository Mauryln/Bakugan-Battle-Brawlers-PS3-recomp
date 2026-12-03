# Assemble a hotfix package that keeps the approved v1.5.1 installer and
# uninstaller byte-for-byte. Only rebuilt artifacts and new assets are replaced.
param(
    [string]$Version = '1.5.1.1',
    [string]$BaseRelease = 'diagnostics\release-1.5.1-20261202-202540467'
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root 'bakugan-recomp\build'
$base = Join-Path $root $BaseRelease
$stamp = Get-Date -Format 'yyyyMMdd-HHmmssfff'
$rel = Join-Path $root "diagnostics\release-$Version-$stamp"

$approved = @{
    'BakuganSetup.exe' = '0EB26040D071FA02A764EAC31762FBB1343E5424B50010F927275DA1C6BDFC9B'
    'payload\Uninstall.exe' = 'D55960377CDD7F57EE6187F6C30EBB503EA1D4412B705E23D82812072D0070A0'
}

if (-not (Test-Path -LiteralPath $base)) { throw "Falta el paquete base: $base" }
New-Item -ItemType Directory -Force -Path $rel | Out-Null
Copy-Item -Path (Join-Path $base '*') -Destination $rel -Recurse -Force

Copy-Item -LiteralPath (Join-Path $build 'BakuganRecomp.exe') -Destination (Join-Path $rel 'payload\BakuganRecomp.exe') -Force
Copy-Item -LiteralPath (Join-Path $root 'diagnostics\launcher-msvc-v1.5.1.1\BakuganLauncher.exe') -Destination (Join-Path $rel 'payload\BakuganLauncher.exe') -Force
Copy-Item -LiteralPath (Join-Path $root 'recomplauncher.json') -Destination (Join-Path $rel 'recomplauncher.json') -Force
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'README.txt') -Destination (Join-Path $rel 'README.txt') -Force

# Refresh assets from the current build so atlas and launcher art match the exes.
$payloadAssets = Join-Path $rel 'payload\assets'
Remove-Item -LiteralPath (Join-Path $payloadAssets 'button_prompts') -Recurse -Force -ErrorAction SilentlyContinue
Copy-Item -LiteralPath (Join-Path $build 'assets\button_prompts') -Destination $payloadAssets -Recurse -Force
Copy-Item -LiteralPath (Join-Path $build 'assets\launcher\Control.png') -Destination (Join-Path $payloadAssets 'launcher\Control.png') -Force

# Licenses for the trophy SDK pulled by FetchContent.
$achievements = Join-Path $build '_deps\recomp_achievements-src'
$licenseDir = Join-Path $rel 'payload\licenses'
Copy-Item -LiteralPath (Join-Path $achievements 'LICENSE') -Destination (Join-Path $licenseDir 'RecompAchievements.txt') -Force
Copy-Item -LiteralPath (Join-Path $achievements 'sdk\third_party\cjson\LICENSE') -Destination (Join-Path $licenseDir 'cJSON.txt') -Force
Copy-Item -LiteralPath (Join-Path $achievements 'sdk\third_party\rcheevos\LICENSE') -Destination (Join-Path $licenseDir 'rcheevos.txt') -Force

foreach ($name in $approved.Keys) {
    $path = Join-Path $rel $name
    $hash = (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash
    if ($hash -ne $approved[$name]) { throw "Hash no aprobado en $name : $hash" }
    Write-Host "OK $name $hash"
}

foreach ($name in @('payload\BakuganRecomp.exe', 'payload\BakuganLauncher.exe')) {
    $file = Get-Item -LiteralPath (Join-Path $rel $name)
    if ($file.VersionInfo.FileVersion -ne $Version) {
        throw "Versión incorrecta de $name ($($file.VersionInfo.FileVersion)). Se requiere $Version."
    }
}

$hashes = foreach ($f in (Get-ChildItem $rel -File -Recurse | Where-Object Name -ne 'SHA256SUMS.txt' | Sort-Object FullName)) {
    $h = (Get-FileHash $f.FullName -Algorithm SHA256).Hash
    $relative = $f.FullName.Substring($rel.Length + 1).Replace('\', '/')
    "$h  $relative"
}
Set-Content -Path (Join-Path $rel 'SHA256SUMS.txt') -Value $hashes -Encoding ASCII

$dist = Join-Path $root 'dist'
New-Item -ItemType Directory -Force -Path $dist | Out-Null
$zip = Join-Path $dist "Bakugan-Battle-Brawlers-Recomp-$Version-win64.zip"
Compress-Archive -Path (Join-Path $rel '*') -DestinationPath $zip -CompressionLevel Optimal -Force
$zipHash = (Get-FileHash $zip -Algorithm SHA256).Hash
Set-Content -Path "$zip.sha256" -Value "$zipHash  $(Split-Path -Leaf $zip)" -Encoding ASCII

Write-Host "Release folder: $rel"
Write-Host "ZIP:            $zip ($([math]::Round((Get-Item $zip).Length / 1MB, 1)) MB)"
Write-Host "ZIP SHA256:     $zipHash"
