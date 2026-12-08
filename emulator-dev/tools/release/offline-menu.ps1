# offline-menu.ps1 - keep the playable offline route available.  Issue #32.
#
# The guest shows two entry screens:
#   (A) the main menu  - Play / Settings / Realms / Marketplace + "Sign In"
#   (B) the new-player panorama - "Get started" / "More options"
#
# Which one appears is decided by `has_dismissed_new_player_flow` in
#   <data>/games/com.mojang/minecraftpe/options.txt
# (0 -> (B), 1 -> (A)) - with one extra rule the guest applies on its own:
# when the profile already holds a world, the guest rewrites the flag back to
# 1 during startup (measured 2026-12-03, report §62), so the profile returns
# to (A) on the next launch even if the flag was set back to 0.
#
# Without a signed-in Xbox Live user, menu (A) is inert (its buttons need a
# profile, issue #32).  This module lets launch.ps1 put the profile back on
# the playable (B) route before the guest starts:
#   mode 'auto' (default): if no XBL user token is present, rewrite the flag
#     to 0 when no world exists (it sticks then).  When worlds exist, only a
#     hint is printed - moving the user's worlds is too invasive to do
#     silently; use -Offline / reset-to-offline.ps1 for that.
#   mode 'flag'  (-OfflineMenu): force the flag rewrite only.
#   mode 'full'  (-Offline):      flag rewrite + move minecraftWorlds aside.
#   mode 'never' (-NoOfflineMenu or MCPELAUNCHER_OFFLINE_MENU=never): off.
#
# Nothing is deleted: options.txt is copied to options.txt.bak-<timestamp>
# and the worlds are moved to minecraftWorlds.offline-backup-<timestamp>.
# A signed-in profile (a Utoken with the "uhs" claim under <data>/xal, see
# issue #41 evidence) is never touched in auto mode.

function Resolve-OfflineMenuMode {
    param(
        [switch]$Offline,
        [switch]$OfflineMenu,
        [switch]$NoOfflineMenu
    )
    if ($NoOfflineMenu) { return 'never' }
    if ($Offline) { return 'full' }
    if ($OfflineMenu) { return 'flag' }
    $envMode = $env:MCPELAUNCHER_OFFLINE_MENU
    if ($envMode) {
        switch ($envMode.Trim().ToLowerInvariant()) {
            'never' { return 'never' }
            'off'   { return 'never' }
            '0'     { return 'never' }
            'force' { return 'full' }
            'full'  { return 'full' }
            'flag'  { return 'flag' }
            default { return 'auto' }
        }
    }
    return 'auto'
}

function Test-XblSignedIn {
    param([string]$DataDir)
    $xal = Join-Path $DataDir 'xal'
    if (-not (Test-Path -LiteralPath $xal)) { return $false }
    # A signed-in profile holds a user token whose JSON carries the "uhs"
    # claim (issue #41 evidence: device/title tokens have empty xui, no uhs).
    $hits = @(Get-ChildItem -LiteralPath $xal -File -ErrorAction SilentlyContinue |
              Select-String -SimpleMatch '"uhs"' -List -ErrorAction SilentlyContinue)
    return ($hits.Count -gt 0)
}

function Get-OfflineRouteState {
    param([string]$DataDir)
    $mcDir   = Join-Path $DataDir 'games\com.mojang'
    $mcpeDir = Join-Path $mcDir 'minecraftpe'
    $options = Join-Path $mcpeDir 'options.txt'
    $worlds  = Join-Path $mcDir 'minecraftWorlds'
    $flag = $null
    $rawHasKey = $false
    if (Test-Path -LiteralPath $options) {
        $text = [System.IO.File]::ReadAllText($options)
        if ($text -match '(?m)^has_dismissed_new_player_flow\s*:\s*(\d+)') {
            $flag = [int]$Matches[1]
        } elseif ($text -match '(?m)^has_dismissed_new_player_flow\s*:') {
            $rawHasKey = $true
        }
    }
    $worldCount = 0
    if (Test-Path -LiteralPath $worlds) {
        $worldCount = @(Get-ChildItem -LiteralPath $worlds -Directory -ErrorAction SilentlyContinue).Count
    }
    [pscustomobject]@{
        DataDir    = $DataDir
        OptionsPath = $options
        HasOptions = (Test-Path -LiteralPath $options)
        Flag       = $flag
        RawHasKey  = $rawHasKey
        WorldCount = $worldCount
        WorldsPath = $worlds
        SignedIn   = (Test-XblSignedIn -DataDir $DataDir)
    }
}

