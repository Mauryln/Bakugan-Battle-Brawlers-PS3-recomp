<#
.SYNOPSIS
    Medicion automatica de una batalla 4P grabada con AutoPad.

.DESCRIPTION
    Reproduce una ruta de tools/autopad.ps1 en una pasada nativa y desatendida
    (PS3_FPS_CAP=30, PS3_FRAME_GEN=off, PS3_FSR=off) con PERF=1, FRAME_METRICS=1
    y FRAME_TIMES, espera "[cellPad] PAD_REPLAY done", cierra la ventana con
    CloseMainWindow() y deja en diagnostics\battle4p-bench-<stamp>\ los logs,
    frames.bin y summary.md/json del parser.

    La ventana analizada son los ultimos -BattleSeconds de frames completos,
    descartando los ultimos -GuardSeconds (cierre del replay). No hacen falta
    marcas: la grabacion de batalla termina dentro del combate.

    Antes de analizar se dispara una captura de un solo frame a mitad de la
    ventana (RSX_CAP_FLIP) para comprobar visualmente que el replay esta en la
    arena; queda en run<N>\captures\ y sus ~6 s no entran en las estadisticas.
    -NoCapture la desactiva y -CaptureFlip <n> fija el flip a mano.

    Cada pasada usa una copia limpia de la baseline de la ruta, un perfil local
    aislado y el selector de guardado desactivado, igual que tools/autopad.ps1.

.EXAMPLE
    .\tools\run_battle4p_bench.ps1 -Route battle4p -BattleSeconds 60

.EXAMPLE
    .\tools\run_battle4p_bench.ps1 -Route battle4p -Repeat 3

.EXAMPLE
    .\tools\run_battle4p_bench.ps1 -Route battle4p -DryRun
#>
[CmdletBinding()]
param(
    [string]$Route = 'battle4p',
    [string]$Pad = '',
    [string]$Baseline = '',
    [string]$SaveData = '',
    [int]$BattleSeconds = 60,
    [int]$GuardSeconds = 4,
    [int]$PostSeconds = 4,
    [int]$Repeat = 1,
    [int]$TimeoutSec = 900,
    [int]$CaptureFlip = 0,
    [ValidateSet('smaa', 'off')]
    [string]$AA = 'smaa',
    [string[]]$Set = @(),
    [string]$OutDir = '',
    [switch]$NoUserCache,
    [switch]$NoCapture,
    [switch]$DryRun
)

$ErrorActionPreference = 'Stop'

$root       = Split-Path -Parent $PSScriptRoot
$exe        = Join-Path $root 'bakugan-recomp\build\BakuganRecomp.exe'
$elf        = Join-Path $root 'game\PS3_GAME\USRDIR\EBOOT.elf'
$routeStore = Join-Path $root 'diagnostics\autopad\routes.json'
$parser     = Join-Path $PSScriptRoot 'parse_battle4p_bench.py'
$userCache  = Join-Path $env:LOCALAPPDATA 'BakuganRecomp\shadercache'
$userPlayerConfig = Join-Path $env:LOCALAPPDATA 'BakuganRecomp\player.ini'

function Get-RepoPath([string]$path) {
    if (-not $path) { return '' }
    if ([IO.Path]::IsPathRooted($path)) { return $path }
    return (Join-Path $root $path)
}

function Get-Routes {
    if (-not (Test-Path -LiteralPath $routeStore)) {
        throw "No hay rutas grabadas: $routeStore. Usa .\tools\autopad.ps1 record <nombre>."
    }
    $saved = Get-Content -LiteralPath $routeStore -Raw | ConvertFrom-Json
    $map = @{}
    # ConvertFrom-Json colapsa un array de un elemento: normalizar a lista.
    foreach ($entry in @($saved)) {
        if ($entry.name) { $map[$entry.name] = $entry }
    }
    return $map
}

