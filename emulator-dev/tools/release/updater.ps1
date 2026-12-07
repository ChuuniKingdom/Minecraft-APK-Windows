# updater.ps1 - self-update to the latest GitHub release (issue #44)
#
#   launch.ps1 calls Update-CheckAndPrompt before starting the game:
#     1. read the installed version (release-version.txt, else the version
#        this script first shipped in)
#     2. ask GitHub for the latest release (10 s timeout, silent on failure;
#        the releases list is checked first so a lagging /releases/latest
#        pointer cannot hide a new release)
#     3. if it is newer: show the versions and prompt 更新しますか [はい/いいえ]
#     4. はい -> download the release zip, validate, back up the launcher
#        files, overlay them onto the install root
#
# What is preserved:  apk\  (your APK),  game\  (extracted APK),
#   data\  (worlds / settings),  mods\  (your packs + import state),
#   backup\  and the apk-manager state files.  The update only overlays the
#   launcher's own files (exe, DLLs, scripts) and never deletes anything.
# The previous launcher files are kept in backup\prev-release\
# (restore with -RollbackRelease or by copying the folder back).
#
# Stand-alone:
#   powershell -File updater.ps1 -Status
#   powershell -File updater.ps1 -Update          (prompt like the launcher)
#   powershell -File updater.ps1 -RollbackRelease
#   powershell -File updater.ps1 -ZipPath <zip> -NewVersion v1.2.3   (offline apply)

$ErrorActionPreference = 'Stop'

$script:UpdateOwnerRepo = 'ChuuniKingdom/Minecraft-APK-Windows'
# the first release that ships this updater: used when release-version.txt
# does not exist yet (installs made before the updater existed)
$script:UpdateBaselineVersion = '1.0.6'
$script:UpdateVersionFile = 'release-version.txt'
$script:UpdateBackupDir = 'prev-release'
# files that must exist in a release zip before we overlay it
$script:UpdateRequiredFiles = @(
    'mcpelauncher-client.exe', 'bridge.so', 'bridge-libc.so',
    'launch.ps1', 'Minecraft-Windows.bat', 'updater.ps1'
)

# ---- version helpers --------------------------------------------------------

function Get-UpdateVersionTriple([string]$Version) {
    if ($Version -match '^v?(\d+)\.(\d+)\.(\d+)') {
        return , @([int]$Matches[1], [int]$Matches[2], [int]$Matches[3])
    }
    return $null
}

function Test-IsNewerVersion([string]$Candidate, [string]$Current) {
    $a = Get-UpdateVersionTriple $Candidate
    $b = Get-UpdateVersionTriple $Current
    if (-not $a -or -not $b) { return $false }
    for ($i = 0; $i -lt 3; $i++) {
        if ($a[$i] -ne $b[$i]) { return ($a[$i] -gt $b[$i]) }
    }
    return $false
}

# ---- installed version ------------------------------------------------------

function Get-InstalledReleaseVersion([string]$Root) {
    $vf = Join-Path $Root $script:UpdateVersionFile
    if (Test-Path -LiteralPath $vf) {
        try {
            $v = (Get-Content -LiteralPath $vf -TotalCount 1 -ErrorAction Stop).Trim()
            if ($v) { return $v }
        } catch {}
    }
    return $script:UpdateBaselineVersion
}

# ---- GitHub query -----------------------------------------------------------

# Returns TagName / ZipUrl / ReleaseName, or $null when the check failed.
# -ResponseJson is the test hook: parse a canned API response instead of the
# net (a single release object, or the array that GET /releases returns).
function Convert-UpdateRelease([object]$Rel) {
    if (-not $Rel -or -not $Rel.tag_name) { return $null }
    if ($Rel.draft -or $Rel.prerelease) { return $null }
    $zipUrl = ''
    foreach ($a in @($Rel.assets)) {
        if ($a.name -like '*.zip') {
            if ($a.name -match [regex]::Escape([string]$Rel.tag_name) -or -not $zipUrl) { $zipUrl = $a.browser_download_url }
            if ($zipUrl -and $a.name -match [regex]::Escape([string]$Rel.tag_name)) { break }
        }
    }
    if (-not $zipUrl) { return $null }
    return [pscustomobject]@{
        TagName     = [string]$Rel.tag_name
        ZipUrl      = $zipUrl
        ReleaseName = [string]$Rel.name
    }
}

function Select-NewestUpdateRelease([object[]]$Rels) {
    $cands = @($Rels | ForEach-Object { Convert-UpdateRelease $_ } | Where-Object { $_ })
    if ($cands.Count -eq 0) { return $null }
    $best = $cands[0]
    foreach ($c in @($cands | Select-Object -Skip 1)) {
        if (Test-IsNewerVersion $c.TagName $best.TagName) { $best = $c }
    }
    return $best
}

