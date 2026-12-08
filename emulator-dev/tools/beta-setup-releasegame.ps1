# BETA: (re)create the release staging game's extracted APK payload
#
# Run: powershell -File emulator-dev\tools\beta-setup-releasegame.ps1
#      [-ApkFile <path>] [-StageDir <path>]
#
# ARGENT-F8 2026-12-03: test-release\game is a 1.4 GiB extraction of the Mojang
# APK. The dev tree already keeps the same payload in
# emulator-dev\android-root\game, and nothing in the tree references the staged
# copy, so it was pruned from the working tree to save disk. Run this script to
# bring it back before a release E2E run that uses the staged bundle.
param(
    [string]$ApkFile = '',
    [string]$StageDir = ''
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)   # emulator-dev
if (-not $StageDir) { $StageDir = Join-Path (Split-Path -Parent $root) "test-release\game" }

if (-not $ApkFile) {
    $apkDir = Join-Path (Split-Path -Parent $root) "apks"
    $apkFiles = @(Get-ChildItem $apkDir -Filter "*.apk" -ErrorAction SilentlyContinue)
    if ($apkFiles.Count -eq 0) { throw "no *.apk found in $apkDir - pass -ApkFile <path>" }
    # ARGENT (2026-12-04): the newest APK wins, not the biggest file. The
    # 1.26.45.1 APK is larger than the 1.26.66.1 one, so sorting by size
    # silently staged an older game than the one in apks\.
    . (Join-Path $PSScriptRoot "release\apk-manager.ps1")
    Set-StrictMode -Off   # apk-manager.ps1 turns strict mode on for its caller
    $ApkFile = (Select-NewestApk -ApkPaths @($apkFiles.FullName)).Path
}
if (-not (Test-Path $ApkFile)) { throw "APK not found: $ApkFile" }

New-Item -ItemType Directory -Force $StageDir | Out-Null
"extracting $(Split-Path -Leaf $ApkFile) into $StageDir"
$tar = Join-Path $env:SystemRoot "System32\tar.exe"
if (Test-Path $tar) {
    & $tar -xf $ApkFile -C $StageDir
    if ($LASTEXITCODE -ne 0) { throw "tar.exe failed to extract the APK (exit $LASTEXITCODE)" }
} else {
    $zip = Join-Path $env:TEMP "releasegame-src.zip"
    Copy-Item $ApkFile $zip -Force
    Expand-Archive -Path $zip -DestinationPath $StageDir -Force
    Remove-Item $zip -Force
}
"RELEASE GAME DIR READY: $StageDir ($((Get-ChildItem $StageDir -Recurse -File).Count) files)"
