[CmdletBinding()]
param(
    [switch]$CheckOnly,
    [switch]$Guest
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
Set-Location -LiteralPath $root
$build = Join-Path $root 'bakugan-recomp\build'
$env:PS3_VERBOSE = '0'
$env:BAKUGAN_LAN_DESKTOP = '1'
$env:BAKUGAN_LAN_HOST = $null
$env:BAKUGAN_IPC_SIM = $null
$env:BAKUGAN_IPC_HOST = 'pad'
$env:BAKUGAN_MANUAL_TRACE = $null
$env:BAKUGAN_RUMBLE_TEST = $null
$env:PAD_REPLAY = $null
$env:PAD_FILE = $null
$env:PS3_PLAYER_CONFIG = $null
$env:PS3_WINDOW_MODE = 'windowed'
$env:BAKUGAN_GUEST_DATA = (Resolve-Path -LiteralPath '.\diagnostics\input-profile-j2').Path
if (!$env:BAKUGAN_FORK_ROOT) {
    $env:BAKUGAN_FORK_ROOT = (Resolve-Path -LiteralPath '..\bakugan-ipc-upstream').Path
}
$hostData = if ($env:RECOMPLAUNCHER_DATA) { $env:RECOMPLAUNCHER_DATA } else {
    Join-Path $env:LOCALAPPDATA 'BakuganRecomp'
}
$j1 = Join-Path $hostData 'player.ini'
$j2 = Join-Path $env:BAKUGAN_GUEST_DATA 'player.ini'
if ([IO.Path]::GetFullPath($j1) -eq [IO.Path]::GetFullPath($j2)) { throw 'J1 y J2 necesitan perfiles distintos.' }
foreach ($file in @(
    $j2, '.\BakuganBrawlers.cmd', '.\game\PS3_GAME\USRDIR\EBOOT.elf',
    "$build\BakuganRecomp.exe", "$build\BakuganLan.exe", "$build\BakuganInput.dll",
    "$build\SDL3.dll", "$build\libcrypto-3-x64.dll", "$build\libssl-3-x64.dll",
    "$env:BAKUGAN_FORK_ROOT\Sunshine\cmake-build-bakugan\sunshine.exe",
    "$env:BAKUGAN_FORK_ROOT\moonbuild\app\release\Moonlight.exe"
)) {
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "Falta $file" }
}
function Get-ProfileHash([string]$file) {
    if (Test-Path -LiteralPath $file) { return (Get-FileHash -Algorithm SHA256 -LiteralPath $file).Hash }
    return 'absent'
}
$before = @((Get-ProfileHash $j1), (Get-ProfileHash $j2))
if ($CheckOnly) {
    & "$build\OnlineLobbyTest.exe" --fork-check
    if ($LASTEXITCODE) { throw 'Fallo la prueba local de los forks.' }
    Write-Host 'Entorno de escritorio disponible. Juego sin iniciar.'
    exit 0
}
if ($Guest) {
    do {
        Write-Host 'J2 / Switch Pro. Espera el codigo de la consola J1.'
        & "$build\BakuganLan.exe"
        $retry = Read-Host 'Intro para salir o R para pegar otra invitacion'
    } while ($retry -eq 'R')
    exit 0
}
Write-Host 'J1 / DualShock 4. Copia la linea BKL1 de la consola del juego a J2.'
Write-Host 'Compara ambas huellas antes de pulsar A en J1. N rechaza. X cierra la sala.'
Start-Process -FilePath "$PSHOME\powershell.exe" -WindowStyle Normal -WorkingDirectory $root -ArgumentList @(
    '-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', ('"' + $PSCommandPath + '"'), '-Guest'
)
$env:BAKUGAN_LAN_HOST = '127.0.0.1'
$env:BAKUGAN_RUMBLE_TEST = '1'
try {
    & '.\BakuganBrawlers.cmd'
    if ($LASTEXITCODE) { throw "El juego termino con codigo $LASTEXITCODE" }
} finally {
    if ($before[0] -ne (Get-ProfileHash $j1) -or $before[1] -ne (Get-ProfileHash $j2)) {
        Write-Warning 'El contenido de algun player.ini cambio durante la prueba.'
    } else {
        Write-Host 'J1 y J2: player.ini sin cambios (SHA-256).'
    }
}
