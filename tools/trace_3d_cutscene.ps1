<#
.SYNOPSIS
    Compara una cinematica 3D a 30 FPS base con Frame Generation FSR 3.1.
.DESCRIPTION
    Ejecuta Cold, llega manualmente a la escena y cierra con Alt+F4.
    Ejecuta el comando Warm que se imprime al cerrar y repite la misma escena.
    Ambas pasadas escriben en diagnostics y usan el perfil de juego habitual.
    Cold -Dxc selecciona DXC para pares VS/PS y conserva el modo para Warm.
    Cold -DumpVsHash captura el HLSL de un shader por su ID arg= de la traza vs-compile.
    VerifyBattleTransition comprueba cine 3D a 30 y regreso a FSR 3.1 en batalla.
    CaptureShadows desactiva el pack HD para esta pasada y captura un cuadro RSX con F8.
    CaptureShadows -NativeResolution usa 720p interno y el mapa RSX de sombras a su tamano original.
    CaptureShadows -ExpandStrips dibuja las tiras como listas de triangulos para la comparacion.
    CaptureShadows -CheckVertices compara los atributos de vertices con la lectura de referencia.
#>
[CmdletBinding(DefaultParameterSetName = 'Cold')]
param(
    [Parameter(Mandatory, ParameterSetName = 'Cold')]
    [switch]$Cold,

    [Parameter(ParameterSetName = 'Cold')]
    [uint32]$DumpVsHash,

    [Parameter(ParameterSetName = 'Cold')]
    [switch]$Dxc,

    [Parameter(Mandatory, ParameterSetName = 'Warm')]
    [ValidatePattern('^\d{8}-\d{9}-[0-9a-f]{8}$')]
    [string]$Warm,

    [switch]$VerifyBattleTransition,

    [switch]$CaptureShadows,

    [switch]$ExpandStrips,

    [switch]$CheckVertices,

    [switch]$NativeResolution
)

function Test-CutsceneBattleTransition([string]$LogPath) {
    $inCutscene = $false
    $cutsceneWindows = 0
    $cutsceneAt30 = 0
    $leftVerifiedCutscene = $false
    $inBattle = $false
    $battleWindows = 0
    $passed = $false
    $invalidCutscene = $false
    $culture = [Globalization.CultureInfo]::InvariantCulture
    foreach ($line in [IO.File]::ReadLines($LogPath)) {
        if ($line -match '^\[CUTSCENE\] enter\b') {
            $inCutscene = $true
            $cutsceneWindows = $cutsceneAt30 = $battleWindows = 0
            $leftVerifiedCutscene = $inBattle = $false
            if ($line -notmatch '\bbase_cap=30\b') { $invalidCutscene = $true }
        } elseif ($line -match '^\[CUTSCENE\] leave\b' -and $inCutscene) {
            $inCutscene = $false
            $leftVerifiedCutscene = $cutsceneAt30 -ge 2
        } elseif ($line -match '^\[input\] context \S+ -> (\w+) flip=\d+') {
            if ($Matches[1] -match '^(aiming|rolling|power_throw|power_battle|shooting_battle|sync_battle|battle_card|bakugan_tray)$') {
                $inBattle = $leftVerifiedCutscene -and -not $inCutscene
            } elseif ($Matches[1] -in @('menu', 'arena_card')) {
                $inBattle = $false
                $battleWindows = 0
            }
        } elseif ($line -match '^\[AVSYNC\]\[PACE\].*real_fps=([\d.]+) est_pres_fps=([\d.]+) fg_disp=(\d+).*interp=([01])\b') {
            $native = [double]::Parse($Matches[1], $culture)
            $presented = [double]::Parse($Matches[2], $culture)
            $generated = [int]$Matches[3]
            $interpolated = $Matches[4] -eq '1'
            if ($inCutscene) {
                # The first one-second window can still contain the previous scene.
                $cutsceneWindows++
                if ($cutsceneWindows -le 1) { continue }
                if ($interpolated -or $generated -gt 0 -or $native -gt 32 -or $presented -gt 32) {
                    $invalidCutscene = $true
                } elseif ($native -ge 28 -and $presented -ge 28) {
                    $cutsceneAt30++
                }
            } elseif ($inBattle) {
                if ($interpolated -and $generated -gt 0 -and $native -ge 28 -and $native -le 32 -and
                    $presented -ge 57 -and $presented -le 63) {
                    $battleWindows++
                    if ($battleWindows -ge 3) { $passed = $true }
                } else {
                    $battleWindows = 0
                }
            }
        }
    }
    if ($invalidCutscene) {
        Write-Warning 'Prueba fallida: se detecto una cinematica 3D sin limite de 30 o con interpolacion activa.'
    } elseif ($passed) {
        Write-Host 'PASS: cinematica 3D a 30 FPS sin interpolacion y batalla con FSR 3.1 cerca de 60 FPS visuales durante tres ventanas consecutivas.'
    } else {
        Write-Warning 'Prueba incompleta: falta una salida de cinematica a 30 seguida de tres ventanas de batalla cerca de 60 FPS.'
    }
}

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $root 'bakugan-recomp/build/BakuganRecomp.exe'
$game = Join-Path $root 'game'
$elf = Join-Path $game 'PS3_GAME/USRDIR/EBOOT.elf'
foreach ($path in @($exe, $elf)) {
    if (-not (Test-Path -LiteralPath $path -PathType Leaf)) { throw "Falta $path" }
}
if (Get-Process -Name 'BakuganRecomp', 'BakuganRecomp-US' -ErrorAction SilentlyContinue) {
    throw 'Cierra el juego con Alt+F4 antes de iniciar otra pasada.'
}

