# Minecraft-APK-Windows: beginner launcher (ARGENT 2026-12-02, APK versions 2026-12-04)
#
# Zip layout this script expects (next to this file):
#   mcpelauncher-client.exe
#   *.dll                 (runtime DLL closure - shipped in the zip)
#   apk/                  <- user puts their legally obtained .apk here
#   game/                 (auto-created: extracted APK = --game-dir)
#   game.prev/            (auto-created: the version that was installed before)
#   data/                 (auto-created: --data-dir, worlds/settings live here)
#   backup/               (auto-created: world data copies taken on a switch)
#
# Behavior:
#   1. collect every apk/*.apk and read its version out of the manifest
#   2. let the user pick one (menu, or the last pick, or -Apk)
#   3. install it into game/ when it differs from the installed one
#      (the world data is backed up first, so a downgrade is reversible)
#   4. run mcpelauncher-client.exe --game-dir game --data-dir data
#
# Options:
#   -NoLaunch    install/validate only, do not start the game (for tests)
#   -Apk <path>  override APK discovery (used by tests)
#   -List        list the APKs and their versions, then exit
#   -Version     print the installed version, then exit
#   -Menu        always ask which APK to run
#   -NoMenu      never ask, use the last pick (or the newest file)
#   -Rollback    go back to the version that was installed before
#   -Reinstall   unpack the APK again even if it is already installed
#   -Offline     put the profile on the playable offline route ("Get started"):
#                rewrites has_dismissed_new_player_flow to 0 AND moves the
#                worlds aside (reversible, timestamped backups).  Issue #32
#   -OfflineMenu like -Offline but only rewrites the flag (worlds stay put)
#   -NoOfflineMenu  disables the automatic offline-route adjustment
#   (env MCPELAUNCHER_OFFLINE_MENU = auto (default) | flag | force | never)
#   -NoUpdate       skip the new-release check (issue #44)
#   -RollbackRelease  restore the launcher files saved by the last update

param(
    [switch]$NoLaunch,
    [string]$Apk = '',
    [switch]$List,
    [switch]$Version,
    [switch]$Menu,
    [switch]$NoMenu,
    [switch]$Rollback,
    [switch]$Reinstall,
    [switch]$Offline,
    [switch]$OfflineMenu,
    [switch]$NoOfflineMenu,
    [switch]$NoUpdate,
    [switch]$RollbackRelease
)

# test/CI hook: MCPELAUNCHER_NOGAME=1 behaves like -NoLaunch (extract+validate only)
if ($env:MCPELAUNCHER_NOGAME -eq '1') { $NoLaunch = $true }

$ErrorActionPreference = 'Stop'

function Fail([string]$msg) {
    Write-Host ''
    Write-Host "[エラー] $msg" -ForegroundColor Red
    Read-EnterKey
    exit 1
}

function Read-EnterKey {
    # Enter 待ち（入力をリダイレクトしたテスト実行では読めないので黙って続行）
    try { $null = Read-Host 'Enter キーで閉じます' } catch { }
}

$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $root

$exe = Join-Path $root 'mcpelauncher-client.exe'
if (-not (Test-Path $exe)) {
    Fail "mcpelauncher-client.exe が見つかりません。zip をすべて解凍してから起動してください（解凍せず zip 内で実行していませんか）。"
}

# ---- -RollbackRelease: put back the launcher files of the previous release --
# Runs before the runtime completeness check ON PURPOSE: a half-applied update
# can be missing DLLs, and this switch is the way out of that state.
if ($RollbackRelease) {
    $updaterLib = Join-Path $root 'updater.ps1'
    if (Test-Path $updaterLib) {
        . $updaterLib
        $null = Invoke-ReleaseRollback -Root $root
        Write-Host ''
        Write-Host 'Minecraft-Windows.bat をもう一度実行してください。'
    } else {
        Write-Host 'updater.ps1 が見つかりません（このバージョンにはリリースのロールバックがありません）。'
    }
    Read-Host 'Enter キーで閉じます'
    exit 0
}

