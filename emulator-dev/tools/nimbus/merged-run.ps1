# NIMBUS - acceptance runner with MERGED stdout+stderr.
#
# Why: the port writes timestamped log lines to stdout but the crash handler
# writes "[crash] ..." lines to stderr with no timestamp.  With the two streams
# split I cannot say *when* a guest fault happened, only that it happened.
# Merging them puts the crash line between two timestamped lines, so its time
# can be bracketed.
#
# The run also captures the game window every second so the progress bar can
# be measured at 1 s resolution around the fault.
#
# Usage:
#   powershell -File merged-run.ps1 -Exe <path> -Label <name> [-TimeoutSec 90]
#               [-CaptureEverySec 1] [-ExtraEnv "A=1;B=2"]
#
# Outputs (in this script's directory):
#   merged-<label>.log         merged stdout+stderr of the client
#   merged-<label>.shot-NN.png captures
#   merged-<label>.timeline.txt crash lines bracketed by the nearest preceding
#                              timestamped stdout line

param(
    [string]$Exe = "",
    [string]$Label = "merged",
    [string]$WorkDir = "",
    [string]$DataDir = "../data",
    [int]$TimeoutSec = 90,
    [int]$CaptureEverySec = 1,
    [string]$ExtraEnv = ""
)

$here = $PSScriptRoot
$repoRoot = (Resolve-Path (Join-Path $here "..\..")).Path
if (-not $WorkDir) { $WorkDir = Join-Path $repoRoot "emulator-dev\android-root\game" }
if (-not $Exe) {
    $Exe = Join-Path $repoRoot "emulator-dev\build-stage5-nimbus\client\mcpelauncher-client.exe"
}
if (-not (Test-Path $Exe)) { Write-Host "ACC_FAILED client not found: $Exe"; exit 3 }

$helper = Join-Path $repoRoot "emulator-dev\tools\acceptance\nimbus-capture.cs"
if (-not (Test-Path $helper)) { Write-Host "ACC_FAILED missing $helper"; exit 3 }
if (-not ("NimbusCapture" -as [type])) {
    Add-Type -AssemblyName System.Drawing
    Add-Type -Path $helper -ReferencedAssemblies "System.Drawing" -ErrorAction Stop
}

$merged = Join-Path $here "merged-$Label.log"
$timeline = Join-Path $here "merged-$Label.timeline.txt"
foreach ($f in @($merged, $timeline)) { if (Test-Path $f) { Remove-Item $f -Force } }

$env:PATH = "C:\msys64\clang64\bin;" + $env:PATH
$env:MCPELAUNCHER_CRASH_QUIET = "repairable"
$env:MCPELAUNCHER_CRASH_MAX = "100000"
if ($ExtraEnv) {
    foreach ($kv in $ExtraEnv.Split(";")) {
        if ($kv -match "^([^=]+)=(.*)$") { Set-Item -Path ("Env:" + $Matches[1]) -Value $Matches[2] }
    }
}

$cmdFile = Join-Path $here "run-merged-$Label.cmd"
@(
    "@echo off",
    "cd /d `"$WorkDir`"",
    "`"$Exe`" --data-dir `"$DataDir`" > `"$merged`" 2>&1"
) | Set-Content -LiteralPath $cmdFile -Encoding ASCII
$cmd = Start-Process -FilePath "cmd.exe" -ArgumentList "/c", "`"$cmdFile`"" -WorkingDirectory $WorkDir -PassThru -WindowStyle Hidden
Write-Host "cmd pid=$($cmd.Id)"

# find the client process itself (the one that owns the game window)
$client = $null
for ($i = 0; $i -lt 40; $i++) {
    Start-Sleep -Milliseconds 500
    $c = @(Get-Process -Name "mcpelauncher-client" -ErrorAction SilentlyContinue |
           Sort-Object StartTime -Descending | Select-Object -First 1)
    if ($c.Count -gt 0) { $client = $c[0]; break }
}
if (-not $client) { Write-Host "ACC_FAILED client process not found"; Stop-Process -Id $cmd.Id -Force -ErrorAction SilentlyContinue; exit 3 }
Write-Host "client pid=$($client.Id)"

$start = Get-Date
$shotIndex = 0
$lastCapture = -999
$hwnd = [IntPtr]::Zero
while (((Get-Date) - $start).TotalSeconds -lt $TimeoutSec) {
    Start-Sleep -Milliseconds 400
    $elapsed = ((Get-Date) - $start).TotalSeconds
    if ($client.HasExited) { Write-Host "client exited code=$($client.ExitCode) at t=$([math]::Round($elapsed,1))"; break }
    if ($hwnd -eq [IntPtr]::Zero) {
        $hwnd = [NimbusCapture]::FindLargestByPid([uint32]$client.Id)
        if ($hwnd -ne [IntPtr]::Zero) { Write-Host "t=$([math]::Round($elapsed,1)) window found" }
    }
    if ($hwnd -ne [IntPtr]::Zero -and (($elapsed - $lastCapture) -ge $CaptureEverySec)) {
        $lastCapture = $elapsed
        $shotIndex++
        $path = Join-Path $here ("merged-{0}.shot-{1:d2}.png" -f $Label, $shotIndex)
        $e = ""
        $m = [NimbusCapture]::Shot($hwnd, $path, "print", [ref]$e)
        Write-Host ("t={0} shot={1} {2}" -f [math]::Round($elapsed,1), $shotIndex, $m)
    }
}

try { Stop-Process -Id $client.Id -Force -ErrorAction SilentlyContinue } catch {}
try { Stop-Process -Id $cmd.Id -Force -ErrorAction SilentlyContinue } catch {}

# --- timeline: bracket every crash line by the nearest preceding timestamp ---
$lines = @(Get-Content -LiteralPath $merged -ErrorAction SilentlyContinue)
$out = @()
$lastStamp = "(no preceding timestamped line)"
foreach ($ln in $lines) {
    if ($ln -match "^\d\d:\d\d:\d\d") { $lastStamp = $ln }
    if ($ln -match "\[crash\]|libunwind|Assertion|abort") {
        $out += "---- last stdout line before the fault ----`n$lastStamp`n---- fault line ----`n$ln`n"
    }
}
$out | Set-Content -LiteralPath $timeline -Encoding UTF8
Write-Host "timeline written: $timeline ($($out.Count) fault entries)"
