# Minecraft-APK-Windows: beginner launcher (ARGENT 2026-12-02)
#
# Zip layout this script expects (next to this file):
#   mcpelauncher-client.exe
#   *.dll                 (runtime DLL closure - shipped in the zip)
#   apk/                  <- user puts their legally obtained .apk here
#   game/                 (auto-created: extracted APK = --game-dir)
#   data/                 (auto-created: --data-dir, worlds/settings live here)
#
# Behavior: find apk/*.apk -> extract to game/ when stale -> run
#   mcpelauncher-client.exe --game-dir game --data-dir data
#
# Options:
#   -NoLaunch   extract/validate only, do not start the game (for tests)
#   -Apk <path> override APK discovery (used by tests)

param(
    [switch]$NoLaunch,
    [string]$Apk = ''
)

# test/CI hook: MCPELAUNCHER_NOGAME=1 behaves like -NoLaunch (extract+validate only)
if ($env:MCPELAUNCHER_NOGAME -eq '1') { $NoLaunch = $true }

$ErrorActionPreference = 'Stop'

function Fail([string]$msg) {
    Write-Host ''
    Write-Host "[エラー] $msg" -ForegroundColor Red
    Read-Host 'Enter キーで閉じます'
    exit 1
}

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $root

$exe = Join-Path $root 'mcpelauncher-client.exe'
if (-not (Test-Path $exe)) {
    Fail "mcpelauncher-client.exe が見つかりません。zip をすべて解凍してから起動してください（解凍せず zip 内で実行していませんか）。"
}

# ---- 0. runtime completeness ---------------------------------------------
# A partial unzip makes Windows pop up "The code execution cannot proceed
# because <dll> was not found", which a beginner cannot connect to "unzip the
# whole thing".  The packager writes the runtime DLL list into the zip, so we
# can say it in plain Japanese instead.
$required = @('bridge.so', 'bridge-libc.so')
$manifest = Join-Path $root 'runtime-dlls.txt'
if (Test-Path $manifest) {
    foreach ($line in (Get-Content $manifest -ErrorAction SilentlyContinue)) {
        $n = $line.Trim()
        if ($n) { $required += $n }
    }
}
$missing = @()
foreach ($f in $required) {
    if (-not (Test-Path (Join-Path $root $f))) { $missing += $f }
}
if ($missing.Count -gt 0) {
    Fail ("実行に必要なファイルが " + $missing.Count + " 個見つかりません:" + [char]10 +
          "  " + ($missing -join ', ') + [char]10 +
          "zip がすべて解凍されていない可能性があります。zip をすべて展開してから、もう一度起動してください。")
}

# ---- 1. find the APK -------------------------------------------------------
$apk = $Apk
if (-not $apk) {
    $candidates = @(Get-ChildItem -Path (Join-Path $root 'apk') -Filter *.apk -File -ErrorAction SilentlyContinue)
    if ($candidates.Count -eq 0) {
        # convenience: also accept an apk dropped next to the bat file
        $candidates = @(Get-ChildItem -Path $root -Filter *.apk -File -ErrorAction SilentlyContinue)
    }
    if ($candidates.Count -eq 0) {
        Fail ("apk フォルダに Minecraft の .apk が見つかりません。" + [char]10 +
              "Android 版 Minecraft（正規に購入・入手したもの）の .apk を apk フォルダにコピーしてから、もう一度起動してください。")
    }
    $apk = ($candidates | Sort-Object LastWriteTime -Descending | Select-Object -First 1).FullName
    if ($candidates.Count -gt 1) {
        Write-Host "[注意] apk が複数あります。新しい方を使います: $(Split-Path -Leaf $apk)" -ForegroundColor Yellow
    }
}
if (-not (Test-Path $apk)) { Fail "指定された apk が見つかりません: $apk" }
Write-Host "APK: $apk"

# ---- 2. decide whether game/ needs (re)extraction --------------------------
$gameDir  = Join-Path $root 'game'
$stampFile = Join-Path $root 'game.apk.stamp'
$apkItem = Get-Item $apk
$stamp = "$($apkItem.Length)|$($apkItem.LastWriteTimeUtc.Ticks)"

