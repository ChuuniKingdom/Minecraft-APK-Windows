# reset-to-offline-selftest.ps1 - checks reset-to-offline.ps1 without a game.
#
# Builds throw-away profiles in %TEMP%, runs the helper on them and verifies
# what it did: the flag, the untouched other options, the backup copy and the
# worlds folder.  Nothing here touches a real profile.
#
# Usage:  powershell -File reset-to-offline-selftest.ps1

$ErrorActionPreference = 'Stop'
$script = Join-Path $PSScriptRoot 'reset-to-offline.ps1'
if (-not (Test-Path -LiteralPath $script)) {
    Write-Host "FAIL: reset-to-offline.ps1 not found next to the selftest: $script"
    exit 1
}

$pass = 0
$fail = 0
function Check([string]$name, [bool]$ok, [string]$detail = '') {
    if ($ok) { $script:pass++; Write-Host "PASS $name" }
    else     { $script:fail++; Write-Host "FAIL $name $detail" }
}

function New-Profile([string]$root, [bool]$withOptions, [bool]$withWorlds) {
    if (Test-Path -LiteralPath $root) { Remove-Item -LiteralPath $root -Recurse -Force }
    $mcpe = Join-Path $root 'games\com.mojang\minecraftpe'
    New-Item -ItemType Directory -Force -Path $mcpe | Out-Null
    if ($withOptions) {
        $text = "version:11`r`nhas_dismissed_new_player_flow:1`r`nfov:0.0`r`n"
        [System.IO.File]::WriteAllText((Join-Path $mcpe 'options.txt'), $text,
            (New-Object System.Text.UTF8Encoding($false)))
    }
    if ($withWorlds) {
        $w = Join-Path $root 'games\com.mojang\minecraftWorlds\My World'
        New-Item -ItemType Directory -Force -Path $w | Out-Null
        [System.IO.File]::WriteAllText((Join-Path $w 'level.dat'), 'x',
            (New-Object System.Text.UTF8Encoding($false)))
    }
    return $root
}

function Run-Helper([string]$root, [string[]]$extra) {
    $out = & powershell -NoProfile -ExecutionPolicy Bypass -File $script -DataDir $root @extra 2>&1
    return @{ code = $LASTEXITCODE; text = ($out -join "`n") }
}

$root = Join-Path $env:TEMP ("reset-offline-selftest-" + [guid]::NewGuid().ToString('N').Substring(0,8))
try {
    # --- case 1: a profile with the flag set and one world ------------------
    $p1 = New-Profile (Join-Path $root 'case1') $true $true
    $r1 = Run-Helper $p1 @()
    Check 'case1 exit code 0' ($r1.code -eq 0) "code=$($r1.code) $($r1.text)"
    $opt1 = Join-Path $p1 'games\com.mojang\minecraftpe\options.txt'
    $t1 = [System.IO.File]::ReadAllText($opt1)
    Check 'case1 flag is 0' ($t1 -match '(?m)^has_dismissed_new_player_flow:0\s*$') $t1
    Check 'case1 other options kept' ($t1 -match '(?m)^version:11\s*$' -and $t1 -match '(?m)^fov:0\.0\s*$') $t1
    Check 'case1 no flag=1 left' ($t1 -notmatch '(?m)^has_dismissed_new_player_flow:1\s*$') $t1
    $bak = @(Get-ChildItem (Join-Path $p1 'games\com.mojang\minecraftpe') -Filter 'options.txt.bak-*')
    Check 'case1 options backup written' ($bak.Count -eq 1) "count=$($bak.Count)"
    if ($bak.Count -eq 1) {
        $bt = [System.IO.File]::ReadAllText($bak[0].FullName)
        Check 'case1 backup holds the old value' ($bt -match '(?m)^has_dismissed_new_player_flow:1\s*$') $bt
    }
    $w1 = Join-Path $p1 'games\com.mojang\minecraftWorlds'
    Check 'case1 worlds moved away' (-not (Test-Path -LiteralPath $w1)) $w1
    $wb1 = @(Get-ChildItem (Join-Path $p1 'games\com.mojang') -Directory -Filter 'minecraftWorlds.offline-backup-*')
    Check 'case1 world backup written' ($wb1.Count -eq 1) "count=$($wb1.Count)"
    if ($wb1.Count -eq 1) {
        Check 'case1 world backup keeps level.dat' (Test-Path (Join-Path $wb1[0].FullName 'My World\level.dat')) $wb1[0].FullName
    }

    # --- case 2: -KeepWorlds leaves the worlds alone -----------------------
    $p2 = New-Profile (Join-Path $root 'case2') $true $true
    $r2 = Run-Helper $p2 @('-KeepWorlds')
    Check 'case2 exit code 0' ($r2.code -eq 0) "code=$($r2.code) $($r2.text)"
    $t2 = [System.IO.File]::ReadAllText((Join-Path $p2 'games\com.mojang\minecraftpe\options.txt'))
    Check 'case2 flag is 0' ($t2 -match '(?m)^has_dismissed_new_player_flow:0\s*$') $t2
    Check 'case2 worlds still there' (Test-Path (Join-Path $p2 'games\com.mojang\minecraftWorlds\My World\level.dat')) 'world moved'

    # --- case 3: a profile that never played -------------------------------
    $p3 = New-Profile (Join-Path $root 'case3') $false $false
    $r3 = Run-Helper $p3 @()
    Check 'case3 exit code 0' ($r3.code -eq 0) "code=$($r3.code) $($r3.text)"
    Check 'case3 says there is nothing to do' ($r3.text -match 'Nothing to do') $r3.text

    # --- case 4: no profile at all -----------------------------------------
    $p4 = Join-Path $root 'case4-missing'
    $r4 = Run-Helper $p4 @()
    Check 'case4 exit code 0' ($r4.code -eq 0) "code=$($r4.code) $($r4.text)"
} finally {
    if (Test-Path -LiteralPath $root) { Remove-Item -LiteralPath $root -Recurse -Force }
}

Write-Host ""
Write-Host ("passed {0} / failed {1}" -f $pass, $fail)
if ($fail -eq 0) { Write-Host 'RESET_TO_OFFLINE_SELFTEST_OK'; exit 0 }
Write-Host 'RESET_TO_OFFLINE_SELFTEST_FAILED'
exit 1
