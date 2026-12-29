<#
    Single-run Mega Performance & ETW/WPR CPU Profiler for BakuganRecomp.
    Runs BakuganRecomp.exe visibly on the user's real desktop (NEVER hidden/WinSta0),
    captures PERF + RSX_STALL_TRACE + FRAME_METRICS + FRAME_TIMES + WPR CPU ETW trace
    (SampledProfile + StackWalk), symbolizes against BakuganRecomp.pdb, and writes ONE
    unified mega_profile_audit.log.

    Requires an elevated PowerShell (Run as Administrator) for wpr.exe.
#>
param(
    [string]$Tag = "ppu-wpr",
    [ValidateSet(720, 1080, 1440, 2160)]
    [int]$Resolution = 720,
    [ValidateSet('Auto', 'Native', '720p', '1080p', '1440p', '2160p')]
    [string]$Output = '1080p',
    [ValidateSet('0', '30', '60', '90', '120', 'monitor')]
    [string]$FpsCap = '30',
    [int]$DurationSec = 20,
    [switch]$ColdCache
)

$ErrorActionPreference = 'Stop'

# Check elevation for wpr.exe
$isAdmin = ([Security.Principal.WindowsPrincipal] [Security.Principal.WindowsIdentity]::GetCurrent()).IsInRole(
    [Security.Principal.WindowsBuiltInRole]::Administrator)
if (-not $isAdmin) {
    throw "wpr.exe requiere permisos de Administrador. Abre PowerShell como Administrador y vuelve a ejecutar este comando."
}

$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $root "bakugan-recomp\build\BakuganRecomp.exe"
$pdb = Join-Path $root "bakugan-recomp\build\BakuganRecomp.pdb"
$elf = Join-Path $root "game\PS3_GAME\USRDIR\EBOOT.elf"
$analyzer = Join-Path $root "tools\analyze_etw_ppu.exe"

if (-not (Test-Path $exe)) { throw "Falta $exe." }
if (-not (Test-Path $pdb)) { throw "Falta $pdb. Recompila/relinka BakuganRecomp.exe con PDB primero." }
if (-not (Test-Path $elf)) { throw "Falta $elf." }
if (-not (Test-Path $analyzer)) { throw "Falta $analyzer." }

if (Get-Process BakuganRecomp -ErrorAction SilentlyContinue) {
    throw "Ya hay una instancia de BakuganRecomp abierta. Cierrala normalmente antes de empezar."
}

$stamp = (Get-Date).ToUniversalTime().ToString('yyyyMMddTHHmmssZ')
$runDir = Join-Path $root "diagnostics\wpr-ppu-$Tag-$stamp"
New-Item -ItemType Directory -Force -Path $runDir | Out-Null

$stdout = Join-Path $runDir "stdout.log"
$stderr = Join-Path $runDir "stderr.log"
$framesBin = Join-Path $runDir "frames.bin"
$etlPath = Join-Path $runDir "ppu_battle.etl"
$etwReport = Join-Path $runDir "ppu_profile_report.txt"
$megaLog = Join-Path $runDir "mega_profile_audit.log"

$env:PS3_VFS_ROOT = Join-Path $root "game"
$env:PS3_TITLE = "Bakugan: Battle Brawlers [WPR MEGA-AUDIT: $Tag]"
$env:PS3_INTERNAL = '720'
$env:PS3_RENDER_SCALE = $null
$env:PS3_RENDER_RESOLUTION = "${Resolution}p"
$env:PS3_OUTPUT = $Output
$env:PS3_FPS_CAP = if ($FpsCap -ne '0') { $FpsCap } else { $null }
$env:PS3_WINDOW_MODE = 'windowed'
$env:PS3_WINDOW_MONITOR = 'primary'

foreach ($name in @('PAD_RECORD', 'PAD_REPLAY', 'PAD_FILE', 'PAD_AUTOPRESS',
                    'PAD_SCRIPT', 'PAD_STICK', 'PAD_SWEEP', 'PAD_CLOCK',
                    'PS3_SAVEDATA_CHOICE', 'PS3_SAVEDATA_UI')) {
    Remove-Item -LiteralPath "Env:$name" -ErrorAction SilentlyContinue
}

# Full single-pass telemetry (PS3_VERBOSE=0 is mandatory!)
$env:PS3_VERBOSE = '0'
$env:PERF = '1'
$env:RSX_STALL_TRACE = '1'
$env:FRAME_METRICS = '1'
$env:FRAME_TIMES = $framesBin