$stage = if ($Cold) { 'cold' } else { 'warm' }
$stamp = Get-Date -Format 'yyyyMMdd-HHmmssfff'
$session = if ($Cold) { "$stamp-$([guid]::NewGuid().ToString('N').Substring(0, 8))" } else { $Warm }
$sessionRoot = Join-Path $root "diagnostics/avsync-3d/$session"
$cache = Join-Path $sessionRoot 'shadercache'
$ready = Join-Path $sessionRoot 'cold-build.sha256'
if (-not $Cold -and -not (Test-Path -LiteralPath $ready -PathType Leaf)) {
    $ready = Join-Path $sessionRoot 'seeded-build.sha256'
}
$compilerMarker = Join-Path $sessionRoot 'dxc-path.txt'
$buildHash = (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash
if ($cache.Length -ge 200) { throw "Ruta demasiado larga para la cache D3D12: $cache" }
$dxcPath = $null
if ($Cold) {
    if ($Dxc) {
        $bin = Split-Path -Parent $exe
        $dxcPath = Join-Path $bin 'dxcompiler.dll'
        if (-not (Test-Path -LiteralPath $dxcPath -PathType Leaf) -or
            -not (Test-Path -LiteralPath (Join-Path $bin 'dxil.dll') -PathType Leaf)) {
            $sdk = Join-Path ${env:ProgramFiles(x86)} 'Windows Kits/10/bin'
            $sdkVersion = Get-ChildItem -LiteralPath $sdk -Directory -ErrorAction SilentlyContinue |
                Where-Object {
                    $_.Name -match '^\d+\.\d+\.\d+\.\d+$' -and
                    (Test-Path -LiteralPath (Join-Path $_.FullName 'x64/dxcompiler.dll') -PathType Leaf) -and
                    (Test-Path -LiteralPath (Join-Path $_.FullName 'x64/dxil.dll') -PathType Leaf)
                } | Sort-Object { [version]$_.Name } -Descending | Select-Object -First 1
            if (-not $sdkVersion) { throw 'No se encontro DXC x64 en el Windows SDK.' }
            $dxcPath = Join-Path $sdkVersion.FullName 'x64/dxcompiler.dll'
        }
    }
    New-Item -ItemType Directory -Path $cache | Out-Null
    if ($dxcPath) { Set-Content -LiteralPath $compilerMarker -Value $dxcPath -Encoding UTF8 }
} else {
    if (-not (Test-Path -LiteralPath $ready -PathType Leaf)) {
        throw 'La pasada Cold de esta sesion no termino con una cache lista.'
    }
    if ((Get-Content -LiteralPath $ready -Raw).Trim() -ne $buildHash) {
        throw 'El ejecutable cambio desde la pasada Cold. Inicia una nueva sesion.'
    }
    if (-not (Get-ChildItem -LiteralPath $cache -Filter '*.cache' -File | Where-Object Length -gt 0)) {
        throw 'La cache de shaders de esta sesion esta vacia. Repite Cold.'
    }
    if (Test-Path -LiteralPath $compilerMarker -PathType Leaf) {
        $dxcPath = (Get-Content -LiteralPath $compilerMarker -Raw -Encoding UTF8).Trim()
        if (-not (Test-Path -LiteralPath $dxcPath -PathType Leaf)) {
            throw 'El DXC de esta sesion ya no esta disponible.'
        }
    }
}

$logs = Join-Path $sessionRoot "$stage-$stamp"
New-Item -ItemType Directory -Path $logs | Out-Null
$settings = [ordered]@{
    PS3_VFS_ROOT = $game
    PS3_SHADERCACHE = $cache
    PS3_FRAME_GEN = 'fsr3'
    PS3_FPS_CAP = '30'
    PS3_INTERNAL = '720'
    PS3_TICK_HZ = $null
    PS3_VERBOSE = '0'
    BAKUGAN_AV_SYNC_DEBUG = '3d'
    RSX_STALL_TRACE = '1'
    RSX_DXC_PATH = if ($dxcPath) { $dxcPath } else { 'off' }
    RSX_VS_DUMP_HASH = if ($PSBoundParameters.ContainsKey('DumpVsHash')) { [string]$DumpVsHash } else { $null }
    RSX_VS_DUMP_PATH = if ($PSBoundParameters.ContainsKey('DumpVsHash')) { Join-Path $logs "vs-$DumpVsHash.hlsl" } else { $null }
    AUDIO_RATE = '1'
    AUDIO_TRACE = (Join-Path $logs 'audio.bin')
    FRAME_TIMES = (Join-Path $logs 'frames.bin')
    BAKUGAN_BOOT_REPORT = (Join-Path $logs 'boot.txt')
}
if ($VerifyBattleTransition) { $settings['BAKUGAN_INPUT_TRACE'] = '1' }
if ($CaptureShadows) {
    $captureDir = Join-Path $logs 'rsx'
    $captureTrigger = Join-Path $logs 'capture.trigger'
    $captureResolution = if ($NativeResolution) { '720p' } else { '2160p' }
    $settings['PS3_HD_TEX'] = '0'
    $settings['PS3_RENDER_RESOLUTION'] = $captureResolution
    $settings['PS3_RENDER_SCALE'] = $null
    $settings['PS3_SCENE_SCALE'] = $null
    $settings['RSX_NATIVE_STRIPS'] = if ($ExpandStrips) { '0' } else { '1' }
    $settings['VPCHK'] = if ($CheckVertices) { '1' } else { $null }
    $settings['RSX_CAP'] = $null
    $settings['RSX_CAP_DIR'] = $captureDir
    $settings['RSX_CAP_TRIGGER'] = $captureTrigger
    if (-not ('BakuganShadowCaptureKey' -as [type])) {
        Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;

public static class BakuganShadowCaptureKey
{
    [DllImport("user32.dll")] private static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr window, out uint process);
    [DllImport("user32.dll")] private static extern short GetAsyncKeyState(int key);

    public static bool IsDown(int gameProcess)
    {
        const int F8 = 0x77;
        uint foreground;
        return GetWindowThreadProcessId(GetForegroundWindow(), out foreground) != 0 &&
            foreground == gameProcess && (GetAsyncKeyState(F8) & 0x8000) != 0;
    }
}
'@
    }
}
foreach ($name in @('PAD_RECORD', 'PAD_REPLAY', 'PAD_FILE', 'PAD_AUTOPRESS', 'PAD_SCRIPT', 'PAD_STICK',
                    'PAD_SWEEP', 'PAD_CLOCK', 'AUDIO_DEBUG', 'AUDIO_WAV', 'AUDIO_PRODUCER_TRACE')) {
    $settings[$name] = $null
}
$previous = @{}
try {
    foreach ($entry in $settings.GetEnumerator()) {
        $previous[$entry.Key] = [Environment]::GetEnvironmentVariable($entry.Key, 'Process')
        [Environment]::SetEnvironmentVariable($entry.Key, $entry.Value, 'Process')
    }
    $compiler = if ($dxcPath) { 'DXC con respaldo FXC' } else { 'FXC' }
    Write-Host "Pasada $stage con FSR 3.1 y $compiler. Logs: $logs"
    if ($CaptureShadows) {
        if ($ExpandStrips) { Write-Host 'Comparacion con tiras expandidas a triangulos.' }
        if ($CheckVertices) { Write-Host 'VPCHK activo para verificar los atributos de vertices.' }
        Write-Host "Pack HD apagado, render interno $captureResolution. Pulsa F8 en el mismo plano de la fuente, aunque ya no se vean los cortes. Espera a que vuelva a moverse la imagen y cierra con Alt+F4."
    } elseif ($VerifyBattleTransition) {
        Write-Host 'Deja terminar la cinematica 3D. Entra en batalla, apunta con teclado y raton y juega al menos 10 segundos antes de cerrar con Alt+F4.'
    } else {
        Write-Host 'Reproduce la cinematica 3D y cierra con Alt+F4 para guardar la cache y las trazas.'
    }
    $launch = @{
        FilePath = $exe
        ArgumentList = ('"{0}"' -f $elf)
        WorkingDirectory = $root
        PassThru = $true
        RedirectStandardOutput = (Join-Path $logs 'stdout.log')
        RedirectStandardError = (Join-Path $logs 'stderr.log')
    }
    if ($CaptureShadows) {
        $process = Start-Process @launch
        # Pin the process handle before polling so PowerShell 5.1 can read its exit code.
        $null = $process.Handle
        $wasDown = $false
        while (-not $process.WaitForExit(15)) {
            $down = [BakuganShadowCaptureKey]::IsDown($process.Id)
            if ($down -and -not $wasDown -and -not (Test-Path -LiteralPath $captureTrigger)) {
                [IO.File]::WriteAllBytes($captureTrigger, [byte[]]@())
                Write-Host 'Captura RSX solicitada.'
            }
            $wasDown = $down
        }
    } else {
        $process = Start-Process @launch -Wait
    }
    $exitCode = $process.ExitCode
    if ($null -eq $exitCode) { throw "PowerShell no recupero el codigo de salida. Logs: $logs" }
    if ($exitCode -ne 0) { throw "El juego salio con codigo $exitCode. Logs: $logs" }
} finally {
    foreach ($name in $previous.Keys) {
        [Environment]::SetEnvironmentVariable($name, $previous[$name], 'Process')
    }
}

