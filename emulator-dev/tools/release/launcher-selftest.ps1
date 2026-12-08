# launcher-selftest.ps1 - offline tests for launch.ps1 crash-report capture (issue #40, section 831)
#   run: powershell -NoProfile -ExecutionPolicy Bypass -File launcher-selftest.ps1
# No network, no compiler on PATH needed: the fake game client is built with
# the .NET Framework csc that ships with Windows (Add-Type -OutputAssembly).
#
# What is exercised (against a scratch install root, never the real install):
#   1. success path   - exit 0, one run-*.log with the client output, live tee
#   2. crash path     - exit -1073741819, crash-report-*.txt with the [crash]
#                       line, release version and the log tail
#   3. MCPELAUNCHER_NOLOGCAPTURE=1 - no log written, manual-paste message path
#   4. log pruning    - older run-*.log files are removed, newest 10 kept

param()

$ErrorActionPreference = 'Stop'
$launch = Join-Path $PSScriptRoot 'launch.ps1'
$apkManager = Join-Path $PSScriptRoot 'apk-manager.ps1'
if (-not (Test-Path $launch)) { throw "launch.ps1 not found next to this test" }
if (-not (Test-Path $apkManager)) { throw "apk-manager.ps1 not found next to this test" }

$scratch = Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'argent-workspace\launcher-selftest'
if (Test-Path $scratch) { Remove-Item $scratch -Recurse -Force }
New-Item -ItemType Directory -Force $scratch | Out-Null

$script:pass = 0
$script:fail = 0
function Check([string]$Name, [bool]$Cond) {
    if ($Cond) {
        $script:pass++
        Write-Host ("  PASS  " + $Name) -ForegroundColor Green
    } else {
        $script:fail++
        Write-Host ("  FAIL  " + $Name) -ForegroundColor Red
    }
}

# ---- fake game client (exit 0, or 0xC0000005 when crash.flag exists) --------

function New-FakeClient([string]$Root) {
    $src = @'
using System;
using System.IO;
class FakeClient {
    static int Main(string[] args) {
        if (File.Exists("crash.flag")) {
            Console.WriteLine("20:33:09 Info  [HttpClient] perform start: https://achievements.xboxlive.com/test");
            Console.WriteLine("[crash] EXCEPTION_ACCESS_VIOLATION code=0xc0000005 tid=28392 rip=0x7ff6d8c3831f fault=0xe1 fs_base=0x0 tcb=0000023C2D430000 repairs=0 reverify=0 acc=0 fs_ovr=0 tls_faults=0 mem=free");
            return unchecked((int)0xC0000005);
        }
        Console.WriteLine("fake client: game ran normally");
        return 0;
    }
}
'@
    $exe = Join-Path $Root 'mcpelauncher-client.exe'
    Add-Type -TypeDefinition $src -OutputAssembly $exe -OutputType ConsoleApplication
    if (-not (Test-Path $exe)) { throw "fake client build failed: $exe" }
}

# ---- fake install root (APK already installed, game tree valid) -------------

function New-FakeRoot([string]$Name) {
    $root = Join-Path $scratch $Name
    New-Item -ItemType Directory -Force (Join-Path $root 'apk') | Out-Null
    New-Item -ItemType Directory -Force (Join-Path $root 'game\lib\x86_64') | Out-Null
    New-Item -ItemType Directory -Force (Join-Path $root 'data') | Out-Null
    Copy-Item $apkManager (Join-Path $root 'apk-manager.ps1')
    Copy-Item $launch (Join-Path $root 'launch.ps1')
    Set-Content -Encoding ascii (Join-Path $root 'apk\fake.apk') 'FAKE-APK'
    Set-Content -Encoding ascii (Join-Path $root 'bridge.so') 'BRIDGE'
    Set-Content -Encoding ascii (Join-Path $root 'bridge-libc.so') 'BRIDGE-LIBC'
    Set-Content -Encoding ascii (Join-Path $root 'game\AndroidManifest.xml') '<manifest/>'
    Set-Content -Encoding ascii (Join-Path $root 'game\lib\x86_64\libminecraftpe.so') 'SO'
    Set-Content -Encoding ascii (Join-Path $root 'release-version.txt') '1.0.9'
    $item = Get-Item (Join-Path $root 'apk\fake.apk')
    $stamp = ('{0}|{1}' -f $item.Length, $item.LastWriteTimeUtc.Ticks)
    $state = [ordered]@{
        apkFile     = 'fake.apk'
        apkPath     = (Join-Path $root 'apk\fake.apk')
        apkSize     = $item.Length
        VersionName = '9.9.9'
        VersionCode = '999'
        Stamp       = $stamp
    }
    Set-Content -Encoding UTF8 -Path (Join-Path $root 'game.apk.state.json') -Value ($state | ConvertTo-Json)
    Set-Content -Encoding ascii -Path (Join-Path $root 'game.apk.stamp') -Value $stamp
    Set-Content -Encoding ascii -Path (Join-Path $root 'apk-choice.txt') -Value 'fake.apk'
    New-FakeClient $root
    return $root
}