if ($ColdCache) {
    $cacheDir = Join-Path $runDir "cold_shadercache"
    New-Item -ItemType Directory -Force -Path $cacheDir | Out-Null
    $env:PS3_SHADERCACHE = $cacheDir
} else {
    Remove-Item -LiteralPath "Env:PS3_SHADERCACHE" -ErrorAction SilentlyContinue
}

Write-Host "==================================================================" -ForegroundColor Cyan
Write-Host " Bakugan MEGA-AUDIT + WPR/ETW CPU Profiler [$Tag]" -ForegroundColor Cyan
Write-Host " Internal: ${Resolution}p | Output: $Output | FPS cap: $FpsCap | WPR: ${DurationSec}s"
Write-Host " Cache: $(if ($ColdCache) { 'COLD' } else { 'WARM (perfil real)' })"
Write-Host " Mega-log unico: $megaLog"
Write-Host "==================================================================" -ForegroundColor Cyan
Write-Host ""
Write-Host "1) Se va a abrir el juego visible en tu escritorio." -ForegroundColor Yellow
Write-Host "2) Entra a la arena mas pesada con 4 luchadores y deja la camara quieta." -ForegroundColor Yellow
Write-Host "3) Cuando estes listo en batalla, vuelve a esta consola y pulsa ENTER." -ForegroundColor Yellow
Write-Host ""

$proc = Start-Process -FilePath $exe -ArgumentList "`"$elf`"" -PassThru `
                      -RedirectStandardOutput $stdout -RedirectStandardError $stderr
$gamePid = $proc.Id
Write-Host "BakuganRecomp.exe lanzado (PID=$gamePid)." -ForegroundColor Green

Read-Host "Pulsa ENTER cuando estes en la batalla de 4 luchadores con la camara quieta"

if ($proc.HasExited) {
    throw "BakuganRecomp.exe se cerro antes de iniciar la captura WPR."
}

# Cancel any stale WPR session just in case (without tripping PS5.1 ErrorActionPreference=Stop)
cmd /c "wpr.exe -cancel >nul 2>&1"

Write-Host "Iniciando captura WPR CPU (SampledProfile + StackWalk) durante $DurationSec segundos..." -ForegroundColor Cyan
$prevEap = $ErrorActionPreference
$ErrorActionPreference = 'Continue'
$wprStartOut = & wpr.exe -start CPU -filemode 2>&1
$wprStartCode = $LASTEXITCODE
$ErrorActionPreference = $prevEap
if ($wprStartCode -ne 0) {
    throw "wpr.exe -start CPU fallo con codigo $wprStartCode : $wprStartOut"
}

try {
    for ($s = $DurationSec; $s -gt 0; $s--) {
        Write-Host -NoNewline "`rCapturando ETW... ${s}s restantes (manten la camara quieta)   "
        Start-Sleep -Seconds 1
    }
    Write-Host "`rDeteniendo WPR y guardando $etlPath...                         " -ForegroundColor Cyan
    $prevEap = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    $wprStopOut = & wpr.exe -stop $etlPath 2>&1
    $wprStopCode = $LASTEXITCODE
    $ErrorActionPreference = $prevEap
    if ($wprStopCode -ne 0) {
        throw "wpr.exe -stop fallo con codigo $wprStopCode : $wprStopOut"
    }
} catch {
    cmd /c "wpr.exe -cancel >nul 2>&1"
    throw
}

Write-Host "Captura WPR completada! Ahora cierra el juego normalmente (Alt+F4 o X)." -ForegroundColor Green
$proc.WaitForExit()
$code = [uint32]$proc.ExitCode

# Extract main_ppu and frame_clock TIDs from stderr.log
$mainPpuTid = 0
$frameClockTid = 0
if (Test-Path $stderr) {
    $m1 = Select-String -LiteralPath $stderr -Pattern "\[main_ppu\] host tid=(\d+)" | Select-Object -First 1
    if ($m1) { $mainPpuTid = [uint32]$m1.Matches[0].Groups[1].Value }
    $m2 = Select-String -LiteralPath $stderr -Pattern "\[frame_clock\] host tid=(\d+)" | Select-Object -First 1
    if ($m2) { $frameClockTid = [uint32]$m2.Matches[0].Groups[1].Value }
}

