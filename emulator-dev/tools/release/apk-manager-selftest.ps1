# apk-manager-selftest.ps1 - checks the APK version selection of apk-manager.ps1
#
#   powershell -NoProfile -ExecutionPolicy Bypass -File apk-manager-selftest.ps1
#                [-ApkDir <folder with *.apk>]
#
# The point of the test: the *version* decides which APK runs, never the
# file size and never the file date.  minecraft-1.26.45.1-x86_64.apk is a
# bigger file than minecraft-1.26.66.1-x86_64.apk, so "largest file wins"
# installs an older game than the one the user put there.
#
# Exit code 0 = all checks passed, 1 = something failed.

param(
    [string]$ApkDir = ''
)

$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $here 'apk-manager.ps1')
Set-StrictMode -Off

$fail = 0
$pass = 0

function Check([string]$name, [bool]$ok, [string]$detail = '') {
    if ($ok) {
        Write-Host ("  PASS  " + $name) -ForegroundColor Green
        $script:pass++
    } else {
        Write-Host ("  FAIL  " + $name + "   " + $detail) -ForegroundColor Red
        $script:fail++
    }
}

# A catalog entry that does not need a real APK on disk.
function FakeEntry([string]$name, [string]$code, [datetime]$stamp, [bool]$readable = $true) {
    $v = if ($readable) { [int64]$code } else { $null }
    return [pscustomobject]@{
        Path           = "C:\fake\$name"
        FileName       = $name
        Size           = [int64]0
        LastWriteTime  = $stamp
        Stamp          = "0|0"
        Package        = 'com.mojang.minecraftpe'
        VersionCode    = $v
        VersionName    = ''
        DisplayVersion = if ($readable) { "fake-$code" } else { '' }
        Readable       = $readable
        Error          = ''
    }
}

Write-Host 'apk-manager selftest' -ForegroundColor Cyan
Write-Host ''

# --- 1. the version wins over the file date and over the file size ---------
$now = Get-Date
$old = $now.AddDays(-10)
$catalog = @(
    FakeEntry 'minecraft-1.26.45.1-x86_64.apk' '982604501' $now    # newer file, older game
    FakeEntry 'minecraft-1.26.66.1-x86_64.apk' '982606601' $old     # older file, newer game
)
$pick = Select-NewestApkEntry -Catalog $catalog
Check 'Select-NewestApkEntry picks the highest version code' `
      ($pick.FileName -eq 'minecraft-1.26.66.1-x86_64.apk') `
      ("picked " + $pick.FileName)

# --- 2. the same rule in the launcher path (no menu) -----------------------
$pick = Select-ApkFromCatalog -Catalog $catalog -NoMenu
Check 'Select-ApkFromCatalog -NoMenu picks the highest version code' `
      ($pick.FileName -eq 'minecraft-1.26.66.1-x86_64.apk') `
      ("picked " + $pick.FileName)

# --- 3. an unreadable manifest falls back to the newest file ---------------
$broken = @(
    FakeEntry 'broken-a.apk' '' $old $false
    FakeEntry 'broken-b.apk' '' $now $false
)
$pick = Select-NewestApkEntry -Catalog $broken
Check 'an unreadable manifest falls back to the newest file' `
      ($pick.FileName -eq 'broken-b.apk') `
      ("picked " + $pick.FileName)

# --- 4. an explicit path still wins over everything ------------------------
$pick = Select-ApkFromCatalog -Catalog $catalog -ExplicitPath 'C:\fake\minecraft-1.26.45.1-x86_64.apk' -NoMenu
Check 'an explicit APK path wins' `
      ($pick.FileName -eq 'minecraft-1.26.45.1-x86_64.apk') `
      ("picked " + $pick.FileName)

# --- 5. the remembered choice wins over the newest version -----------------
$choiceFile = Join-Path $env:TEMP ('apk-choice-selftest-' + [guid]::NewGuid().ToString('N').Substring(0,8) + '.txt')
try {
    Set-Content -Path $choiceFile -Value 'minecraft-1.26.45.1-x86_64.apk' -Encoding ascii
    $pick = Select-ApkFromCatalog -Catalog $catalog -ChoiceFile $choiceFile -NoMenu
    Check 'the remembered choice wins over the newest version' `
          ($pick.FileName -eq 'minecraft-1.26.45.1-x86_64.apk') `
          ("picked " + $pick.FileName)
} finally {
    if (Test-Path $choiceFile) { Remove-Item $choiceFile -Force }
}

# --- 6. a single APK is used as it is -------------------------------------
$one = @((FakeEntry 'only.apk' '982606601' $now))
$pick = Select-ApkFromCatalog -Catalog $one -NoMenu
Check 'a single APK is used as it is' ($pick.FileName -eq 'only.apk') ("picked " + $pick.FileName)

# --- 7. the real APKs of apks\ (skipped when they are not there) -----------
if (-not $ApkDir) {
    $guess = Join-Path (Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $here))) 'apks'
    if (Test-Path $guess) { $ApkDir = $guess }
}
if ($ApkDir -and (Test-Path $ApkDir)) {
    $paths = @(Get-ChildItem -Path $ApkDir -Filter *.apk -File -ErrorAction SilentlyContinue |
               Select-Object -ExpandProperty FullName)
    if ($paths.Count -gt 0) {
        $real = Get-ApkCatalog -ApkPaths $paths
        $versions = @($real | ForEach-Object { [int64]$_.VersionCode })
        $sorted = ($versions -join ',') -eq ((@($versions | Sort-Object -Descending)) -join ',')
        Check 'the catalog is sorted newest version first' $sorted ($real | ForEach-Object { $_.DisplayVersion }) -join ' '

        $pick = Select-NewestApk -ApkPaths $paths
        $best = @($real | Sort-Object -Property @{ Expression = { [int64]$_.VersionCode }; Descending = $true } |
                   Select-Object -First 1)
        Check 'Select-NewestApk picks the newest real APK' `
              ($pick.VersionCode -eq $best[0].VersionCode) `
              ("picked " + $pick.FileName + " (" + $pick.DisplayVersion + ")")
    } else {
        Write-Host '  SKIP  no *.apk in the apk folder' -ForegroundColor DarkGray
    }
} else {
    Write-Host '  SKIP  no apk folder' -ForegroundColor DarkGray
}

Write-Host ''
Write-Host ("apk-manager selftest: {0} passed, {1} failed" -f $pass, $fail)
if ($fail -gt 0) { exit 1 }
exit 0
