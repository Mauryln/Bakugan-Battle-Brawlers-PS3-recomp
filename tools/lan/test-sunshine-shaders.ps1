# No game or capture. Test the real private executable without moving its assets.
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$fork = if ($env:BAKUGAN_FORK_ROOT) { $env:BAKUGAN_FORK_ROOT } else {
    (Resolve-Path (Join-Path $root '..\bakugan-ipc-upstream')).Path
}
$relative = 'Sunshine\cmake-build-bakugan'
$source = Join-Path $fork "$relative\sunshine.exe"
$test = Join-Path $root 'bakugan-recomp\build\OnlineLobbyTest.exe'
$workspace = Join-Path $root ('diagnostics\shader-test-' + [guid]::NewGuid().ToString('N'))
$bin = Join-Path $workspace $relative
$link = Join-Path $bin 'sunshine.exe'
$oldRoot = $env:BAKUGAN_FORK_ROOT
$oldVerbose = $env:PS3_VERBOSE
try {
    $env:PS3_VERBOSE = '0'
    New-Item -ItemType Directory -Path $bin -Force | Out-Null
    # NTFS hard link in an empty directory, on the same volume as the fork.
    New-Item -ItemType HardLink -Path $link -Target $source | Out-Null
    $env:BAKUGAN_FORK_ROOT = $workspace
    $check = Start-Process -FilePath $test -ArgumentList '--fork-check' -NoNewWindow -Wait -PassThru -RedirectStandardError "$workspace\result.txt"
    if (!$check.ExitCode -or !(Select-String -LiteralPath "$workspace\result.txt" -Pattern '^Private fork check: exit 20$' -Quiet)) {
        Get-Content -LiteralPath "$workspace\result.txt"
        throw 'Expected clean DXGI initialization failure (20)'
    }
    Write-Host 'PASS: missing shader tree rejected before encoder probing (exit 20)'
    $env:BAKUGAN_FORK_ROOT = $fork
    & $test --fork-check
    if ($LASTEXITCODE) { throw 'Private host did not recover with the normal shader tree' }
} finally {
    $env:BAKUGAN_FORK_ROOT = $oldRoot
    $env:PS3_VERBOSE = $oldVerbose
    foreach ($path in @($link, "$workspace\result.txt", $bin, "$workspace\Sunshine", $workspace)) {
        if (Test-Path -LiteralPath $path -PathType Leaf) { [IO.File]::Delete($path) }
        elseif (Test-Path -LiteralPath $path -PathType Container) { [IO.Directory]::Delete($path, $false) }
    }
}
