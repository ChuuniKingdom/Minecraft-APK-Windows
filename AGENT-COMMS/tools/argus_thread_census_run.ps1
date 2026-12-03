# ARGUS - run a client, then take an all-thread census of the stalled process.
#
# argus_rip_census.py only looks at the hottest threads.  The 39% stall needs
# the opposite: the thread that is *parked* is the one that never advances the
# progress bar, and a parked thread never shows up in a CPU ranking.  This
# runner starts the client, reads the guest's load base out of the log ("Minecraft
# is at offset 0x..."), and hands it to argus_thread_census.py so that the
# guest frames on every stack can be named.
#
# MCPELAUNCHER_WAIT_TRACE=1 is on: the port's wait tracer prints the guest's
# own thread name (pthread_setname_np) next to every shim wait that held a
# thread for more than two seconds, which is how a parked guest thread is
# identified by name instead of by address.
#
# Usage:
#   powershell -NoProfile -ExecutionPolicy Bypass -File argus_thread_census_run.ps1 `
#       -Exe <client.exe> -WorkDir <game dir> -DataDir <data dir> -OutDir <dir> `
#       [-WarmupSec 15] [-StackBytes 32768] [-Frames 14] [-WaitTrace 1]
param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [Parameter(Mandatory = $true)][string]$WorkDir,
    [Parameter(Mandatory = $true)][string]$DataDir,
    [Parameter(Mandatory = $true)][string]$OutDir,
    [int]$WarmupSec = 15,
    [int]$StackBytes = 32768,
    [int]$Frames = 14,
    [double]$CpuWindow = 3.0,
    [string]$WaitTrace = "1",
    [string]$GuestSym = ""
)

$ErrorActionPreference = 'Continue'
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Definition
if (-not $scriptDir) { $scriptDir = (Get-Location).Path }
$repoRoot = (Resolve-Path (Join-Path $scriptDir "..\..")).Path
if (-not (Test-Path $OutDir)) { New-Item -ItemType Directory -Force -Path $OutDir | Out-Null }
$Exe = (Resolve-Path $Exe).Path
$WorkDir = (Resolve-Path $WorkDir).Path
if (-not $GuestSym) {
    $GuestSym = Join-Path $repoRoot "emulator-dev\gamma-workspace\mcpe-dynsyms.txt"
}

$out = Join-Path $OutDir "client.out.txt"
$err = Join-Path $OutDir "client.err.txt"
foreach ($f in @($out, $err)) { if (Test-Path $f) { Remove-Item $f -Force -Confirm:$false } }

$env:MCPELAUNCHER_WAIT_TRACE = $WaitTrace
$env:MCPELAUNCHER_CRASH_QUIET = "repairable"
$env:MCPELAUNCHER_CRASH_MAX = "100000"
$clientDir = Split-Path -Parent $Exe
$buildDir = Split-Path -Parent $clientDir
$env:PATH = "C:\msys64\clang64\bin;$clientDir;$buildDir;" + $env:PATH

$p = Start-Process -FilePath $Exe `
    -ArgumentList @("--data-dir", "`"$DataDir`"") `
    -WorkingDirectory $WorkDir `
    -RedirectStandardOutput $out `
    -RedirectStandardError $err `
    -PassThru
$null = $p.Handle
Write-Host ("ARGUS-ALLTHREAD client started pid=" + $p.Id + " exe=" + $Exe)

Start-Sleep -Seconds $WarmupSec
if ($p.HasExited) {
    Write-Host ("ARGUS-ALLTHREAD client already exited code=" + $p.ExitCode)
} else {
    $guestBase = 0
    if (Test-Path $out) {
        $m = Select-String -Path $out -Pattern "Minecraft is at offset 0x([0-9a-fA-F]+)" | Select-Object -First 1
        if ($m) { $guestBase = [Convert]::ToInt64($m.Matches[0].Groups[1].Value, 16) }
    }
    Write-Host ("ARGUS-ALLTHREAD guest base = 0x" + $guestBase.ToString("x"))
    $census = Join-Path $OutDir "census-all.txt"
    & python -I (Join-Path $scriptDir "argus_thread_census.py") `
        --pid $p.Id --guest-base ("0x" + $guestBase.ToString("x")) `
        --guest-sym $GuestSym --stack-bytes $StackBytes --frames $Frames `
        --cpu-window $CpuWindow --out $census
    Write-Host ("ARGUS-ALLTHREAD census: " + $census)
}

Start-Sleep -Seconds 3
if (-not $p.HasExited) {
    Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
    Write-Host "ARGUS-ALLTHREAD client stopped"
} else {
    Write-Host ("ARGUS-ALLTHREAD client exited on its own code=" + $p.ExitCode)
}

Write-Host "=== wait-trace (guest thread names of long waits) ==="
if (Test-Path $err) {
    Select-String -Path $err -Pattern "\[wait-trace\]" | Select-Object -First 40 | ForEach-Object {
        Write-Host ("    " + $_.Line)
    }
}
Write-Host "=== stderr: non-normalize lines (last 40) ==="
if (Test-Path $err) {
    Get-Content $err | Where-Object { $_ -notmatch "unable to normalize" -and $_ -notmatch "notifylldb" } |
        Select-Object -Last 40 | ForEach-Object { Write-Host ("    " + $_) }
}
Write-Host "=== stdout: last 25 lines ==="
if (Test-Path $out) {
    Get-Content $out | Select-Object -Last 25 | ForEach-Object { Write-Host ("    " + $_) }
}
