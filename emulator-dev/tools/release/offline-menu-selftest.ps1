# offline-menu-selftest.ps1 - unit tests for offline-menu.ps1 (issue #32).
# Pure logic tests on throwaway profiles under %TEMP%: no game is launched,
# no CPU load.  Run:
#   powershell -NoProfile -ExecutionPolicy Bypass -File offline-menu-selftest.ps1
# Prints OFFLINE_MENU_SELFTEST_OK <n>/<n> and exits 0 on success.

$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $here 'offline-menu.ps1')

$pass = 0
$fail = 0
$script:failures = @()

function Check([string]$name, [bool]$cond) {
    if ($cond) { $script:pass++ } else { $script:fail++; $script:failures += $name }
}

function New-Profile([string]$root, [string]$optionsText, [int]$worldCount, [switch]$WithUhs) {
    $mcDir = Join-Path $root 'games\com.mojang'
    $mcpeDir = Join-Path $mcDir 'minecraftpe'
    New-Item -ItemType Directory -Path $mcpeDir -Force | Out-Null
    if ($null -ne $optionsText -and "$optionsText" -ne '') {
        [System.IO.File]::WriteAllText((Join-Path $mcpeDir 'options.txt'), $optionsText,
            (New-Object System.Text.UTF8Encoding($false)))
    }
    if ($worldCount -gt 0) {
        $w = Join-Path $mcDir 'minecraftWorlds'
        for ($i = 0; $i -lt $worldCount; $i++) {
            New-Item -ItemType Directory -Path (Join-Path $w "world$i") -Force | Out-Null
        }
    }
    if ($WithUhs) {
        $xal = Join-Path $root 'xal'
        New-Item -ItemType Directory -Path $xal -Force | Out-Null
        Set-Content -LiteralPath (Join-Path $xal '1234567890') -Value '{"Token":{"uhs":"abc123"}}' -NoNewline
    }
    return $root
}

function Get-Flag([string]$root) {
    $p = Join-Path $root 'games\com.mojang\minecraftpe\options.txt'
    if (-not (Test-Path -LiteralPath $p)) { return $null }
    $t = [System.IO.File]::ReadAllText($p)
    if ($t -match '(?m)^has_dismissed_new_player_flow\s*:\s*(\d+)') { return [int]$Matches[1] }
    return -1
}

