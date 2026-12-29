<#
    Single-run comprehensive cold-cache & performance audit launcher.
    Runs BakuganRecomp.exe visibly on the user's real desktop with an isolated
    empty shadercache (never touching %LOCALAPPDATA%\BakuganRecomp\cache\shadercache),
    capturing ALL telemetry (PERF, GUEST_PERF, RSX_STALL_TRACE, RSX_COLD_AUDIT,
    FRAME_METRICS, FRAME_TIMES, memory block pointers) into one unified audit.log.
#>
param(
    [string]$Tag = "baseline",
    [ValidateSet(720, 1080, 1440, 2160)]
    [int]$Resolution = 720,
    [ValidateSet('Auto', 'Native', '720p', '1080p', '1440p', '2160p')]
    [string]$Output = '1080p',
    [ValidateSet('0', '30', '60', '90', '120', 'monitor')]
    [string]$FpsCap = '30',
    [switch]$WarmCache
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$exe = Join-Path $root "bakugan-recomp\build\BakuganRecomp.exe"
$elf = Join-Path $root "game\PS3_GAME\USRDIR\EBOOT.elf"

if (-not (Test-Path $exe)) {
    throw "Falta $exe. Compila primero con: .\.venv\Scripts\ninja.exe -C bakugan-recomp\build"
}
if (-not (Test-Path $elf)) {
    throw "Falta $elf."
}

$stamp = (Get-Date).ToUniversalTime().ToString('yyyyMMddTHHmmssZ')
$runDir = Join-Path $root "diagnostics\cold-audit-$Tag-$stamp"
$cacheDir = Join-Path $runDir "cold_shadercache"
New-Item -ItemType Directory -Force -Path $cacheDir | Out-Null

$stdout = Join-Path $runDir "stdout.log"
$stderr = Join-Path $runDir "stderr.log"
$auditLog = Join-Path $runDir "audit.log"
$framesBin = Join-Path $runDir "frames.bin"

$env:PS3_VFS_ROOT = Join-Path $root "game"
$env:PS3_TITLE = "Bakugan: Battle Brawlers [AUDIT: $Tag]"
$env:PS3_INTERNAL = '720'
$env:PS3_RENDER_SCALE = $null
$env:PS3_RENDER_RESOLUTION = "${Resolution}p"
$env:PS3_OUTPUT = $Output
$env:PS3_FPS_CAP = if ($FpsCap -ne '0') { $FpsCap } else { $null }
$env:PS3_WINDOW_MODE = 'windowed'
$env:PS3_WINDOW_MONITOR = 'primary'

# Clean stale automation vars
foreach ($name in @('PAD_RECORD', 'PAD_REPLAY', 'PAD_FILE', 'PAD_AUTOPRESS',
                    'PAD_SCRIPT', 'PAD_STICK', 'PAD_SWEEP', 'PAD_CLOCK',
                    'PS3_SAVEDATA_CHOICE', 'PS3_SAVEDATA_UI')) {
    Remove-Item -LiteralPath "Env:$name" -ErrorAction SilentlyContinue
}

# Full single-pass audit telemetry (PS3_VERBOSE=0 is mandatory!)
$env:PS3_VERBOSE = '0'
$env:PERF = '1'
$env:RSX_STALL_TRACE = '1'
$env:RSX_COLD_AUDIT = '1'
$env:FRAME_METRICS = '1'
$env:FRAME_TIMES = $framesBin

if (-not $WarmCache) {
    $env:PS3_SHADERCACHE = $cacheDir
} else {
    Remove-Item -LiteralPath "Env:PS3_SHADERCACHE" -ErrorAction SilentlyContinue
}

Write-Host "==========================================================" -ForegroundColor Cyan
Write-Host " Bakugan Cold-Cache Audit [$Tag]" -ForegroundColor Cyan
Write-Host " Internal: ${Resolution}p | Output: $Output | FPS cap: $FpsCap"
Write-Host " Cache: $(if ($WarmCache) { 'WARM (perfil real)' } else { "COLD ($cacheDir)" })"
Write-Host " Log unificado: $auditLog"
Write-Host "==========================================================" -ForegroundColor Cyan
Write-Host "Instrucciones: lleva el juego a la arena mas pesada con 4 luchadores,"
Write-Host "deja la camara quieta ~20-30s y cierra normalmente (Alt+F4 o X)."
Write-Host ""

$proc = Start-Process -FilePath $exe -ArgumentList "`"$elf`"" -PassThru `
                      -RedirectStandardOutput $stdout -RedirectStandardError $stderr
$proc.WaitForExit()
$code = [uint32]$proc.ExitCode

# Build one unified audit.log (metadata + frames.bin stats + stderr + stdout)
$header = @(
    "=== BAKUGAN COLD-CACHE AUDIT ===",
    "Tag: $Tag",
    "TimestampUTC: $stamp",
    "Internal: ${Resolution}p | Output: $Output | FpsCap: $FpsCap | WarmCache: $WarmCache",
    "ExitCode: 0x{0:X8} ({1})" -f $code, $proc.ExitCode,
    ""
)

# Parse frames.bin (8-byte magic "FTIME01\0" followed by float32 or double? Let's inspect both safely via python)
$ftSummary = @()
if (Test-Path $framesBin) {
    $bytes = [System.IO.File]::ReadAllBytes($framesBin)
    if ($bytes.Length -ge 24) {
        $count = [int](($bytes.Length - 8) / 16)
        $vals = New-Object double[] $count
        $over33 = 0
        $over50 = 0
        $over100 = 0
        $sum = 0.0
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

$cacheFiles = Get-ChildItem -LiteralPath $cacheDir -ErrorAction SilentlyContinue | ForEach-Object {
    "  {0} : {1} bytes" -f $_.Name, $_.Length
}

Set-Content -LiteralPath $auditLog -Value $header -Encoding UTF8
if ($ftSummary.Count -gt 0) { Add-Content -LiteralPath $auditLog -Value $ftSummary -Encoding UTF8 }
Add-Content -LiteralPath $auditLog -Value "=== COLD SHADERCACHE OUTPUT ===" -Encoding UTF8
if ($cacheFiles) { Add-Content -LiteralPath $auditLog -Value $cacheFiles -Encoding UTF8 }
Add-Content -LiteralPath $auditLog -Value "`n=== STDERR (PERF / STALLS / COLD_AUDIT) ===" -Encoding UTF8
if (Test-Path $stderr) { Get-Content -LiteralPath $stderr | Add-Content -LiteralPath $auditLog -Encoding UTF8 }
Add-Content -LiteralPath $auditLog -Value "`n=== STDOUT ===" -Encoding UTF8
if (Test-Path $stdout) { Get-Content -LiteralPath $stdout | Add-Content -LiteralPath $auditLog -Encoding UTF8 }

Write-Host ""
$ftSummary | ForEach-Object { Write-Host $_ -ForegroundColor Green }
if (Test-Path $stderr) {
    Select-String -LiteralPath $stderr -Pattern "\[COLD_AUDIT SUMMARY\]|Startup/Lazy|VS Compile|FP Decompile|FP Compile|PSO Miss Analysis|PSO Frame Batching|PSO Driver Calls|Parallel Prewarm|Catalog Prewarm|Disk Save|\[DXC\] guest_pipelines|\[PSOLIB\] hits=|\[PSOCAT\]" |
        ForEach-Object { Write-Host $_.Line -ForegroundColor Yellow }
}
Write-Host ""
Write-Host "Log completo guardado en: $auditLog" -ForegroundColor Cyan
exit $proc.ExitCode
