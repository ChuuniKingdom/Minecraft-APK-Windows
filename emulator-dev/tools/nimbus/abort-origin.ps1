# NIMBUS - identify the raiser of EXCEPTION_OTHER code=0x20474343 (issue #16).
#
# Why this runner exists:
#   The AV Phase 1 runs showed 3 x "EXCEPTION_OTHER code=0x20474343" per run,
#   all inside the 2.5 s startup window, and the guest kept running for the
#   whole 40 s afterwards (1.9 M draws).  That is impossible if the guest's
#   abort() reached libc-shim's api_abort(), because that path prints
#   "[shim] guest abort: ..." and then TerminateProcess(GetCurrentProcess(),134).
#   The port itself never raises this code (grep for RaiseException over
#   libc-shim / mcpelauncher-client / mcpelauncher-linker finds nothing), and
#   the code is not in any port source file.
#
#   So the code has to come from the Windows side.  The port already has the
#   instrument for it: MCPELAUNCHER_CRASH_TRACE=full makes crash_trace's
#   vectored handler print the faulting ip and the faulting stack, and
#   formatAddress() resolves each address to "module+offset" through
#   GetModuleHandleExW(FROM_ADDRESS).  One 14 s run is enough: the abort
#   happens at t ~ 1.0 s.
#
# Usage: powershell -File abort-origin.ps1 [-Seconds 14] [-Label origin1]

param(
    [int]$Seconds = 14,
    [string]$Label = "origin1",
    [string]$Exe = "",
    [string]$GameDir = "",
    [string]$DataDir = "../data",
    [string]$WorkDir = ""
)

$ErrorActionPreference = "Continue"
$here = $PSScriptRoot
$repoRoot = (Resolve-Path (Join-Path $here "..\..\..")).Path
if (-not $WorkDir) { $WorkDir = Join-Path $repoRoot "emulator-dev\nimbus-workspace" }
if (-not $GameDir) { $GameDir = Join-Path $repoRoot "emulator-dev\android-root\game" }
if (-not $Exe) { $Exe = Join-Path $repoRoot "emulator-dev\build-stage5-nimbus\client\mcpelauncher-client.exe" }
if (-not (Test-Path $Exe)) { Write-Host "ABORT_ORIGIN_FAILED client not found: $Exe"; exit 3 }
if (-not (Test-Path $WorkDir)) { New-Item -ItemType Directory -Force -Path $WorkDir | Out-Null }

$env:PATH = "C:\msys64\clang64\bin;" + $env:PATH
$env:MCPELAUNCHER_CRASH_TRACE = "full"
$env:MCPELAUNCHER_CRASH_QUIET = "repairable"
$env:MCPELAUNCHER_CRASH_MAX = "100000"
$env:MCPELAUNCHER_POLL_REAL = "3"

$merged = Join-Path $WorkDir "abort-$Label.log"
if (Test-Path $merged) { Remove-Item $merged -Force }
$cmdFile = Join-Path $WorkDir "run-abort-$Label.cmd"
@(
    "@echo off",
    "cd /d `"$GameDir`"",
    "`"$Exe`" --data-dir `"$DataDir`" > `"$merged`" 2>&1"
) | Set-Content -LiteralPath $cmdFile -Encoding ASCII

$cmd = Start-Process -FilePath "cmd.exe" -ArgumentList "/c", "`"$cmdFile`"" -WorkingDirectory $GameDir -PassThru -WindowStyle Hidden
$client = $null
for ($k = 0; $k -lt 40; $k++) {
    Start-Sleep -Milliseconds 500
    $c = @(Get-Process -Name "mcpelauncher-client" -ErrorAction SilentlyContinue |
           Sort-Object StartTime -Descending | Select-Object -First 1)
    if ($c.Count -gt 0) { $client = $c[0]; break }
}
if (-not $client) {
    Write-Host "ABORT_ORIGIN_FAILED no client process"
    try { Stop-Process -Id $cmd.Id -Force -ErrorAction SilentlyContinue } catch {}
    exit 3
}

$start = Get-Date
while (((Get-Date) - $start).TotalSeconds -lt $Seconds) {
    Start-Sleep -Milliseconds 400
    if ($client.HasExited) { break }
}
$wall = [math]::Round(((Get-Date) - $start).TotalSeconds, 1)
try { Stop-Process -Id $client.Id -Force -ErrorAction SilentlyContinue } catch {}
try { Stop-Process -Id $cmd.Id -Force -ErrorAction SilentlyContinue } catch {}
Start-Sleep -Milliseconds 300

$lines = @(Get-Content -LiteralPath $merged -ErrorAction SilentlyContinue)
Write-Host ("log lines: {0}  wall: {1}s  log: {2}" -f $lines.Count, $wall, $merged)

$hit = -1
for ($i = 0; $i -lt $lines.Count; $i++) {
    if ($lines[$i] -match "code=0x20474343") { $hit = $i; break }
}
if ($hit -lt 0) {
    Write-Host "ABORT_ORIGIN: no 0x20474343 line in the log"
    exit 4
}
$from = [math]::Max(0, $hit - 3)
$to = [math]::Min($lines.Count - 1, $hit + 120)
Write-Host "----- context around the first 0x20474343 (lines $($from + 1)..$($to + 1)) -----"
$lines[$from..$to] | ForEach-Object { Write-Host $_ }
exit 0