function Find-Python {
    foreach ($candidate in @(
            (Join-Path $root '.venv\Scripts\python.exe'),
            (Join-Path (Split-Path -Parent $root) 'ps3recomp\.venv\Scripts\python.exe'))) {
        if (Test-Path -LiteralPath $candidate) {
            return (Resolve-Path -LiteralPath $candidate).Path
        }
    }
    $command = Get-Command python -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }
    throw 'No encuentro Python (ni .venv\Scripts\python.exe ni python en PATH).'
}

function Clear-BenchEnvironment {
    # Variables heredadas de otra sesion cambian lo que recibe el guest.
    Get-ChildItem Env: |
        Where-Object Name -Match '^(PS3_|PAD_|BAKUGAN_|SPU_|SPURS_|RSX_|GCM_|YDKJ_|LBP_|FRAME_|PERF$|AUDIO_RATE$|MOUSE_|VPVB|D3D12_)' |
        ForEach-Object { Remove-Item -LiteralPath "Env:$($_.Name)" -ErrorAction SilentlyContinue }
}

function Set-BenchEnvironment([hashtable]$values) {
    foreach ($key in $values.Keys) {
        Set-Item -LiteralPath "Env:$key" -Value ([string]$values[$key])
    }
}

function Assert-Path([string]$path, [string]$what) {
    if (-not (Test-Path -LiteralPath $path)) { throw "Falta $what`: $path" }
}

function Get-PadrecLastFlip([string]$path) {
    $last = 0
    foreach ($line in Get-Content -LiteralPath $path) {
        if (-not $line -or $line.StartsWith('#')) { continue }
        $fields = $line -split '\s+'
        if ($fields.Count -ge 2) { $last = [int]$fields[1] }
    }
    return $last
}

# ---------------------------------------------------------------- resolucion

$selectedRoute = $null
if ($Pad -and $Baseline) {
    Write-Host 'Sin routes.json: usando -Pad y -Baseline explicitos.'
} else {
    if (-not (Test-Path -LiteralPath $routeStore)) {
        throw "No existe $routeStore. Graba primero la ruta con .\tools\autopad.ps1 record."
    }
    $routes = Get-Routes
    if (-not $routes.ContainsKey($Route)) {
        throw "Ruta desconocida '$Route'. Disponibles: $(($routes.Keys | Sort-Object) -join ', ')"
    }
    $selectedRoute = $routes[$Route]
}

if (-not $Pad -and $selectedRoute) { $Pad = $selectedRoute.padrec }
if (-not $Pad) { throw 'Falta -Pad <archivo .padrec>.' }
$padPath = Get-RepoPath $Pad
if (-not $Baseline -and $selectedRoute) { $Baseline = $selectedRoute.baseline }
if (-not $Baseline) { throw "Sin baseline: pasa -Baseline <dir>." }
$baselineRoot = Get-RepoPath $Baseline
$baselineHdd = Join-Path $baselineRoot 'dev_hdd0'
if (-not $SaveData -and $selectedRoute) { $SaveData = $selectedRoute.savedata }

Assert-Path $exe 'el ejecutable del port'
Assert-Path $elf 'el ELF del juego'
Assert-Path $padPath 'la grabacion de AutoPad'
if (-not (Test-Path -LiteralPath $baselineHdd -PathType Container)) {
    throw "La baseline no contiene dev_hdd0: $baselineHdd"
}
Assert-Path $parser 'el parser del bench'

if (-not $DryRun -and (Get-Process BakuganRecomp -ErrorAction SilentlyContinue)) {
    throw 'Ya hay una instancia del juego. Cierrala normalmente (Alt+F4) antes de medir.'
}
if ($Repeat -lt 1) { throw '-Repeat debe ser 1 o mas.' }