if ($VerifyBattleTransition) {
    Test-CutsceneBattleTransition (Join-Path $logs 'stderr.log')
}
if ($CaptureShadows) {
    $captures = @(Get-ChildItem -LiteralPath $captureDir -Directory -ErrorAction SilentlyContinue |
        Where-Object {
            (Test-Path -LiteralPath (Join-Path $_.FullName 'manifest.txt') -PathType Leaf) -and
            (Get-ChildItem -LiteralPath $_.FullName -Filter 'depth_*.bmp' -File | Where-Object Length -gt 54)
        })
    if ($captures) {
        $captures | ForEach-Object { Write-Host "Captura RSX con profundidad: $($_.FullName)" }
    } else {
        Write-Warning "No se guardo una captura RSX con profundidad. Logs: $logs"
    }
    if ($CheckVertices) {
        $stderr = Join-Path $logs 'stderr.log'
        if (Select-String -LiteralPath $stderr -Pattern '^\[VPCHK\] MISMATCH' -Quiet) {
            Write-Warning "VPCHK detecto atributos diferentes. Revisa $stderr"
        } else {
            $last = Select-String -LiteralPath $stderr -Pattern '^\[VPCHK\] OK .* byte-identical' | Select-Object -Last 1
            if ($last) {
                Write-Host $last.Line
            } else {
                Write-Warning "VPCHK no registro un lote de comparaciones. Revisa $stderr"
            }
        }
    }
}

if ($Cold) {
    if (-not (Get-ChildItem -LiteralPath $cache -Filter '*.cache' -File | Where-Object Length -gt 0)) {
        throw "La pasada Cold no guardo shaders. Logs: $logs"
    }
    Set-Content -LiteralPath $ready -Value $buildHash -Encoding Ascii
    if ($PSBoundParameters.ContainsKey('DumpVsHash')) {
        $dump = Get-Item -LiteralPath $settings.RSX_VS_DUMP_PATH -ErrorAction SilentlyContinue
        if ($dump -and $dump.Length -gt 0) {
            Write-Host "Shader capturado: $($dump.FullName)"
        } else {
            Write-Warning "No se capturo el shader $DumpVsHash. Revisa stderr.log de esta pasada."
        }
    } else {
        Write-Host "Repite la escena con: .\tools\trace_3d_cutscene.ps1 -Warm $session"
    }
}
