# ARGUS - capture the guest's own (verbose) log during the startup window.
#
# Why: the port forwards the guest's `android.util.Log` calls, but only the
# error/warning levels are unconditional - the verbose/debug/info levels need
# MCPELAUNCHER_ANDROID_LOG=1 (emulator-dev/mcpelauncher-client/src/jni/android_log.h:13-16,
# :29-36).  The guest's Play Integrity service logs "Request Integrity Token"
# and "Finialize Integrity Check" (strings in libminecraftpe.so at 0x2570922 /
# 0x26eea32), so with the verbose switch on, the presence or absence of those
# lines is a *runtime* verdict on the "Play Integrity blocks the 39% stall"
# hypothesis - no rebuild, no source edit, env var only.
#
# The run is deliberately short (default 8 s): the interesting window is the
# first seconds, and verbose guest logging is emitted at a very high rate.
#
# Usage:
#   powershell -NoProfile -ExecutionPolicy Bypass -File argus_verbose_log_run.ps1 `
#       -Exe <client.exe> -WorkDir <game dir> -DataDir <data dir> -OutDir <dir> `
#       [-Seconds 8] [-AndroidLog 1] [-PollReal 3]
param(
    [Parameter(Mandatory = $true)][string]$Exe,
    [Parameter(Mandatory = $true)][string]$WorkDir,
    [Parameter(Mandatory = $true)][string]$DataDir,
    [Parameter(Mandatory = $true)][string]$OutDir,
    [int]$Seconds = 8,
    [string]$AndroidLog = "1",
    [string]$PollReal = "3"
)

$ErrorActionPreference = 'Continue'
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Definition
if (-not $scriptDir) { $scriptDir = (Get-Location).Path }

if (-not (Test-Path $OutDir)) { New-Item -ItemType Directory -Force -Path $OutDir | Out-Null }
$Exe = (Resolve-Path $Exe).Path
$WorkDir = (Resolve-Path $WorkDir).Path
if (-not (Test-Path $DataDir)) { New-Item -ItemType Directory -Force -Path $DataDir | Out-Null }
$DataDir = (Resolve-Path $DataDir).Path

$out = Join-Path $OutDir "client.verbose.out.txt"
$err = Join-Path $OutDir "client.verbose.err.txt"
foreach ($f in @($out, $err)) { if (Test-Path $f) { Remove-Item $f -Force -Confirm:$false } }

$env:MCPELAUNCHER_ANDROID_LOG = $AndroidLog
$env:MCPELAUNCHER_POLL_REAL = $PollReal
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
Write-Host ("ARGUS-VERBOSE client started pid=" + $p.Id + " exe=" + $Exe)

Start-Sleep -Seconds $Seconds
if (-not $p.HasExited) {
    Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
    Write-Host ("ARGUS-VERBOSE client stopped after " + $Seconds + "s")
} else {
    Write-Host ("ARGUS-VERBOSE client exited on its own code=" + $p.ExitCode)
}

# ---------------------------------------------------------------- summary ---
$patterns = @(
    "Request Integrity Token",
    "Finialize Integrity Check",
    "Finalize Integrity Check",
    "AndroidPlayIntegrityCheck",
    "IntegrityTokenService",
    "integrityToken",
    "PlayIntegrity",
    "requestIntegrityToken",
    "nativeSetIntegrityToken",
    "Realms",
    "getRealmsSkuPrefix",
    "createGooglePlayStore",
    "Store",
    "Marketplace",
    "marketplace",
    "Xal",
    "HttpClient",
    "HttpRequest",
    "MainActivity",
    "tick",
    "getFreeMemory",
    "ClassLoader",
    "abort",
    "Exception"
)
$hitFile = Join-Path $OutDir "verbose-hits.txt"
if (Test-Path $hitFile) { Remove-Item $hitFile -Force -Confirm:$false }
$lines = @()
if (Test-Path $out) { $lines = Get-Content $out }
Write-Host ("ARGUS-VERBOSE stdout lines=" + $lines.Count)
if (Test-Path $out) {
    $sz = [math]::Round((Get-Item $out).Length / 1MB, 2)
    Write-Host ("ARGUS-VERBOSE stdout size=" + $sz + " MiB")
}
foreach ($pat in $patterns) {
    $n = @($lines | Where-Object { $_ -like ("*" + $pat + "*") }).Count
    Write-Host ("ARGUS-VERBOSE pattern [" + $pat + "] hits=" + $n)
    if ($n -gt 0 -and $n -le 40) {
        $lines | Where-Object { $_ -like ("*" + $pat + "*") } | ForEach-Object {
            Add-Content -Path $hitFile -Value $_ -Encoding utf8
        }
    }
}
Write-Host ("ARGUS-VERBOSE hits file=" + $hitFile)
