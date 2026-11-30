# BETA: build android-root game dir layout for mcpelauncher-client
# Run: powershell -File emulator-dev\tools\beta-setup-androidroot.ps1
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)   # emulator-dev
$apk  = Join-Path $root "android-root\apk-extract"
$game = Join-Path $root "android-root\game"

# 1. game dir skeleton
New-Item -ItemType Directory -Force (Join-Path $game "lib\x86_64") | Out-Null
New-Item -ItemType Directory -Force (Join-Path $game "assets") | Out-Null
New-Item -ItemType Directory -Force (Join-Path $root "android-root\data\games\com.mojang\minecraftpe") | Out-Null

# 2. AndroidManifest.xml (binary AXML - ApkInfo parses it)
Copy-Item (Join-Path $apk "AndroidManifest.xml") $game -Force

# 3. native libs (exclude pairip protection layer; guest ELFs load via linker)
$libSrc = Join-Path $apk "lib\x86_64"
$libDst = Join-Path $game "lib\x86_64"
Get-ChildItem "$libSrc\*.so" | Where-Object { $_.Name -ne "libpairipcore.so" } | ForEach-Object {
    Copy-Item $_.FullName $libDst -Force
    "copied lib: $($_.Name) ($([math]::Round($_.Length/1MB,1)) MB)"
}

# 4. assets (1GB+ - robocopy multithreaded, no progress spam)
$assetSrc = Join-Path $apk "assets"
$assetDst = Join-Path $game "assets"
robocopy $assetSrc $assetDst /E /MT:16 /NFL /NDL /NJH /NJS /NP | Out-Null
if ($LASTEXITCODE -ge 8) { throw "robocopy failed with $LASTEXITCODE" }
"assets copied (robocopy code $LASTEXITCODE)"

# 5. summary
$soCount = (Get-ChildItem "$libDst\*.so").Count
$assetFiles = (Get-ChildItem $assetDst -Recurse -File -ErrorAction SilentlyContinue).Count
"GAME DIR READY: $game"
"  libs: $soCount so files"
"  asset files: $assetFiles"
"  data dir: $(Join-Path $root 'android-root\data')"
# note: running mcpelauncher-client.exe with CWD=$game auto-detects
# lib/x86_64/libminecraftpe.so as PathHelper's gameDir, so -dg is optional.
# The writable data directory remains independently selectable with -dd.