# ---- 0. runtime completeness ---------------------------------------------
# A partial unzip makes Windows pop up "The code execution cannot proceed
# because <dll> was not found", which a beginner cannot connect to "unzip the
# whole thing".  The packager writes the runtime DLL list into the zip, so we
# can say that in plain Japanese instead.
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
          "zip がすべて展開されていない可能性があります。zip をすべて展開してから、もう一度起動してください。")
}

# the APK version helpers (manifest reader, catalog, installer)
$manager = Join-Path $root 'apk-manager.ps1'
if (-not (Test-Path $manager)) {
    Fail "apk-manager.ps1 が見つかりません。zip をすべて解凍してから、もう一度起動してください。"
}
. $manager

$gameDir   = Join-Path $root 'game'
$dataDir   = Join-Path $root 'data'
$stateFile = Join-Path $root 'game.apk.state.json'
$choiceFile = Join-Path $root 'apk-choice.txt'
$stampFile = Join-Path $root 'game.apk.stamp'
$backupRoot = Join-Path $root 'backup'

# ---- 1. collect the APKs ----------------------------------------------------
$apkPaths = @()
$candidates = @(Get-ChildItem -Path (Join-Path $root 'apk') -Filter *.apk -File -ErrorAction SilentlyContinue)
if ($candidates.Count -eq 0) {
    # convenience: also accept an apk dropped next to the bat file
    $candidates = @(Get-ChildItem -Path $root -Filter *.apk -File -ErrorAction SilentlyContinue)
}
foreach ($c in $candidates) { $apkPaths += $c.FullName }

# ---- 2. what is installed right now ----------------------------------------
$state = Get-ApkInstallState -StateFile $stateFile
$installedName = ''
if ($state) { $installedName = [string]$state.apkFile }

if ($Version) {
    if ($state) {
        Write-Host ("インストール済み: {0}  ({1})" -f $state.VersionName, $state.apkFile)
    } else {
        Write-Host 'まだ APK がインストールされていません。'
    }
    exit 0
}

