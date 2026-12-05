# nonascii-datadir-selftest.ps1 - acceptance test for the non-ASCII path fix
# (GitHub issue #42, section 780 in AGENT-COMMS).
#
# The port names every path in UTF-8, but the C runtime hands out narrow
# paths in the process ANSI code page (CP932 on a Japanese Windows).  Before
# the fix, a data directory whose path was not pure ASCII split into three
# different names (UTF-8 mkdir / ANSI ofstream / UTF-8 shim read), the guest
# could not read the fake /proc/cpuinfo, and the guest aborted with
# "cpuinfo_get_packages_count called before cpuinfo is initialized" (exit
# 134).  The same split hit the environment path: APPDATA / LOCALAPPDATA /
# USERPROFILE were read with getenv(), so a Japanese user name in the profile
# path broke the default data directory as well.
#
# This script runs the client in three arms and checks the result on disk:
#
#   ascii    --data-dir with an ASCII leaf name (control)
#   jp       --data-dir with a Japanese leaf name
#   env-jp   no --data-dir; APPDATA / LOCALAPPDATA / USERPROFILE point into a
#             Japanese-named profile
#
# Every arm uses a throwaway directory under %TEMP% and a child-process-only
# environment, so the signed-in profile of the user is never touched.  The
# client is killed after the window - only the printed log is captured, no
# screen capture.
#
# Run:
#   powershell -NoProfile -ExecutionPolicy Bypass -File nonascii-datadir-selftest.ps1 `
#       -Exe <path to mcpelauncher-client.exe>
#
# Prints NONASCII_DATADIR_SELFTEST_OK <n>/<n> and exits 0 when every check
# passed; exits 1 otherwise.
param(
    [string]$Exe = '',
    [string]$WorkDir = '',
    [int]$TimeoutSec = 25,
    [string]$OutDir = '',
    [switch]$Keep
)

$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$repo = (Resolve-Path (Join-Path $here '..\..\..')).Path

if ([string]::IsNullOrEmpty($WorkDir)) {
    $WorkDir = Join-Path $repo 'emulator-dev\android-root\game'
}
if (-not (Test-Path -LiteralPath $WorkDir)) {
    Write-Host "FAIL: game working directory not found: $WorkDir"
    Write-Host '      the README asks for apks/ and emulator-dev/android-root/ to be placed by hand'
    exit 1
}

# --- pick the client exe -----------------------------------------------------
if ([string]::IsNullOrEmpty($Exe)) {
    $candidates = @(Get-ChildItem -Path (Join-Path $repo 'emulator-dev') -Directory -Filter 'build-*' -ErrorAction SilentlyContinue |
        ForEach-Object { Join-Path $_.FullName 'client\mcpelauncher-client.exe' } |
        Where-Object { Test-Path -LiteralPath $_ } |
        Sort-Object { (Get-Item -LiteralPath $_).LastWriteTime } -Descending)
    if ($candidates.Count -eq 0) {
        Write-Host 'FAIL: no mcpelauncher-client.exe found under emulator-dev\build-*; pass -Exe'
        exit 1
    }
    $Exe = $candidates[0]
}
if (-not (Test-Path -LiteralPath $Exe)) {
    Write-Host "FAIL: exe not found: $Exe"
    exit 1
}
$Exe = (Resolve-Path -LiteralPath $Exe).Path

# The client loads bridge.so / bridge-libc.so from next to the exe.
foreach ($sidecar in @('bridge.so', 'bridge-libc.so')) {
    if (-not (Test-Path -LiteralPath (Join-Path (Split-Path -Parent $Exe) $sidecar))) {
        Write-Host "FAIL: $sidecar is missing next to $Exe (the client fail-fasts at startup without it)"
        exit 1
    }
}

if ([string]::IsNullOrEmpty($OutDir)) {
    $OutDir = Join-Path $env:TEMP ('nonascii-datadir-selftest-' + [guid]::NewGuid().ToString('N'))
}
New-Item -ItemType Directory -Path $OutDir -Force | Out-Null

$pass = 0
$fail = 0
$script:failures = @()

function Check([string]$name, [bool]$cond) {
    if ($cond) { $script:pass++; Write-Host ("PASS: {0}" -f $name) }
    else { $script:fail++; $script:failures += $name; Write-Host ("FAIL: {0}" -f $name) }
}

function Read-Log([string]$outFile, [string]$errFile) {
    $text = ''
    foreach ($f in @($outFile, $errFile)) {
        if (Test-Path -LiteralPath $f) { $text += [System.IO.File]::ReadAllText($f) }
    }
    return $text
}

# The leaf names are built from code points, not from literals in this file, so
# this file's own encoding cannot change what the client sees.
function New-Leaf([string]$kind) {
    switch ($kind) {
        'ascii' { return 'data-ascii' }
        'jp' { return 'data-' + [char]0x65E5 + [char]0x672C + [char]0x8A9E }   # U+65E5 U+672C U+8A9E
        'fffd' { return 'data-' + [char]0xFFFD + [char]0xFFFD + [char]0xFFFD }   # not in CP932
        default { throw "unknown leaf kind $kind" }
    }
}

function Find-Mojibake([string]$root) {
    # A U+FFFD in a directory name means the path bytes were decoded with the
    # wrong code page: the client wrote the file under a different name than
    # the one the guest looked at.
    $bad = @()
    foreach ($item in @(Get-ChildItem -LiteralPath $root -Recurse -Force -ErrorAction SilentlyContinue)) {
        foreach ($c in $item.Name.ToCharArray()) {
            if ([int]$c -eq 0xFFFD) { $bad += $item.FullName; break }
        }
    }
    return $bad
}

