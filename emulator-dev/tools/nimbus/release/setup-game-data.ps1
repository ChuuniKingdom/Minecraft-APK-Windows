# setup-game-data.ps1 - build the game directory for mcpelauncher-client
#
# Takes your own Minecraft PE APK (or an already extracted apk-extract folder)
# and lays out the directory the port expects:
#
#   game/AndroidManifest.xml
#   game/lib/x86_64/*.so
#   game/assets/...
#   data/games/com.mojang/minecraftpe
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File .\setup-game-data.ps1 -ApkPath "C:\path\to\app.apk"
#   powershell -ExecutionPolicy Bypass -File .\setup-game-data.ps1 -ApkPath "C:\path\to\apk-extract"
#
# Nothing proprietary is downloaded or redistributed by this script: it only
# unpacks the APK you already have.
param(
    [Parameter(Mandatory = $true)][string]$ApkPath,
    [string]$GameDir = ".\game",
    [string]$DataDir = ".\data",
    [switch]$ExcludePairip
)

$ErrorActionPreference = "Stop"

if (-not (Test-Path $ApkPath)) {
    Write-Host "SETUP_FAILED: path not found: $ApkPath"
    exit 1
}
$ApkPath = (Resolve-Path $ApkPath).Path
$game = [System.IO.Path]::GetFullPath((Join-Path (Get-Location) $GameDir))
$data = [System.IO.Path]::GetFullPath((Join-Path (Get-Location) $DataDir))

# ---------------------------------------------------------------- source tree
$src = $null
$tmp = $null
if ((Get-Item $ApkPath).PSIsContainer) {
    # already extracted
    $src = $ApkPath
    Write-Host "source: extracted tree $src"
} else {
    $tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("mcpe-apk-" + [guid]::NewGuid().ToString("N"))
    New-Item -ItemType Directory -Force $tmp | Out-Null
    Write-Host "extracting $ApkPath -> $tmp (this takes a while: the assets are >1 GB)"
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip = Join-Path $tmp "app.zip"
    Copy-Item $ApkPath $zip
    [System.IO.Compression.ZipFile]::ExtractToDirectory($zip, (Join-Path $tmp "x"))
    Remove-Item $zip -Force
    $src = Join-Path $tmp "x"
}

# ------------------------------------------------------------------ layout
New-Item -ItemType Directory -Force (Join-Path $game "lib\x86_64") | Out-Null
New-Item -ItemType Directory -Force (Join-Path $game "assets") | Out-Null
New-Item -ItemType Directory -Force (Join-Path $data "games\com.mojang\minecraftpe") | Out-Null

$manifest = Join-Path $src "AndroidManifest.xml"
if (Test-Path $manifest) {
    Copy-Item $manifest $game -Force
} else {
    Write-Host "SETUP_FAILED: AndroidManifest.xml not found under $src"
    exit 2
}

$libSrc = Join-Path $src "lib\x86_64"
$libDst = Join-Path $game "lib\x86_64"
if (-not (Test-Path $libSrc)) {
    Write-Host "SETUP_FAILED: lib/x86_64 not found under $src"
    exit 3
}
Get-ChildItem "$libSrc\*.so" | Where-Object { $ExcludePairip -and $_.Name -eq "libpairipcore.so" } | ForEach-Object {
    Copy-Item $_.FullName $libDst -Force
    Write-Host ("  lib: {0} ({1} MB)" -f $_.Name, [math]::Round($_.Length / 1MB, 1))
}

$assetSrc = Join-Path $src "assets"
if (Test-Path $assetSrc) {
    Write-Host "copying assets (robocopy, multithreaded)..."
    robocopy $assetSrc (Join-Path $game "assets") /E /MT:16 /NFL /NDL /NJH /NJS /NP | Out-Null
    if ($LASTEXITCODE -ge 8) { Write-Host "SETUP_FAILED: robocopy failed with $LASTEXITCODE"; exit 4 }
}

if ($tmp) { Remove-Item $tmp -Recurse -Force -ErrorAction SilentlyContinue }

$soCount = (Get-ChildItem "$libDst\*.so" -ErrorAction SilentlyContinue).Count
$assetCount = (Get-ChildItem (Join-Path $game "assets") -Recurse -File -ErrorAction SilentlyContinue).Count
Write-Host ""
Write-Host "GAME DIR READY: $game"
Write-Host "  libs: $soCount so files"
Write-Host "  asset files: $assetCount"
Write-Host "  data dir: $data"
Write-Host ""
Write-Host "next:"
Write-Host "  cd `"$game`""
Write-Host "  ..\mcpelauncher-client.exe --data-dir `"$data`""