if ($List) {
    if ($apkPaths.Count -eq 0) {
        Fail ("apk フォルダに Minecraft の .apk が見つかりません。" + [char]10 +
              "Android 版 Minecraft（正規に購入・入手したもの）の .apk を apk フォルダにコピーしてから、もう一度起動してください。")
    }
    $catalog = Get-ApkCatalog -ApkPaths $apkPaths
    Write-Host ''
    Write-Host ('  {0,-3} {1,-14} {2,-11} {3,-19} {4}' -f '#', 'version', 'size', 'updated', 'file')
    Write-Host ('  {0}' -f ('-' * 74))
    $i = 1
    foreach ($e in $catalog) {
        $mark = ''
        if ($e.FileName -eq $installedName) { $mark = '  [installed]' }
        $ver = $e.DisplayVersion
        if (-not $ver) { $ver = '(unknown)' }
        Write-Host ('  {0,-3} {1,-14} {2,-11} {3,-19} {4}{5}' -f `
            $i, $ver, (Format-ApkSize $e.Size), $e.LastWriteTime.ToString('yyyy/MM/dd HH:mm'), $e.FileName, $mark)
        $i++
    }
    Write-Host ''
    exit 0
}

# ---- 3. roll back to the previous version ----------------------------------
# After a rollback the launcher must not pick the version again and
# reinstall it: the rollback itself is the decision.  So the choice is
# rewritten to the restored APK and the install step is skipped for this run.
$rolledBack = $false
if ($Rollback) {
    $rb = Restore-ApkPrevious -GameDir $gameDir -StateFile $stateFile -ApkPaths $apkPaths
    if (-not $rb.Restored) {
        Fail ("前のバージョンに戻せません: " + $rb.Reason)
    }
    Write-Host '前のバージョンに戻しました。' -ForegroundColor Green
    $state = Get-ApkInstallState -StateFile $stateFile
    if ($state) {
        $installedName = [string]$state.apkFile
        # remember it, so the next start does not switch back
        Save-ApkChoice -ChoiceFile $choiceFile -FileName $installedName
        # keep the plain stamp file in sync with the state file
        if ($state.Stamp) { Set-Content -Path $stampFile -Value ([string]$state.Stamp) -Encoding ascii }
    }
    $rolledBack = $true
}

# ---- 4. pick the APK -------------------------------------------------------
if ($apkPaths.Count -eq 0) {
    Fail ("apk フォルダに Minecraft の .apk が見つかりません。" + [char]10 +
          "Android 版 Minecraft（正規に購入・入手したもの）の .apk を apk フォルダにコピーしてから、もう一度起動してください。")
}

$catalog = Get-ApkCatalog -ApkPaths $apkPaths

$explicit = ''
if ($Apk) {
    if (-not (Test-Path $Apk)) { Fail "指定された apk が見つかりません: $Apk" }
    $explicit = (Resolve-Path $Apk).Path
}

$selected = $null
if ($rolledBack) {
    # the rollback already decided which version runs; use that one
    foreach ($e in $catalog) {
        if ([string]::Equals($e.FileName, $installedName, [System.StringComparison]::OrdinalIgnoreCase)) {
            $selected = $e
            break
        }
    }
    if (-not $selected) {
        Write-Host ("(復元した {0} の APK ファイルが apk フォルダにないため、展開済みのまま使います)" -f $installedName) -ForegroundColor DarkGray
    }
} else {
    $forceMenu = $Menu -and (-not $NoMenu)
    $selected = Select-ApkFromCatalog -Catalog $catalog -ExplicitPath $explicit `
                -ChoiceFile $choiceFile -InstalledName $installedName `
                -NoMenu:($NoMenu -or (-not $forceMenu)) -ForceMenu:$forceMenu -AllowCancel
    if (-not $selected) {
        Write-Host '起動を中止しました。'
        exit 0
    }
}

if ($selected) {
    $verText = $selected.DisplayVersion
    if (-not $verText) { $verText = $selected.FileName }
    Write-Host ("APK: {0}  ({1})" -f $selected.FileName, $verText)
} elseif ($state) {
    Write-Host ("APK: {0}  ({1})" -f $state.apkFile, $state.VersionName)
}

# ---- 5. install it when it differs from the installed one -------------------
$needInstall = $true
if ($rolledBack) {
    # the restored tree is already in place
    $needInstall = $false
} elseif ($state -and $state.Stamp -eq $selected.Stamp) {
    $needInstall = $false
} elseif (-not $state -and (Test-Path $stampFile)) {
    # an install made by an older launcher: fall back to its stamp file
    $oldStamp = ''
    try { $oldStamp = (Get-Content $stampFile -Raw -ErrorAction Stop).Trim() } catch { $oldStamp = '' }
    if ($oldStamp -eq $selected.Stamp -and (Test-Path (Join-Path $gameDir 'AndroidManifest.xml'))) {
        $needInstall = $false
    }
}

if ($needInstall) {
    # upgrade or downgrade?
    $kind = 'switch'
    $oldCode = 0
    $newCode = 0
    if ($state -and $state.VersionCode) { $oldCode = [int64]$state.VersionCode }
    if ($selected.VersionCode) { $newCode = [int64]$selected.VersionCode }
    if ($oldCode -gt 0 -and $newCode -gt 0) {
        if ($newCode -lt $oldCode) { $kind = 'downgrade' }
        elseif ($newCode -gt $oldCode) { $kind = 'upgrade' }
    }

    if ($kind -eq 'downgrade') {
        Write-Host ''
        Write-Host '[注意] ダウングレードします' -ForegroundColor Yellow
        Write-Host ("  現在のバージョン: {0}" -f $state.VersionName)
        Write-Host ("  新しいバージョン: {0}" -f $verText)
        Write-Host '  新しいバージョンで作成したワールドは古いバージョンでは読み込めません。'
        Write-Host '  データは先にバックアップします（backup フォルダに残ります）。'
        $answer = Read-Host '  続行しますか? [Y/n]'
        if ($answer -and ($answer.Trim().ToLower() -eq 'n')) {
            Write-Host '中止しました。'
            exit 0
        }
    } elseif ($kind -eq 'upgrade') {
        Write-Host ''
        Write-Host ('バージョン更新: {0} -> {1}' -f $state.VersionName, $verText) -ForegroundColor Cyan
        Write-Host '  ワールドデータは保持します（更新前にバックアップも取ります）。'
    } elseif ($state) {
        Write-Host ''
        Write-Host ('バージョンを切り替えます: {0} -> {1}' -f $state.VersionName, $verText) -ForegroundColor Cyan
    }

    # the worlds are the only thing that cannot be regenerated, so they are
    # copied aside before anything is touched
    if (Test-Path -LiteralPath $dataDir) {
        $backup = Backup-ApkGameData -DataDir $dataDir -BackupRoot $backupRoot
        if ($backup) { Write-Host ("  バックアップ: " + $backup) }
    }

    $res = Install-Apk -ApkPath $selected.Path -GameDir $gameDir -StateFile $stateFile -Force:$Reinstall
    if (-not $res.Installed) {
        Fail ("APK のインストールに失敗しました: " + $res.Reason)
    }
    if ($res.Changed) {
        Write-Host '展開が完了しました。' -ForegroundColor Green
        Set-Content -Path $stampFile -Value $selected.Stamp -Encoding ascii
    }
    # remember the pick so the next start goes straight to the game
    Save-ApkChoice -ChoiceFile $choiceFile -FileName $selected.FileName
} elseif ($selected.FileName -ne $installedName) {
    # the same APK is installed but under a different file name: keep the pick
    Save-ApkChoice -ChoiceFile $choiceFile -FileName $selected.FileName
}

# ---- 6. validate the game tree matches this build -------------------------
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

# ---- 6.4 release update check (issue #44) ------------------------------------
# GitHub の最新リリースが今より新しければ「更新しますか？ [はい/いいえ]」と聞き、
# はいならランチャー本体（exe・DLL・スクリプト）だけを差し替える。
# ワールド・設定（data/）、APK（apk/）、展開済みゲーム（game/）、mods は触らない。
# オフラインや取得失敗のときは黙ってそのまま起動する。更新後は新しい
# launch.ps1 で立ち上げ直す（新しいスクリプトを全部読み直すため）。
if (-not $NoUpdate -and $env:MCPELAUNCHER_NOUPDATE -ne '1') {
    $updaterLib = Join-Path $root 'updater.ps1'
    if (Test-Path $updaterLib) {
        . $updaterLib
        $upd = Update-CheckAndPrompt -Root $root
        if ($upd.Updated) {
            Write-Host ''
            Write-Host '更新後のバージョンで起動し直します...'
            $pass = @{}
            foreach ($k in $PSBoundParameters.Keys) {
                if ($k -ne 'NoUpdate') { $pass[$k] = $PSBoundParameters[$k] }
            }
            & powershell -NoProfile -ExecutionPolicy Bypass -File $MyInvocation.MyCommand.Path @pass
            exit $LASTEXITCODE
        }
    }
}

# ---- 6.5 offline route (issue #32) ------------------------------------------
# サインイン済みの Xbox Live アカウントが無い場合、main menu (A) のボタンは
# 動きません。既定 (auto) では、ワールドが無ければ has_dismissed_new_player_flow
# を 0 に書き戻してプレイ可能な (B) 画面へ誘導します（§62 実測: ワールドが
# あると guest が起動時にフラグを 1 へ書き戻すため、その場合は案内のみ表示）。
# -Offline はワールドも退避します。-NoOfflineMenu / 環境変数で無効化できます。
$offlineMenuLib = Join-Path $root 'offline-menu.ps1'
if (Test-Path $offlineMenuLib) {
    . $offlineMenuLib
    $offlineMode = Resolve-OfflineMenuMode -Offline:$Offline -OfflineMenu:$OfflineMenu -NoOfflineMenu:$NoOfflineMenu
    if ($offlineMode -ne 'never') {
        $offRes = Set-OfflineRoute -DataDir $dataDir -Mode $offlineMode
        foreach ($line in $offRes.Messages) { Write-Host $line }
    }
} else {
    Write-Warning 'offline-menu.ps1 が見つかりません（offline route の自動調整はスキップします）。zip をすべて解凍してください。'
}

# ---- 6.6 pack imports (mods folder, issue #43) ------------------------------
# mods フォルダに入れた .mcworld / .mctemplate / .mcpack / .mcaddon を
# 起動前に自動で取り込みます。前回から消えたファイルは自動で
# アンインストール、前からあったファイルは何もしません（issue #43）。
$packImporter = Join-Path $root 'pack-importer.ps1'
if (Test-Path $packImporter) {
    . $packImporter
    $null = Import-Packs -DataDir $dataDir -ImportsDir (Join-Path $root 'mods')
} else {
    # a partial unzip must not block the game itself
    Write-Warning 'pack-importer.ps1 が見つかりません（mods フォルダの自動取り込みはスキップします）。'
}

# ---- 7. launch -------------------------------------------------------------
# 実測済みの省 CPU 設定（guest の select spin を抑える。無くても動作する）。
$env:MCPELAUNCHER_POLL_REAL = '3'

# 2026-12-13 実測（ユーザー実機 run-20261212-223722.log）: JNIVM などの
# per-call Debug 行が churn 相で 2000 行/秒を超え、stdout パイプが詰まって
# ログ消費側（この画面）にゲーム全体が同期していました
# （MainActivity.tick が 60/秒 → 4/秒に崩落 = ユーザー報告の「とても遅い」）。
# 既定では Info 以上のみ流す。通話単位の詳細ログが要るときは
# MCPELAUNCHER_LOG_LEVEL=debug（または trace）を設定してください。
if (-not $env:MCPELAUNCHER_LOG_LEVEL) { $env:MCPELAUNCHER_LOG_LEVEL = 'info' }

# 起動ログは logs\run-*.log に全文保存する（issue #40: クラッシュ報告に
# 必要な [crash] 行を確実に残すため。MCPELAUNCHER_NOLOGCAPTURE=1 で無効）。
$GameLogsDir = Join-Path $root 'logs'
$RunLogPath = ''
$NoLogCapture = ($env:MCPELAUNCHER_NOLOGCAPTURE -eq '1')

function Show-CrashReport {
    # issue #40: 異常終了時に、そのまま issue に貼れるレポートを
    # 作ってクリップボードへコピーする（失敗しても画面表示は必ず行う）。
    param([int]$ExitCode, [string]$LogPath)

    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    $lines = @()
    if ($LogPath -and (Test-Path $LogPath)) {
        $lines = @(Get-Content $LogPath -Encoding UTF8 -ErrorAction SilentlyContinue)
    }
    $crashLines = @($lines | Where-Object { $_ -match '\[crash\]' } | Select-Object -Last 5)
    $tail = @($lines | Select-Object -Last 40)

    $ver = ''
    $verFile = Join-Path $root 'release-version.txt'
    if (Test-Path $verFile) {
        try { $ver = (Get-Content $verFile -Raw -ErrorAction Stop).Trim() } catch { $ver = '' }
    }

    $report = New-Object System.Collections.Generic.List[string]
    $report.Add('--- Minecraft-APK-Windows クラッシュレポート（自動生成） ---')
    $report.Add('release-version: ' + $(if ($ver) { $ver } else { '(unknown)' }))
    $report.Add('exit-code: ' + $ExitCode + ' (0x' + ('{0:X8}' -f ($ExitCode -band 0xFFFFFFFF)) + ')')
    foreach ($c in $crashLines) { $report.Add($c) }
    if ($crashLines.Count -eq 0) {
        $report.Add('[crash] 行は出力に含まれていませんでした。')
    }
    $report.Add('--- log tail (last 40 lines) ---')
    foreach ($t in $tail) { $report.Add($t) }
    if ($LogPath -and (Test-Path $LogPath)) {
        $report.Add('--- full log: ' + $LogPath + ' ---')
    }
    $reportText = ($report -join [char]10)

    Write-Host ''
    Write-Host '[レポート用テキスト]（下記は issue にそのまま貼れます）' -ForegroundColor Yellow
    Write-Host $reportText
    $reportFile = ''
    if ($LogPath) {
        $reportFile = Join-Path $GameLogsDir ("crash-report-" + $stamp + ".txt")
        try {
            Set-Content -Path $reportFile -Value $reportText -Encoding UTF8 -ErrorAction Stop
        } catch { $reportFile = '' }
    }
    try {
        Set-Clipboard -Value $reportText -ErrorAction Stop
        Write-Host ''
        Write-Host 'このレポートをクリップボードにコピーしました。issue にそのまま貼り付けてください。'
        if ($reportFile) { Write-Host ("（同じ内容を " + $reportFile + " にも保存しています）") }
    } catch {
        Write-Host '（クリップボードへのコピーはできませんでした。上のテキストを手動でコピーしてください。）'
    }
}

Write-Host ''
Write-Host 'Minecraft を起動します。この黒い画面は起動中は閉じないでください。'
Write-Host ''
if ($NoLogCapture) {
    & $exe --game-dir $gameDir --data-dir $dataDir
    $code = $LASTEXITCODE
} else {
    if (-not (Test-Path $GameLogsDir)) { New-Item -ItemType Directory -Path $GameLogsDir | Out-Null }
    $RunLogPath = Join-Path $GameLogsDir ("run-" + (Get-Date -Format 'yyyyMMdd-HHmmss') + ".log")
    # 画面には今までどおり生のログを流しつつ、同じ行を logs\run-*.log にも
    # 保存する（issue #40: クラッシュ報告に必要な [crash] 行を確実に残す）。
    # NativeCommandError（stderr 混在）で途中停止しないよう Continue にする。
    # 2026-12-13: 1 行ごとの Write-Host / WriteLine(AutoFlush) はパイプの
    # 排出路として遅すぎたため、64 行ずつまとめて描画・書き込みする。
    $ErrorActionPreference = 'Continue'
    $logWriter = New-Object System.IO.StreamWriter($RunLogPath, $false, (New-Object System.Text.UTF8Encoding($false)))
    $logWriter.AutoFlush = $false
    try {
        $sb = New-Object System.Text.StringBuilder
        $n = 0
        & $exe --game-dir $gameDir --data-dir $dataDir 2>&1 | ForEach-Object {
            if ($_ -is [System.Management.Automation.ErrorRecord]) { $line = $_.ToString() } else { $line = [string]$_ }
            [void]$sb.AppendLine($line)
            if ((++$n % 64) -eq 0) {
                $text = $sb.ToString()
                [void]$sb.Clear()
                Write-Host -NoNewline $text
                $logWriter.Write($text)
                $logWriter.Flush()
            }
        }
        if ($sb.Length -gt 0) {
            $text = $sb.ToString()
            Write-Host -NoNewline $text
            $logWriter.Write($text)
        }
        $logWriter.Flush()
    } finally {
        $logWriter.Dispose()
    }
    $code = $LASTEXITCODE
    # 古いログを削除（最新 10 個だけ残す）
    try {
        Get-ChildItem $GameLogsDir -Filter 'run-*.log' -File |
            Sort-Object LastWriteTime -Descending |
            Select-Object -Skip 10 |
            Remove-Item -Force -ErrorAction SilentlyContinue
    } catch { }
}
Write-Host ''
Write-Host "ゲームが終了しました（終了コード $code）。"
if ($code -ne 0) {
    if (-not $NoLogCapture) {
        Show-CrashReport -ExitCode $code -LogPath $RunLogPath
    } else {
        Write-Host '問題が起きた場合は、この画面の最後の方にあるエラー行と終了コードを issue に貼ってください。'
    }
    Read-EnterKey
}
exit $code
