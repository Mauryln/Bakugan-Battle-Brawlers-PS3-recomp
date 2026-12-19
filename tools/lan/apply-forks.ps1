[CmdletBinding()]
param(
    [string]$Root,
    [switch]$CheckOnly
)
$ErrorActionPreference = 'Stop'
if (!$Root) { $Root = Join-Path $PSScriptRoot '..\..\..\bakugan-ipc-upstream' }
$pins = [ordered]@{
    'Sunshine' = '30662b32a06664afcef4a06b81cb0cbc7593e9d7'
    'moonlight-qt' = '1217353479202acfb12f33d4021fa7beea32ac8a'
    'moonlight-qt/moonlight-common-c/moonlight-common-c' = 'bf0fe07b3df9b1250c9627bbebe18c30c7b5118b'
}
$pending = @()
foreach ($project in $pins.Keys) {
    $dir = (Resolve-Path (Join-Path $Root $project)).Path
    $patch = Join-Path $PSScriptRoot ('patches\' + (Split-Path $dir -Leaf) + '.patch')
    $head = git -C $dir rev-parse HEAD
    if ($LASTEXITCODE -or $head -ne $pins[$project]) { throw "Wrong revision in $dir" }
    git -C $dir apply --reverse --check -q $patch
    if (!$LASTEXITCODE) {
        Write-Output "$project OK"
        continue
    }
    if ($CheckOnly) { throw "Missing patch in $dir" }
    git -C $dir diff --quiet --ignore-submodules=all HEAD --
    if ($LASTEXITCODE) { throw "Local changes in $dir" }
    git -C $dir apply --check $patch
    if ($LASTEXITCODE) { throw "Cannot apply $patch" }
    $pending += @{Dir=$dir; Patch=$patch}
}
foreach ($item in $pending) {
    git -C $item.Dir apply $item.Patch
    if ($LASTEXITCODE) { throw "Failed to apply $($item.Patch)" }
    git -C $item.Dir apply --reverse --check $item.Patch
    if ($LASTEXITCODE) { throw "Verification failed for $($item.Patch)" }
}
