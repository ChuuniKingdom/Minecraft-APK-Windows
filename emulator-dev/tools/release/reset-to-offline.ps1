# reset-to-offline.ps1 - put a Minecraft-APK-Windows profile back on the
# playable offline ("new player") route.  Issue #32.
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
# This script therefore does two reversible things:
#   1. sets has_dismissed_new_player_flow:0 in options.txt
#   2. moves games/com.mojang/minecraftWorlds/ aside (unless -KeepWorlds)
# so the next launch lands on (B) and stays there.
#
# Nothing is deleted: options.txt is copied to options.txt.bak-<timestamp> and
# the worlds are moved to minecraftWorlds.offline-backup-<timestamp>.
#
# Usage (from the extracted release folder):
#   powershell -ExecutionPolicy Bypass -File .\reset-to-offline.ps1
#   powershell -ExecutionPolicy Bypass -File .\reset-to-offline.ps1 -DataDir D:\mc\data
#   powershell -ExecutionPolicy Bypass -File .\reset-to-offline.ps1 -KeepWorlds
#
# Undo:
#   move the worlds folder back and restore the options.txt.bak-* copy.

param(
    [string]$DataDir = '',
    [switch]$KeepWorlds
)

$ErrorActionPreference = 'Stop'

function Say([string]$m) { Write-Host $m }

# --- locate the profile ----------------------------------------------------
if (-not $DataDir) {
    $DataDir = Join-Path $PSScriptRoot 'data'
}
if (-not (Test-Path -LiteralPath $DataDir)) {
    Say "profile directory not found: $DataDir"
    Say "the game has probably never been started on this machine - nothing to reset."
    exit 0
}
$DataDir = (Resolve-Path -LiteralPath $DataDir).Path

$mcDir     = Join-Path $DataDir 'games\com.mojang'
$mcpeDir   = Join-Path $mcDir 'minecraftpe'
$options   = Join-Path $mcpeDir 'options.txt'
$worldsDir = Join-Path $mcDir 'minecraftWorlds'

Say "profile: $DataDir"

if (-not (Test-Path -LiteralPath $options)) {
    # A profile that never wrote options.txt is the fresh-install case: the
    # guest starts on the "WELCOME TO MINECRAFT!" screen and the flag
    # defaults to 0, i.e. the offline route is already the active one.
    Say "options.txt not found - this profile has never been played."
    Say "It already starts on the offline route (WELCOME / Get started). Nothing to do."
    exit 0
}

$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)

# --- 1. the flag ------------------------------------------------------------
$text = [System.IO.File]::ReadAllText($options)
$backup = "$options.bak-$stamp"
Copy-Item -LiteralPath $options -Destination $backup -Force

$pattern = '(?m)^has_dismissed_new_player_flow\s*:\s*\d+\s*$'
$newText = [System.Text.RegularExpressions.Regex]::Replace($text, $pattern, 'has_dismissed_new_player_flow:0')
if ($newText -eq $text) {
    if ($text -match '(?m)^has_dismissed_new_player_flow\s*:') {
        # same key, unexpected spelling (spaces / a value we did not expect)
        $newText = [System.Text.RegularExpressions.Regex]::Replace(
            $text, '(?m)^has_dismissed_new_player_flow.*$', 'has_dismissed_new_player_flow:0')
    } else {
        $newText = $text.TrimEnd("`r", "`n") + "`r`nhas_dismissed_new_player_flow:0`r`n"
    }
}
[System.IO.File]::WriteAllText($options, $newText, $utf8NoBom)
Say "flag: has_dismissed_new_player_flow -> 0 (the offline route)"
Say "backup: $backup"

# --- 2. the worlds ----------------------------------------------------------
if (Test-Path -LiteralPath $worldsDir) {
    $worldCount = @(Get-ChildItem -LiteralPath $worldsDir -Directory -ErrorAction SilentlyContinue).Count
    if ($worldCount -gt 0) {
        if ($KeepWorlds) {
            Say "worlds: $worldCount kept in place (-KeepWorlds)."
            Say "  the guest rewrites the flag back to 1 when a world exists, so the"
            Say "  next launch may show the main menu (A) again."
        } else {
            $worldBackup = Join-Path $mcDir "minecraftWorlds.offline-backup-$stamp"
            Move-Item -LiteralPath $worldsDir -Destination $worldBackup
            Say "worlds: $worldCount moved to $worldBackup"
            Say "  undo: Move-Item -LiteralPath '$worldBackup' -Destination '$worldsDir'"
        }
    } else {
        Say "worlds: none"
    }
} else {
    Say "worlds: none"
}

Say ""
Say "done. Start the game again: the offline route (Get started) is shown again."
Say "From there: Get started -> Create New World -> Survival / Creative -> skin -> world."
exit 0