$python = Find-Python
$lastFlip = Get-PadrecLastFlip $padPath
# Una captura de un solo frame antes de la ventana confirma que el replay
# llego a la arena sin ensuciar las estadisticas (RSX_CAP_FLIP usa el reloj
# de flips del replay, que arranca en la primera muestra grabada).
$autoCapture = [Math]::Max(30, $lastFlip - ($GuardSeconds + [int]($BattleSeconds / 2)) * 30)
$captureAt = if ($NoCapture) { 0 } elseif ($CaptureFlip -gt 0) { $CaptureFlip } else { $autoCapture }
$stamp = (Get-Date).ToUniversalTime().ToString('yyyyMMddTHHmmssfffZ')
if (-not $OutDir) {
    $out = Join-Path $root "diagnostics\battle4p-bench-$stamp"
} else {
    $out = Get-RepoPath $OutDir
}
if (-not $DryRun) { New-Item -ItemType Directory -Force -Path $out | Out-Null }

$cache = Join-Path $out 'shadercache'
if ($DryRun) {
    # Sin copias ni perfil: solo se valida la configuracion.
} elseif (-not $NoUserCache -and (Test-Path -LiteralPath $userCache -PathType Container)) {
    Copy-Item -LiteralPath $userCache -Destination $cache -Recurse -Force
} else {
    New-Item -ItemType Directory -Force -Path $cache | Out-Null
}

Write-Host "Bench 4P: ruta '$Route' -> $padPath"
Write-Host "Baseline: $baselineHdd"
Write-Host "Salida:   $out"
if ($captureAt -gt 0) {
    Write-Host "Captura de verificacion en el flip $captureAt (dentro de la ventana; se excluye su entorno)."
}
if ($DryRun) { Write-Host 'Modo -DryRun: no se lanza el juego.' -ForegroundColor Yellow }

# ------------------------------------------------------------------- pasadas

$failures = 0
$runDirs = @()