function Get-LatestRelease {
    [CmdletBinding()]
    param(
        [string]$ResponseJson = ''
    )
    try {
        if ($ResponseJson) {
            $parsed = $ResponseJson | ConvertFrom-Json
            if ($parsed -is [System.Array]) {
                return Select-NewestUpdateRelease @($parsed)
            }
            return (Convert-UpdateRelease $parsed)
        }
        $old = [Net.ServicePointManager]::SecurityProtocol
        try {
            try { [Net.ServicePointManager]::SecurityProtocol = [Net.SecurityProtocolType]::Tls12 } catch {}
            # 1. the releases list first: independent of the /releases/latest
            #    pointer, which can serve the previous release for minutes
            #    after publishing (observed 2026-12-07, ~25 min)
            $list = $null
            try {
                $list = Invoke-RestMethod -Uri ("https://api.github.com/repos/{0}/releases?per_page=10" -f $script:UpdateOwnerRepo) `
                        -TimeoutSec 10 -Headers @{ 'User-Agent' = 'Minecraft-APK-Windows-updater' }
            } catch { $list = $null }
            $best = if ($list) { Select-NewestUpdateRelease @($list) } else { $null }
            if ($best) { return $best }
            # 2. fallback: the /releases/latest pointer
            $rel = Invoke-RestMethod -Uri ("https://api.github.com/repos/{0}/releases/latest" -f $script:UpdateOwnerRepo) `
                    -TimeoutSec 10 -Headers @{ 'User-Agent' = 'Minecraft-APK-Windows-updater' }
            return (Convert-UpdateRelease $rel)
        } finally {
            try { [Net.ServicePointManager]::SecurityProtocol = $old } catch {}
        }
    } catch {
        return $null   # offline / rate-limited / timeout: never block the game
    }
}

# ---- apply a release zip ----------------------------------------------------

# Overlays the zip onto -Root.  -ZipPath skips the download (test hook).
function Invoke-ReleaseUpdate {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory = $true)] [string]$Root,
        [Parameter(Mandatory = $true)] [string]$NewVersion,
        [string]$ZipPath = '',
        [string]$DownloadUrl = ''
    )

    $result = [pscustomobject]@{ Updated = $false; BackupDir = ''; Reason = '' }
    $tmp = Join-Path $Root '.update-tmp'
    $unzip = Join-Path $tmp 'unzip'
    $backup = Join-Path $Root ('backup\' + $script:UpdateBackupDir)

    try {
        New-Item -ItemType Directory -Force $tmp | Out-Null

        # ---- 1. get the zip -------------------------------------------------
        $zip = if ($ZipPath) { $ZipPath } else {
            if (-not $DownloadUrl) { $result.Reason = 'ダウンロード URL がありません'; return $result }
            $zip = Join-Path $tmp 'release.zip'
            $ProgressPreference = 'SilentlyContinue'   # 10 MB, the progress bar makes this 10x slower
            Invoke-WebRequest -Uri $DownloadUrl -OutFile $zip -TimeoutSec 300 -UseBasicParsing `
                -Headers @{ 'User-Agent' = 'Minecraft-APK-Windows-updater' }
            $zip
        }
        if (-not (Test-Path -LiteralPath $zip)) { $result.Reason = 'zip の取得に失敗しました'; return $result }

        # ---- 2. unzip + validate BEFORE touching anything -------------------
        if (Test-Path -LiteralPath $unzip) { Remove-Item -LiteralPath $unzip -Recurse -Force }
        Expand-Archive -Path $zip -DestinationPath $unzip
        foreach ($f in $script:UpdateRequiredFiles) {
            if (-not (Test-Path -LiteralPath (Join-Path $unzip $f))) {
                $result.Reason = ("zip の中身が足りません（{0} がありません）" -f $f)
                return $result
            }
        }

        # ---- 3. back up the current launcher files (top-level files only) ---
        if (Test-Path -LiteralPath $backup) { Remove-Item -LiteralPath $backup -Recurse -Force }
        New-Item -ItemType Directory -Force $backup | Out-Null
        Get-ChildItem -LiteralPath $Root -File -ErrorAction SilentlyContinue | ForEach-Object {
            Copy-Item -LiteralPath $_.FullName -Destination $backup -Force
        }
        $result.BackupDir = $backup

        # ---- 4. overlay (user data dirs are never in the zip) ---------------
        Copy-Item -Path (Join-Path $unzip '*') -Destination $Root -Recurse -Force

        # ---- 5. record the version ------------------------------------------
        Set-Content -LiteralPath (Join-Path $Root $script:UpdateVersionFile) -Value ([string]$NewVersion) -Encoding ascii

        $result.Updated = $true
        return $result
    } catch {
        $result.Reason = $_.Exception.Message
        return $result
    } finally {
        if (-not $ZipPath -and (Test-Path -LiteralPath $tmp)) {
            Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
        }
    }
}

# restore backup\prev-release over the install root
function Invoke-ReleaseRollback {
    [CmdletBinding()]
    param([Parameter(Mandatory = $true)] [string]$Root)
    $backup = Join-Path $Root ('backup\' + $script:UpdateBackupDir)
    if (-not (Test-Path -LiteralPath $backup)) {
        Write-Host ('バックアップが見つかりません: ' + $backup) -ForegroundColor Red
        return $false
    }
    Get-ChildItem -LiteralPath $backup -File | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination $Root -Force
    }
    Write-Host ('前のバージョンに戻しました（' + (Get-InstalledReleaseVersion $Root) + '）') -ForegroundColor Green
    return $true
}

# ---- the launcher entry: check, prompt, apply --------------------------------

function Update-CheckAndPrompt {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory = $true)] [string]$Root,
        [string]$OwnerRepo = '',
        [string]$ResponseJson = '',    # test hook: canned API response instead of the net
        [string]$AnswerOverride = ''   # test hook: prompt answer instead of Read-Host
    )
    $out = [pscustomobject]@{
        Checked        = $false
        CurrentVersion = ''
        LatestVersion  = ''
        Updated        = $false
        Reason         = ''
    }
    $current = Get-InstalledReleaseVersion $Root
    $out.CurrentVersion = $current
    $rel = if ($ResponseJson) { Get-LatestRelease -ResponseJson $ResponseJson } else { Get-LatestRelease }
    if (-not $rel) { return $out }          # offline etc.: silently play on
    $out.Checked = $true
    $out.LatestVersion = $rel.TagName
    if (-not (Test-IsNewerVersion $rel.TagName $current)) { return $out }

    Write-Host ''
    Write-Host ('新しいリリースがあります: {0} -> {1}' -f $current, $rel.TagName) -ForegroundColor Cyan
    if ($rel.ReleaseName) { Write-Host ('  ' + $rel.ReleaseName) -ForegroundColor DarkCyan }
    Write-Host '  （設定やワールド・セーブデータ、mods フォルダはそのまま保持されます）'
    $answer = if ($AnswerOverride -ne '') { $AnswerOverride } else { Read-Host '更新しますか？ [はい/いいえ]' }
    # trim regular + full-width spaces, and treat $null (closed stdin) as empty
    $answer = ('' + $answer) -replace '^[\s　]+|[\s　]+$', ''
    $yes = ($answer -eq '' -or $answer -match '^(?i)(y|yes|はい)$')
    if (-not $yes) {
        Write-Host '更新をスキップしました。（このままのバージョンで起動します）'
        return $out
    }
    Write-Host '最新リリースをダウンロード中...'
    $res = Invoke-ReleaseUpdate -Root $Root -NewVersion $rel.TagName -DownloadUrl $rel.ZipUrl
    if ($res.Updated) {
        Write-Host ('更新が完了しました（{0}）' -f $rel.TagName) -ForegroundColor Green
        $out.Updated = $true
    } else {
        Write-Host ('更新に失敗しました: ' + $res.Reason) -ForegroundColor Red
        Write-Host '（このままのバージョンで起動します。問題が続く場合は issue にこの行を貼ってください）'
        $out.Reason = $res.Reason
    }
    return $out
}

# ---- CLI dispatch (does nothing when dot-sourced as a library) ---------------

if ($MyInvocation.InvocationName -ne '.') {
    $cliRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
    $doStatus = $false; $doUpdate = $false; $doRollback = $false
    $cliZip = ''; $cliVersion = ''
    for ($i = 0; $i -lt $args.Count; $i++) {
        switch -Regex ($args[$i]) {
            '^(?i)-?(status)$'    { $doStatus = $true }
            '^(?i)-?(update)$'    { $doUpdate = $true }
            '^(?i)-?(rollback)$'  { $doRollback = $true }
            '^(?i)-?(zippath)$'   { $i++; if ($i -lt $args.Count) { $cliZip = $args[$i] } }
            '^(?i)-?(newversion)$' { $i++; if ($i -lt $args.Count) { $cliVersion = $args[$i] } }
        }
    }
    if ($doRollback) { $null = Invoke-ReleaseRollback -Root $cliRoot }
    elseif ($doStatus) {
        Write-Host ("現在のバージョン: " + (Get-InstalledReleaseVersion $cliRoot))
        $rel = Get-LatestRelease
        if ($rel) { Write-Host ("最新リリース:       " + $rel.TagName + "  (" + $rel.ZipUrl + ")") }
        else { Write-Host '最新リリースの取得に失敗しました（ネットワーク）' }
    }
    elseif ($doUpdate -or $cliZip) {
        if ($cliZip) { $null = Invoke-ReleaseUpdate -Root $cliRoot -NewVersion $cliVersion -ZipPath $cliZip }
        else { $null = Update-CheckAndPrompt -Root $cliRoot }
        Write-Host ("現在のバージョン: " + (Get-InstalledReleaseVersion $cliRoot))
    }
    else { Write-Host '使い方: updater.ps1 [-Status | -Update | -Rollback]' }
}