function Invoke-Arm([string]$arm, [string]$leaf, [string]$armRoot, [bool]$useEnv) {
    $outFile = Join-Path $OutDir "$arm.out.txt"
    $errFile = Join-Path $OutDir "$arm.err.txt"
    foreach ($f in @($outFile, $errFile)) {
        if (Test-Path -LiteralPath $f) { Remove-Item -LiteralPath $f -Force }
    }

    # the data dir (argv arms) or the profile root (env arm)
    $target = Join-Path $armRoot $leaf

    $saved = $null
    if ($useEnv) {
        $saved = @{}
        foreach ($name in @('APPDATA', 'LOCALAPPDATA', 'USERPROFILE')) {
            $saved[$name] = [Environment]::GetEnvironmentVariable($name)
        }
        $env:APPDATA = Join-Path $target 'AppData\Roaming'
        $env:LOCALAPPDATA = Join-Path $target 'AppData\Local'
        $env:USERPROFILE = $target
    }
    $env:MCPELAUNCHER_POLL_REAL = '3'
    $env:MCPELAUNCHER_CRASH_MAX = '100000'
    $env:PATH = 'C:\msys64\clang64\bin;' + $env:PATH

    $args = @()
    if (-not $useEnv) { $args = @('--data-dir', "`"$target`"") }

    $alive = $true
    try {
        # Start-Process rejects an empty ArgumentList, so the env arm (no
        # arguments at all) omits the parameter
        $startArgs = @{
            FilePath               = $Exe
            WorkingDirectory       = $WorkDir
            RedirectStandardOutput = $outFile
            RedirectStandardError  = $errFile
            PassThru               = $true
        }
        if ($args.Count -gt 0) { $startArgs['ArgumentList'] = $args }
        $p = Start-Process @startArgs
        if (-not $p.WaitForExit($TimeoutSec * 1000)) {
            try { $p.Kill() } catch {}
            $p.WaitForExit(5000) | Out-Null
        } else {
            $alive = $false
        }
    } finally {
        if ($null -ne $saved) {
            foreach ($name in $saved.Keys) {
                [Environment]::SetEnvironmentVariable($name, $saved[$name])
            }
        }
    }

    $text = Read-Log $outFile $errFile
    if ($useEnv) {
        $cpuinfo = Join-Path $target 'AppData\Roaming\mcpelauncher\proc\cpuinfo'
    } else {
        $cpuinfo = Join-Path $target 'proc\cpuinfo'
    }
    # the mojibake sibling appears next to the data dir, so the whole arm root
    # is scanned - not just the directory the client was told to use
    $mojibake = Find-Mojibake $armRoot

    Write-Host ''
    Write-Host ("ARM {0}: leaf code points {1}" -f $arm, (([int[]][char[]]$leaf) -join ','))
    Check "$arm survives the window" $alive
    Check "$arm no XNNPACK error" (-not $text.Contains('XNNPACK'))
    Check "$arm no guest abort" (-not $text.Contains('guest abort'))
    Check "$arm no stack overflow" (-not $text.Contains('EXCEPTION_STACK_OVERFLOW'))
    Check "$arm no access violation" (-not $text.Contains('EXCEPTION_ACCESS_VIOLATION'))
    Check "$arm guest read the cpuinfo" ($text.Contains('getCPUName'))
    Check "$arm proc\cpuinfo exists" (Test-Path -LiteralPath $cpuinfo)
    Check "$arm no mojibake sibling directory" ($mojibake.Count -eq 0)
}

Write-Host "EXE=$Exe"
Write-Host "WORKDIR=$WorkDir"
Write-Host "OUTDIR=$OutDir"
Write-Host "TIMEOUT=${TimeoutSec}s per arm"

try {
    # arm 1: ASCII data dir (control)
    $leaf = New-Leaf 'ascii'
    $armRoot = Join-Path $OutDir 'arm-ascii'
    New-Item -ItemType Directory -Path (Join-Path $armRoot $leaf) -Force | Out-Null
    Invoke-Arm 'ascii' $leaf $armRoot $false

    # arm 2: non-ASCII data dir
    $leaf = New-Leaf 'jp'
    $armRoot = Join-Path $OutDir 'arm-jp'
    New-Item -ItemType Directory -Path (Join-Path $armRoot $leaf) -Force | Out-Null
    Invoke-Arm 'jp' $leaf $armRoot $false

    # arm 3: non-ASCII profile in the environment (no --data-dir)
    $leaf = New-Leaf 'jp'
    $armRoot = Join-Path $OutDir 'arm-env'
    $profile = Join-Path $armRoot $leaf
    New-Item -ItemType Directory -Path (Join-Path $profile 'AppData\Roaming') -Force | Out-Null
    New-Item -ItemType Directory -Path (Join-Path $profile 'AppData\Local') -Force | Out-Null
    Invoke-Arm 'env-jp' $leaf $armRoot $true
} finally {
    if (-not $Keep -and (Test-Path -LiteralPath $OutDir)) {
        Remove-Item -LiteralPath $OutDir -Recurse -Force -ErrorAction SilentlyContinue
    } elseif (Test-Path -LiteralPath $OutDir) {
        Write-Host "kept: $OutDir"
    }
}

Write-Host ''
if ($fail -eq 0) {
    Write-Host ("NONASCII_DATADIR_SELFTEST_OK {0}/{1}" -f $pass, ($pass + $fail))
    exit 0
}
foreach ($f in $script:failures) { Write-Host "FAILED: $f" }
Write-Host ("NONASCII_DATADIR_SELFTEST_FAILED {0}/{1}" -f $fail, ($pass + $fail))
exit 1