$base = Join-Path $env:TEMP ("argent-88-offline-menu-selftest-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $base -Force | Out-Null

try {
    # 1. fresh profile (no options.txt), auto -> nothing touched, no seed
    $d = New-Profile (Join-Path $base 'c1') $null 0
    $r = Set-OfflineRoute -DataDir $d -Mode 'auto'
    Check 'c1 action=none' ($r.Action -eq 'none')
    Check 'c1 no options created' (-not (Test-Path (Join-Path $d 'games\com.mojang\minecraftpe\options.txt')))

    # 2. flag=1, no worlds, not signed in, auto -> flag rewritten to 0, backup kept, other keys preserved
    $d = New-Profile (Join-Path $base 'c2') "fullscreen:0`r`nhas_dismissed_new_player_flow:1`r`nlang:ja_JP`r`n" 0
    $r = Set-OfflineRoute -DataDir $d -Mode 'auto'
    Check 'c2 action=flag' ($r.Action -eq 'flag')
    Check 'c2 flag now 0' ((Get-Flag $d) -eq 0)
    $t = [System.IO.File]::ReadAllText((Join-Path $d 'games\com.mojang\minecraftpe\options.txt'))
    Check 'c2 other keys preserved' ($t -match 'fullscreen:0' -and $t -match 'lang:ja_JP')
    Check 'c2 backup exists' (@(Get-ChildItem (Join-Path $d 'games\com.mojang\minecraftpe') -Filter 'options.txt.bak-*').Count -eq 1)

    # 3. flag=1, worlds present, auto -> NOT rewritten (world flips it back), hint only
    $d = New-Profile (Join-Path $base 'c3') "has_dismissed_new_player_flow:1`r`n" 2
    $r = Set-OfflineRoute -DataDir $d -Mode 'auto'
    Check 'c3 action=hint' ($r.Action -eq 'hint')
    Check 'c3 flag still 1' ((Get-Flag $d) -eq 1)
    Check 'c3 worlds not moved' (Test-Path (Join-Path $d 'games\com.mojang\minecraftWorlds'))

    # 4. flag=1, worlds present, full -> flag 0 + worlds moved aside with backup name
    $d = New-Profile (Join-Path $base 'c4') "has_dismissed_new_player_flow:1`r`n" 2
    $r = Set-OfflineRoute -DataDir $d -Mode 'full'
    Check 'c4 action=full' ($r.Action -eq 'full')
    Check 'c4 flag now 0' ((Get-Flag $d) -eq 0)
    Check 'c4 worlds moved' (-not (Test-Path (Join-Path $d 'games\com.mojang\minecraftWorlds')))
    Check 'c4 world backup exists' (@(Get-ChildItem (Join-Path $d 'games\com.mojang') -Filter 'minecraftWorlds.offline-backup-*').Count -eq 1)

    # 5. flag=1, signed in (uhs token), auto -> untouched
    $d = New-Profile (Join-Path $base 'c5') "has_dismissed_new_player_flow:1`r`n" 0 -WithUhs
    $r = Set-OfflineRoute -DataDir $d -Mode 'auto'
    Check 'c5 action=none' ($r.Action -eq 'none')
    Check 'c5 flag still 1' ((Get-Flag $d) -eq 1)

    # 6. flag=1, signed in, but explicit full -> override applies
    $d = New-Profile (Join-Path $base 'c6') "has_dismissed_new_player_flow:1`r`n" 1 -WithUhs
    $r = Set-OfflineRoute -DataDir $d -Mode 'full'
    Check 'c6 action=full' ($r.Action -eq 'full')
    Check 'c6 flag now 0' ((Get-Flag $d) -eq 0)

    # 7. flag already 0 -> no rewrite, no backup
    $d = New-Profile (Join-Path $base 'c7') "has_dismissed_new_player_flow:0`r`n" 0
    $r = Set-OfflineRoute -DataDir $d -Mode 'auto'
    Check 'c7 action=none' ($r.Action -eq 'none')
    Check 'c7 no backup' (@(Get-ChildItem (Join-Path $d 'games\com.mojang\minecraftpe') -Filter 'options.txt.bak-*').Count -eq 0)

    # 8. no options.txt, explicit flag mode -> seeds the file
    $d = New-Profile (Join-Path $base 'c8') $null 0
    $r = Set-OfflineRoute -DataDir $d -Mode 'flag'
    Check 'c8 action=flag' ($r.Action -eq 'flag')
    Check 'c8 seeded flag 0' ((Get-Flag $d) -eq 0)

    # 9. odd spelling "has_dismissed_new_player_flow : 1 " -> normalized
    $d = New-Profile (Join-Path $base 'c9') "has_dismissed_new_player_flow : 1 `r`n" 0
    $r = Set-OfflineRoute -DataDir $d -Mode 'flag'
    Check 'c9 flag now 0' ((Get-Flag $d) -eq 0)

    # 10. key missing entirely -> appended
    $d = New-Profile (Join-Path $base 'c10') "fullscreen:1`r`n" 0
    $r = Set-OfflineRoute -DataDir $d -Mode 'flag'
    Check 'c10 flag appended as 0' ((Get-Flag $d) -eq 0)
    $t = [System.IO.File]::ReadAllText((Join-Path $d 'games\com.mojang\minecraftpe\options.txt'))
    Check 'c10 original key kept' ($t -match 'fullscreen:1')

    # 11. mode resolution matrix
    Check 'm1 default auto' ((Resolve-OfflineMenuMode) -eq 'auto')
    Check 'm2 -NoOfflineMenu wins' ((Resolve-OfflineMenuMode -NoOfflineMenu) -eq 'never')
    Check 'm3 -Offline full' ((Resolve-OfflineMenuMode -Offline) -eq 'full')
    Check 'm4 -OfflineMenu flag' ((Resolve-OfflineMenuMode -OfflineMenu) -eq 'flag')
    Check 'm5 -Offline beats -OfflineMenu' ((Resolve-OfflineMenuMode -Offline -OfflineMenu) -eq 'full')
    $env:MCPELAUNCHER_OFFLINE_MENU = 'never'
    Check 'm6 env never' ((Resolve-OfflineMenuMode) -eq 'never')
    $env:MCPELAUNCHER_OFFLINE_MENU = 'force'
    Check 'm7 env force=full' ((Resolve-OfflineMenuMode) -eq 'full')
    $env:MCPELAUNCHER_OFFLINE_MENU = 'flag'
    Check 'm8 env flag' ((Resolve-OfflineMenuMode) -eq 'flag')
    $env:MCPELAUNCHER_OFFLINE_MENU = 'garbage'
    Check 'm9 env garbage=auto' ((Resolve-OfflineMenuMode) -eq 'auto')
    $env:MCPELAUNCHER_OFFLINE_MENU = 'force'
    Check 'm10 switch beats env' ((Resolve-OfflineMenuMode -NoOfflineMenu) -eq 'never')
    Remove-Item Env:MCPELAUNCHER_OFFLINE_MENU -ErrorAction SilentlyContinue

    # 12. signed-in detection: no xal dir -> false; empty xal -> false
    $d = New-Profile (Join-Path $base 'c12') $null 0
    Check 'c12a no xal = not signed in' (-not (Test-XblSignedIn -DataDir $d))
    New-Item -ItemType Directory -Path (Join-Path $d 'xal') -Force | Out-Null
    Check 'c12b empty xal = not signed in' (-not (Test-XblSignedIn -DataDir $d))
    Set-Content -LiteralPath (Join-Path $d 'xal\999') -Value '{"Token":{"xui":[{"xid":"0"}]}}' -NoNewline
    Check 'c12c no uhs = not signed in' (-not (Test-XblSignedIn -DataDir $d))
} finally {
    Remove-Item -LiteralPath $base -Recurse -Force -ErrorAction SilentlyContinue
}

$total = $pass + $fail
Write-Host ''
if ($fail -eq 0) {
    Write-Host "OFFLINE_MENU_SELFTEST_OK $pass/$total"
    exit 0
} else {
    Write-Host "OFFLINE_MENU_SELFTEST_FAIL $pass/$total"
    foreach ($f in $script:failures) { Write-Host "  FAIL: $f" }
    exit 1
}