# run launch.ps1 in a child powershell with stdin from NUL so Read-Host
# (Enter prompt) returns immediately instead of blocking the test
function Invoke-Launcher([string]$Root) {
    $inner = "& '$Root\launch.ps1'; exit `$LASTEXITCODE"
    $null = cmd /c "`"$PSHOME\powershell.exe`" -NoProfile -ExecutionPolicy Bypass -Command `"$inner`" < NUL"
    return $LASTEXITCODE
}

Write-Host '=== launcher-selftest: crash-report capture (issue #40) ==='

# ---- 1. success path ---------------------------------------------------------
$rootOk = New-FakeRoot 'root-ok'
$code = Invoke-Launcher $rootOk
Check 'success: exit code 0' ($code -eq 0)
$logs = @(Get-ChildItem (Join-Path $rootOk 'logs') -Filter 'run-*.log' -File -ErrorAction SilentlyContinue)
Check 'success: one run log written' ($logs.Count -eq 1)
if ($logs.Count -eq 1) {
    $content = Get-Content $logs[0].FullName -Encoding UTF8 -Raw
    Check 'success: client output in log' ($content -match 'fake client: game ran normally')
}
Check 'success: no crash report' (-not (Test-Path (Join-Path $rootOk 'logs\crash-report-1.txt')))

# ---- 2. crash path -----------------------------------------------------------
$rootCrash = New-FakeRoot 'root-crash'
Set-Content -Encoding ascii -Path (Join-Path $rootCrash 'crash.flag') -Value 'x'
$code = Invoke-Launcher $rootCrash
Check 'crash: exit code -1073741819' ($code -eq -1073741819)
$reports = @(Get-ChildItem (Join-Path $rootCrash 'logs') -Filter 'crash-report-*.txt' -File -ErrorAction SilentlyContinue)
Check 'crash: crash report written' ($reports.Count -eq 1)
if ($reports.Count -eq 1) {
    $rep = Get-Content $reports[0].FullName -Encoding UTF8 -Raw
    Check 'crash: report has [crash] line' ($rep -match '\[crash\] EXCEPTION_ACCESS_VIOLATION')
    Check 'crash: report has release version' ($rep -match 'release-version: 1\.0\.9')
    Check 'crash: report has hex exit code' ($rep -match 'exit-code: -1073741819 \(0xC0000005\)')
    Check 'crash: report has log tail' ($rep -match 'log tail \(last 40 lines\)')
    Check 'crash: report points at full log' ($rep -match 'full log: .*run-\d{8}-\d{6}\.log')
}

# ---- 3. MCPELAUNCHER_NOLOGCAPTURE=1 ------------------------------------------
$before = @(Get-ChildItem (Join-Path $rootCrash 'logs') -Filter 'run-*.log' -File -ErrorAction SilentlyContinue).Count
$env:MCPELAUNCHER_NOLOGCAPTURE = '1'
$code = Invoke-Launcher $rootCrash
Remove-Item Env:\MCPELAUNCHER_NOLOGCAPTURE
$after = @(Get-ChildItem (Join-Path $rootCrash 'logs') -Filter 'run-*.log' -File -ErrorAction SilentlyContinue).Count
Check 'nocapture: exit code -1073741819' ($code -eq -1073741819)
Check 'nocapture: no new run log' ($after -eq $before)

# ---- 4. log pruning ----------------------------------------------------------
$rootPrune = New-FakeRoot 'root-prune'
$logsDir = Join-Path $rootPrune 'logs'
New-Item -ItemType Directory -Force $logsDir | Out-Null
for ($i = 1; $i -le 12; $i++) {
    $name = 'run-20260101-{0:d6}.log' -f $i
    Set-Content -Encoding ascii -Path (Join-Path $logsDir $name) -Value "old $i"
    # make the timestamps distinct and in the past
    (Get-Item (Join-Path $logsDir $name)).LastWriteTime = (Get-Date).AddMinutes(-60 + $i)
}
$code = Invoke-Launcher $rootPrune
$kept = @(Get-ChildItem $logsDir -Filter 'run-*.log' -File).Count
Check 'prune: exit code 0' ($code -eq 0)
Check 'prune: newest 10 logs kept' ($kept -eq 10)
Check 'prune: oldest logs removed' (-not (Test-Path (Join-Path $logsDir 'run-20260101-000001.log')))

# ---- summary ------------------------------------------------------------------
Write-Host ''
Write-Host ("launcher-selftest: " + $script:pass + " pass / " + $script:fail + " fail")
if ($script:fail -gt 0) { exit 1 }
exit 0