Write-Host "Simbolizando ETW ($etlPath) con BakuganRecomp.pdb (PID=$gamePid, main_ppu=$mainPpuTid, frame_clock=$frameClockTid)..." -ForegroundColor Cyan
$anArgs = @("--etl", $etlPath, "--exe", $exe, "--pid", "$gamePid", "--top", "35")
if ($mainPpuTid -gt 0) { $anArgs += @("--main-ppu", "$mainPpuTid") }
if ($frameClockTid -gt 0) { $anArgs += @("--frame-clock", "$frameClockTid") }
& $analyzer @anArgs | Out-File -FilePath $etwReport -Encoding UTF8

# Parse frames.bin
$ftSummary = @()
if (Test-Path $framesBin) {
    $bytes = [System.IO.File]::ReadAllBytes($framesBin)
    if ($bytes.Length -ge 24) {
        $count = [int](($bytes.Length - 8) / 16)
        $vals = New-Object double[] $count
        $over33 = 0; $over50 = 0; $over100 = 0; $sum = 0.0
        for ($i = 0; $i -lt $count; $i++) {
            $v = [BitConverter]::ToDouble($bytes, 8 + $i * 16 + 8)
            $vals[$i] = $v
            $sum += $v
            if ($v -gt 33.333) { $over33++ }
            if ($v -gt 50.0) { $over50++ }
            if ($v -gt 100.0) { $over100++ }
        }
        [Array]::Sort($vals)
        $avg = if ($count -gt 0) { $sum / $count } else { 0.0 }
        $p50 = $vals[[int]($count * 0.50)]
        $p95 = $vals[[Math]::Min($count - 1, [int]($count * 0.95))]
        $p99 = $vals[[Math]::Min($count - 1, [int]($count * 0.99))]
        $max = $vals[$count - 1]
        $ftSummary = @(
            "=== FRAME_TIMES SUMMARY ($count frames) ===",
            ("avg={0:F2}ms ({1:F2} fps) | p50={2:F2}ms | p95={3:F2}ms | p99={4:F2}ms | max={5:F2}ms" -f $avg, $(if ($avg -gt 0) { 1000.0/$avg } else { 0 }), $p50, $p95, $p99, $max),
            (">33.33ms: {0} ({1:F1}%) | >50ms: {2} ({3:F1}%) | >100ms: {4} ({5:F1}%)" -f $over33, (100.0*$over33/$count), $over50, (100.0*$over50/$count), $over100, (100.0*$over100/$count)),
            ""
        )
    }
}

$exeHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $exe).Hash
$header = @(
    "=== BAKUGAN MEGA PERFORMANCE & ETW/WPR AUDIT ===",
    "Tag: $Tag | TimestampUTC: $stamp",
    "ExeSHA256: $exeHash",
    "PID: $gamePid | main_ppu_tid: $mainPpuTid | frame_clock_tid: $frameClockTid",
    "Internal: ${Resolution}p | Output: $Output | FpsCap: $FpsCap | WprDurationSec: $DurationSec | ColdCache: $ColdCache",
    "ExitCode: 0x{0:X8} ({1})" -f $code, $proc.ExitCode,
    ""
)

Set-Content -LiteralPath $megaLog -Value $header -Encoding UTF8
if ($ftSummary.Count -gt 0) { Add-Content -LiteralPath $megaLog -Value $ftSummary -Encoding UTF8 }
if (Test-Path $etwReport) {
    Get-Content -LiteralPath $etwReport | Add-Content -LiteralPath $megaLog -Encoding UTF8
}
Add-Content -LiteralPath $megaLog -Value "`n=== STDERR (PERF / GUEST_PERF / STALLS) ===" -Encoding UTF8
if (Test-Path $stderr) { Get-Content -LiteralPath $stderr | Add-Content -LiteralPath $megaLog -Encoding UTF8 }
Add-Content -LiteralPath $megaLog -Value "`n=== STDOUT ===" -Encoding UTF8
if (Test-Path $stdout) { Get-Content -LiteralPath $stdout | Add-Content -LiteralPath $megaLog -Encoding UTF8 }

Write-Host ""
$ftSummary | ForEach-Object { Write-Host $_ -ForegroundColor Green }
Write-Host ""
Write-Host "MEGA-LOG UNICO GUARDADO EN:" -ForegroundColor Cyan
Write-Host "  $megaLog" -ForegroundColor Yellow
exit $proc.ExitCode