function Set-OfflineRoute {
    # Applies the offline route to a profile.  Returns a result object with
    # Action ('none'|'flag'|'full'|'hint') and Messages (string array).
    param(
        [string]$DataDir,
        [ValidateSet('auto', 'flag', 'full')][string]$Mode = 'auto'
    )
    $messages = New-Object System.Collections.Generic.List[string]
    $state = Get-OfflineRouteState -DataDir $DataDir

    if ($Mode -eq 'auto' -and $state.SignedIn) {
        return [pscustomobject]@{
            Action = 'none'; State = $state; Messages = @('Xbox Live サインイン済みのため options.txt は変更しません。')
        }
    }

    # A world makes the guest flip the flag back to 1 by itself (§62), so in
    # auto mode a profile with worlds cannot be put on (B) by the flag alone -
    # never touch it silently, just print the way out.
    if ($Mode -eq 'auto' -and $state.WorldCount -gt 0) {
        $messages.Add("ワールドが $($state.WorldCount) 個あるため、次回起動は main menu (A) になります（サインインなしでは (A) のボタンは動きません）。")
        $messages.Add("  オフラインでプレイするには: launch.ps1 -Offline（または同梱の reset-to-offline.ps1）")
        return [pscustomobject]@{ Action = 'hint'; State = $state; Messages = $messages.ToArray() }
    }

    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    $utf8NoBom = New-Object System.Text.UTF8Encoding($false)
    $action = 'none'

    # --- 1. the flag ----------------------------------------------------------
    if (-not $state.HasOptions) {
        # fresh profile: the guest defaults to the offline route anyway.
        # Only seed the file in an explicit mode, so the guest's own
        # first-write stays canonical.
        if ($Mode -ne 'auto') {
            $mcpeDir = Join-Path $DataDir 'games\com.mojang\minecraftpe'
            if (-not (Test-Path -LiteralPath $mcpeDir)) {
                New-Item -ItemType Directory -Path $mcpeDir -Force | Out-Null
            }
            [System.IO.File]::WriteAllText($state.OptionsPath,
                "has_dismissed_new_player_flow:0`r`n", $utf8NoBom)
            $messages.Add("options.txt を新規作成しました（has_dismissed_new_player_flow:0）")
            $action = 'flag'
        }
    } elseif ($state.Flag -ne 0 -or $state.RawHasKey) {
        $text = [System.IO.File]::ReadAllText($state.OptionsPath)
        $backup = "$($state.OptionsPath).bak-$stamp"
        Copy-Item -LiteralPath $state.OptionsPath -Destination $backup -Force
        $pattern = '(?m)^has_dismissed_new_player_flow\s*:\s*\d+\s*$'
        $newText = [System.Text.RegularExpressions.Regex]::Replace(
            $text, $pattern, 'has_dismissed_new_player_flow:0')
        if ($newText -eq $text) {
            if ($text -match '(?m)^has_dismissed_new_player_flow\s*:') {
                $newText = [System.Text.RegularExpressions.Regex]::Replace(
                    $text, '(?m)^has_dismissed_new_player_flow.*$', 'has_dismissed_new_player_flow:0')
            } else {
                $newText = $text.TrimEnd("`r", "`n") + "`r`nhas_dismissed_new_player_flow:0`r`n"
            }
        }
        [System.IO.File]::WriteAllText($state.OptionsPath, $newText, $utf8NoBom)
        $messages.Add("has_dismissed_new_player_flow -> 0（オフラインのプレイ画面へ）")
        $messages.Add("  backup: $backup")
        $action = 'flag'
    }

    # --- 2. the worlds --------------------------------------------------------
    if ($Mode -eq 'full' -and $state.WorldCount -gt 0) {
        $worldBackup = Join-Path (Split-Path -Parent $state.WorldsPath) "minecraftWorlds.offline-backup-$stamp"
        Move-Item -LiteralPath $state.WorldsPath -Destination $worldBackup
        $messages.Add("ワールド $($state.WorldCount) 個を $worldBackup へ退避しました")
        $messages.Add("  undo: Move-Item -LiteralPath '$worldBackup' -Destination '$($state.WorldsPath)'")
        $action = 'full'
    } elseif ($state.WorldCount -gt 0 -and $action -eq 'flag') {
        $messages.Add("  ※ ワールドが $($state.WorldCount) 個あるため、起動時に設定が 1 に書き戻され (A) になる場合があります。-Offline でワールドも退避できます。")
    }

    return [pscustomobject]@{ Action = $action; State = $state; Messages = $messages.ToArray() }
}