for ($index = 1; $index -le $Repeat; $index++) {
    $name = 'run{0}' -f $index
    $run = Join-Path $out $name
    $gamedata = Join-Path $run 'gamedata'
    $profile = Join-Path $run 'profile'
    if (-not $DryRun) {
        New-Item -ItemType Directory -Force -Path $gamedata | Out-Null
        Copy-Item -LiteralPath $baselineHdd -Destination (Join-Path $gamedata 'dev_hdd0') -Recurse -Force
        New-Item -ItemType Directory -Force -Path $profile | Out-Null
    }

    Clear-BenchEnvironment
    $env:LOCALAPPDATA = $profile
    $playerConfig = ''
    if (Test-Path -LiteralPath $userPlayerConfig) {
        # Misma configuracion de mando que la grabacion; el bench solo fija
        # las variables de medida, que tienen prioridad sobre player.ini.
        $playerConfig = $userPlayerConfig
    }

    $values = @{
        PS3_VFS_ROOT        = Join-Path $root 'game'
        PS3_TITLE           = 'Bakugan: Battle Brawlers'
        PS3_GAMEDATA_ROOT   = $gamedata
        PS3_VERBOSE         = '0'
        PS3_INTERNAL        = '720'
        PS3_OUTPUT          = '720p'
        PS3_FSR             = 'off'
        PS3_AA              = $AA
        PS3_FPS_CAP         = '30'
        PS3_FRAME_GEN       = 'off'
        PS3_WINDOW_MODE     = 'windowed'
        PS3_WINDOW_MONITOR  = 'primary'
        PS3_SHADERCACHE     = $cache
        PAD_REPLAY          = (Resolve-Path -LiteralPath $padPath).Path
        PAD_CLOCK           = 'flips'
        PERF                = '1'
        FRAME_METRICS       = '1'
        FRAME_TIMES         = (Join-Path $run 'frames.bin')
        BAKUGAN_BOOT_REPORT = (Join-Path $run 'boot.txt')
        BAKUGAN_AV_SYNC_DEBUG = '1'
    }
    if ($SaveData) {
        $values['PS3_SAVEDATA_CHOICE'] = $SaveData
        $values['PS3_SAVEDATA_UI'] = '0'
    }
    if ($playerConfig) { $values['PS3_PLAYER_CONFIG'] = $playerConfig }
    if ($captureAt -gt 0) {
        $values['RSX_CAP_FLIP'] = "$captureAt"
        $values['RSX_CAP_TRIGGER'] = (Join-Path $run 'capture.trigger')
        $values['RSX_CAP_DIR'] = (Join-Path $run 'captures')
    }
    foreach ($pair in $Set) {
        $key, $value = $pair -split '=', 2
        if (-not $key) { continue }
        $values[$key] = $value
    }
    Set-BenchEnvironment $values

    $stdout = Join-Path $run 'stdout.log'
    $stderr = Join-Path $run 'stderr.log'
    $runDirs += $run

    if ($DryRun) {
        Write-Host ""
        Write-Host "[$name] entorno que se usaria:" -ForegroundColor Cyan
        foreach ($key in ($values.Keys | Sort-Object)) {
            Write-Host ("  {0}={1}" -f $key, $values[$key])
        }
        continue
    }

    Write-Host ""
    Write-Host "[$name] lanzando el juego..." -ForegroundColor Cyan
    $started = Get-Date
    $proc = Start-Process -FilePath $exe -ArgumentList "`"$elf`"" -PassThru `
                          -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    $deadline = (Get-Date).AddSeconds($TimeoutSec)
    $done = $false
    while (-not $proc.HasExited) {
        Start-Sleep -Milliseconds 500
        if (-not $done -and (Test-Path -LiteralPath $stdout)) {
            $text = Get-Content -LiteralPath $stdout -Raw -ErrorAction SilentlyContinue
            if ($text -and $text.Contains('PAD_REPLAY done')) { $done = $true; break }
        }
        if ((Get-Date) -gt $deadline) {
            Write-Warning "[$name] timeout de $TimeoutSec s sin 'PAD_REPLAY done'."
            $failures++
            break
        }
    }

    if ($done) {
        if ($PostSeconds -gt 0) {
            # Deja completarse el lote de 120 muestras de FRAME_TIMES.
            Start-Sleep -Seconds $PostSeconds
        }
    }

    if (-not $proc.HasExited) {
        $proc.Refresh()
        if ($proc.MainWindowHandle -ne 0) {
            $null = $proc.CloseMainWindow()
        } else {
            Write-Warning "[$name] la ventana ya no existe; esperando la salida del proceso."
        }
        if (-not $proc.WaitForExit(20000)) {
            Write-Warning "[$name] el proceso no termino; cierralo con Alt+F4 y repite."
            $failures++
        }
    }

    $elapsed = [int]((Get-Date) - $started).TotalSeconds
    $exitCode = if ($proc.HasExited) { $proc.ExitCode } else { 'n/a' }
    Write-Host ("[{0}] fin: done={1} exit={2} {3}s" -f $name, $done, $exitCode, $elapsed) `
        -ForegroundColor $(if ($done) { 'Green' } else { 'Yellow' })
}

if ($DryRun) {
    Write-Host ""
    Write-Host "DryRun OK: $Repeat pasada(s) validada(s)." -ForegroundColor Green
    exit 0
}

# ------------------------------------------------------------------- resumen

$parserArgs = @($parser, '--battle-seconds', "$BattleSeconds",
                '--guard-seconds', "$GuardSeconds")
if ($captureAt -gt 0) {
    $parserArgs += @('--capture-flip', "$captureAt", '--capture-guard-seconds', '1')
}
$parserArgs += @('--out', $out)
foreach ($dir in $runDirs) { $parserArgs += @('--run', $dir) }

Write-Host ""
Write-Host "Analizando $($runDirs.Count) pasada(s)..." -ForegroundColor Cyan
& $python @parserArgs
$parserCode = $LASTEXITCODE
if ($parserCode -ne 0) { $failures++ }

$summary = Join-Path $out 'summary.md'
Write-Host ""
if (Test-Path -LiteralPath $summary) {
    Write-Host "Summary: $summary" -ForegroundColor Green
} else {
    Write-Host "No se genero summary.md; revisa los logs en $out" -ForegroundColor Red
}

if ($failures -gt 0) { exit 2 }
exit 0