$needExtract = $true
if ((Test-Path (Join-Path $gameDir 'AndroidManifest.xml')) -and (Test-Path $stampFile)) {
    $old = ''
    try { $old = Get-Content $stampFile -Raw -ErrorAction Stop } catch { $old = '' }
    if ($old.Trim() -eq $stamp) { $needExtract = $false }
}

# ---- 3. extract (zip-slip guarded) ----------------------------------------
if ($needExtract) {
    Write-Host 'APK を展開しています...（初回のみ。SSD なら 15 秒前後、HDD では数分かかる場合があります）'
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip = $null
    try {
        $zip = [System.IO.Compression.ZipFile]::OpenRead($apk)
        $total = $zip.Entries.Count
        if ($total -le 0) { Fail "APK を開けません（壊れていませんか）: $apk" }
        New-Item -ItemType Directory -Force $gameDir | Out-Null
        $gameDirFull = [System.IO.Path]::GetFullPath($gameDir + [System.IO.Path]::DirectorySeparatorChar)
        $i = 0
        foreach ($e in $zip.Entries) {
            $i++
            if ($i % 1500 -eq 0) {
                Write-Progress -Activity 'APK 展開中' -Status "$i / $total" -PercentComplete ([int](100 * $i / $total))
            }
            $name = $e.FullName -replace '/', [System.IO.Path]::DirectorySeparatorChar
            if ($name.EndsWith('/') -or $name.EndsWith('\') -or $e.FullName.EndsWith('/')) {
                New-Item -ItemType Directory -Force (Join-Path $gameDir $name) | Out-Null
                continue
            }
            $dest = Join-Path $gameDir $name
            $destFull = [System.IO.Path]::GetFullPath($dest)
            if (-not $destFull.StartsWith($gameDirFull, [System.StringComparison]::OrdinalIgnoreCase)) {
                Fail "APK 内に不正なパスがあります: $($e.FullName)"
            }
            $destDir = Split-Path -Parent $destFull
            if ($destDir -and -not (Test-Path $destDir)) { New-Item -ItemType Directory -Force $destDir | Out-Null }
            [System.IO.Compression.ZipFileExtensions]::ExtractToFile($e, $destFull, $true)
        }
        Write-Progress -Activity 'APK 展開中' -Completed
    } catch {
        Fail "APK の展開に失敗しました: $($_.Exception.Message)"
    } finally {
        if ($zip) { $zip.Dispose() }
    }
    Set-Content -Path $stampFile -Value $stamp -Encoding ascii
    Write-Host '展開が完了しました。'
}

# ---- 4. validate the game tree matches this build -------------------------
if (-not (Test-Path (Join-Path $gameDir 'AndroidManifest.xml'))) {
    Fail "展開結果に AndroidManifest.xml がありません（APK が壊れている可能性）。"
}
if (-not (Test-Path (Join-Path $gameDir 'lib\x86_64\libminecraftpe.so'))) {
    Fail ("この APK には x86_64 版の Minecraft 本体（lib/x86_64/libminecraftpe.so）が含まれていません。" + [char]10 +
          "x86_64 対応の Minecraft APK をお使いください（arm 専用 APK は本ランチャーでは動きません）。")
}

if ($NoLaunch) {
    Write-Host '検証 OK（-NoLaunch のためゲームは起動しません）。'
    exit 0
}

# ---- 5. launch -------------------------------------------------------------
# 実測済みの省 CPU 設定（guest の select spin を抑える。無くても動作する）。
$env:MCPELAUNCHER_POLL_REAL = '3'

# Xbox Live のサインインを有効にする（guest の XAL スタック = sisu -> ブラウザ ->
# OAuth code -> token の経路）。
# ビルドの既定でも有効（MCPELAUNCHER_XBL_STUB_XAL=1 で無効化できる）だが、
# release ビルドの挙動を明示的に固定しておく。
$env:MCPELAUNCHER_XBL_GUEST_XAL = '1'

Write-Host ''
Write-Host 'Minecraft を起動します。この黒い画面は起動中は閉じないでください。'
Write-Host ''
& $exe --game-dir $gameDir --data-dir (Join-Path $root 'data')
$code = $LASTEXITCODE
Write-Host ''
Write-Host "ゲームが終了しました（終了コード $code）。"
if ($code -ne 0) {
    Write-Host '問題が起きた場合は、この画面の最後の方にあるエラー行と終了コードを issue に貼ってください。'
    Read-Host 'Enter キーで閉じます'
}
exit $code
