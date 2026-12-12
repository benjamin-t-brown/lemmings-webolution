# Play the optimized clone build against a separate playtest save.
# Usage: .\scripts\Play-Clone.ps1                       (frontend, clone default)
#        .\scripts\Play-Clone.ps1 -Renderer gl          (OpenGL renderer)
#        .\scripts\Play-Clone.ps1 -Renderer gl -Profile (per-frame timings, level play only,
#                                                     appended to build/playtest/profile-gl.csv)
#        .\scripts\Play-Clone.ps1 -WorkingTree -Rebuild (the working tree instead, rebuilt first)
#
# By default it plays the last commit: scripts/playtest_src.py syncs build/playtest-src to
# HEAD and the release build there is brought up to date before every launch. The working
# tree can hold a queue worker's unreviewed edits and binaries, so it is opt-in.
#
# The clone saves under %LOCALAPPDATA%\LemmingsWebolution. Registered play tests
# assert that the normal save is untouched while they run, so playing on it during
# verification fails them. This points the clone at build/playtest/appdata instead;
# the first run copies the existing normal save there so progress carries over.
param(
    [switch]$WorkingTree,
    [switch]$Rebuild,
    [ValidateSet('software', 'gl', 'auto')]
    [string]$Renderer,
    [switch]$Profile
)

$Root = Split-Path -Parent $PSScriptRoot
$PlayData = Join-Path $Root 'build\playtest\appdata'
$PlaySave = Join-Path $PlayData 'LemmingsWebolution\SavedGame.dat'
$NormalSave = Join-Path $env:LOCALAPPDATA 'LemmingsWebolution\SavedGame.dat'
$Source = if ($WorkingTree) { '.' } else { 'build/playtest-src' }
$ExeRel = "$Source/build/cmake/gcc-release/webolution.exe"
$Exe = [IO.Path]::GetFullPath((Join-Path $Root $ExeRel))
$Build = $Rebuild -or -not $WorkingTree

# A running clone locks the exe, so the link step fails with Permission denied.
$Running = Get-Process webolution -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $Exe }
if ($Build -and $Running) {
    Write-Error "The clone is still running from $Source; close it and run again."
    exit 1
}

if (-not (Test-Path -LiteralPath $PlaySave)) {
    New-Item -ItemType Directory -Force (Split-Path -Parent $PlaySave) | Out-Null
    if (Test-Path -LiteralPath $NormalSave) { Copy-Item -LiteralPath $NormalSave -Destination $PlaySave }
}

Push-Location $Root
try {
    if (-not $WorkingTree) {
        python (Join-Path $PSScriptRoot 'playtest_src.py')
        if ($LASTEXITCODE -ne 0) { Write-Error "Syncing build/playtest-src failed (exit $LASTEXITCODE)."; exit $LASTEXITCODE }
    }
    if ($Build) {
        # Configure only once: re-running the preset rewrites the module dependency
        # files and rebuilds most objects. cmake --build reconfigures when CMake files change.
        $Configure = if (Test-Path -LiteralPath (Join-Path $Root "$Source/build/cmake/gcc-release/CMakeCache.txt")) { '' } else { 'cmake --preset gcc-release -DBUILD_TESTING=OFF > /dev/null && ' }
        & (Join-Path $PSScriptRoot 'Invoke-Ucrt64.ps1') "cd $Source && ${Configure}cmake --build build/cmake/gcc-release --target webolution -j 16"
        if ($LASTEXITCODE -ne 0) { Write-Error "Build failed (exit $LASTEXITCODE)."; exit $LASTEXITCODE }
    }
    if (-not (Test-Path -LiteralPath $Exe)) {
        Write-Error 'No release build yet; run with -WorkingTree -Rebuild.'
        exit 1
    }
    $env:LOCALAPPDATA = $PlayData
    # Every unfinished level stays enterable (yellow); only won levels show complete.
    $env:WEBOLUTION_UNLOCK_ALL = '1'
    $RendererOption = ''
    $ProfileName = 'auto'
    if ($Renderer) {
        $RendererOption = " --renderer $Renderer"
        $ProfileName = $Renderer
    }
    if ($Profile) { $env:WEBOLUTION_FRAME_PROFILE = Join-Path $Root "build\playtest\profile-$ProfileName.csv" }
    & (Join-Path $PSScriptRoot 'Invoke-Ucrt64.ps1') "$ExeRel --game-dir 'Lemmings Revolution'${RendererOption} --record build/playtest/replays"
} finally {
    $env:LOCALAPPDATA = Split-Path -Parent (Split-Path -Parent $NormalSave)
    Remove-Item Env:WEBOLUTION_UNLOCK_ALL -ErrorAction SilentlyContinue
    Remove-Item Env:WEBOLUTION_FRAME_PROFILE -ErrorAction SilentlyContinue
    Pop-Location
}
