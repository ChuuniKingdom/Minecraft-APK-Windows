# BETA: build android-root game dir layout for mcpelauncher-client
# Run: powershell -File emulator-dev\tools\beta-setup-androidroot.ps1 [-ExcludePairip]
param(
    # HELIX 2026-12-01: libpairipcore.so is included again by default. The
    # win32 shim now provides the two symbols it imports
    # (__system_property_read / __system_property_foreach), so the host can
    # load it, and the guest reaches the same point with and without it
    # (measured: both runs end at the CoHTML license check). The switch keeps
    # the old behaviour available for A/B runs.
    [switch]$ExcludePairip
)
$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)   # emulator-dev
$apk  = Join-Path $root "android-root\apk-extract"
$game = Join-Path $root "android-root\game"

# ARGENT-F8 2026-12-03: android-root\apk-extract is a 1.4 GiB pristine copy of
# the APK payload. It is byte-identical to the payload the release stage
# already carries, so it is pruned from the working tree to save disk space.
# Rebuild it from the original APK whenever this script needs it again.
if (-not (Test-Path $apk)) {
    $apkDir = Join-Path (Split-Path -Parent $root) "apks"
    # ARGENT (2026-12-04): the newest APK wins, not the biggest file. The
    # 1.26.45.1 APK is larger than the 1.26.66.1 one, so sorting by size
    # silently installed an older game than the one in apks\.
    $apkFiles = @(Get-ChildItem $apkDir -Filter "*.apk" -ErrorAction SilentlyContinue)
    if ($apkFiles.Count -eq 0) { throw "android-root\apk-extract is missing and no *.apk was found in $apkDir" }
    . (Join-Path $PSScriptRoot "release\apk-manager.ps1")
    Set-StrictMode -Off   # apk-manager.ps1 turns strict mode on for its caller
    $apkEntry = Select-NewestApk -ApkPaths @($apkFiles.FullName)
    $apkFile = Get-Item -LiteralPath $apkEntry.Path
    New-Item -ItemType Directory -Force $apk | Out-Null
    "apk-extract missing - extracting $($apkFile.Name) into $apk"
    $tar = Join-Path $env:SystemRoot "System32\tar.exe"
    if (Test-Path $tar) {
        & $tar -xf $apkFile.FullName -C $apk
        if ($LASTEXITCODE -ne 0) { throw "tar.exe failed to extract the APK (exit $LASTEXITCODE)" }
    } else {
        $zip = Join-Path $env:TEMP "apk-extract-src.zip"
        Copy-Item $apkFile.FullName $zip -Force
        Expand-Archive -Path $zip -DestinationPath $apk -Force
        Remove-Item $zip -Force
    }
    "apk-extract restored ($((Get-ChildItem $apk -Recurse -File).Count) files)"
}

# 1. game dir skeleton
New-Item -ItemType Directory -Force (Join-Path $game "lib\x86_64") | Out-Null
New-Item -ItemType Directory -Force (Join-Path $game "assets") | Out-Null
New-Item -ItemType Directory -Force (Join-Path $root "android-root\data\games\com.mojang\minecraftpe") | Out-Null

# 2. AndroidManifest.xml (binary AXML - ApkInfo parses it)
Copy-Item (Join-Path $apk "AndroidManifest.xml") $game -Force

# 3. native libs (guest ELFs load via linker)
$libSrc = Join-Path $apk "lib\x86_64"
$libDst = Join-Path $game "lib\x86_64"
Get-ChildItem "$libSrc\*.so" | Where-Object { $ExcludePairip -and $_.Name -eq "libpairipcore.so" } | ForEach-Object {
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
