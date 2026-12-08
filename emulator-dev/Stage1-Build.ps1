# MCEmulator Stage 1 - build & run the Windows port of the mcpelauncher ELF linker.
# Run from PowerShell:  powershell -ExecutionPolicy Bypass -File .\Stage1-Build.ps1
# Everything is logged to Stage1-Build-Log.txt in this folder.

$ErrorActionPreference = 'Continue'
$dev = $PSScriptRoot
$log = Join-Path $dev 'Stage1-Build-Log.txt'
if (Test-Path $log) { Remove-Item $log -Force }

function Log([string]$msg) {
    $msg | Tee-Object -FilePath $log -Append
}
function RunStep([string]$name, [scriptblock]$body) {
    Log ""
    Log "=== $name ==="
    $out = & $body 2>&1
    $out | ForEach-Object { "$_" } | Tee-Object -FilePath $log -Append | Out-Null
    return $LASTEXITCODE
}

Log "MCEmulator Stage 1 build - $(Get-Date -Format s)"
Log "dev dir: $dev"

# ---------------------------------------------------------------- step 1: submodules
# libunwind (fake-jni submodule) ships a file named aux/config.guess; "aux" is a
# reserved device name on Windows, so relax NTFS protection for that repo only.
$fj = Join-Path $dev 'fake-jni'
if (Test-Path $fj) { & git -C $fj config core.protectNTFS false 2>$null }

# (skipped once configured: on later runs git refuses to "overwrite" our
#  materialized symlink copies, which is harmless noise we can avoid)
$reposWithSubs = @()
if (-not (Test-Path (Join-Path $dev 'build-stage1\CMakeCache.txt'))) {
    $reposWithSubs = Get-ChildItem $dev -Directory | Where-Object {
        Test-Path (Join-Path $_.FullName '.gitmodules')
    }
}
foreach ($r in $reposWithSubs) {
    Log ""
    Log "--- submodules: $($r.Name) ---"
    $out = & git -C $r.FullName submodule update --init --recursive 2>&1
    $out | ForEach-Object { "$_" } | Tee-Object -FilePath $log -Append | Out-Null
}
# libunwind: the clone succeeds but checkout fails on the reserved name "aux";
# relax NTFS protection inside that submodule and retry once.
$lu = Join-Path $dev 'fake-jni\libunwind'
if (Test-Path (Join-Path $lu '.git')) {
    & git -C $lu config core.protectNTFS false 2>$null
    $out = & git -C (Join-Path $dev 'fake-jni') submodule update --init --recursive 2>&1
    $out | ForEach-Object { "$_" } | Tee-Object -FilePath $log -Append | Out-Null
}

# ---------------------------------------------------------------- step 1b: materialize git symlinks
# These repos use symlinks (e.g. include/android -> bionic/libc/include/android).
# On Windows, git checks them out as text files / empty dirs unless developer
# mode is on, so we replace each one with a real copy of its target.
function Repair-Symlinks([string]$repo) {
    if (-not (Test-Path (Join-Path $repo '.git'))) { return }
    $entries = & git -C $repo ls-files -s 2>$null
    foreach ($e in $entries) {
        if ($e -match '^120000\s+([0-9a-f]{40})\s+\d\t(.*)$') {
            $sha = $Matches[1]; $rel = $Matches[2]
            $target = (& git -C $repo cat-file blob $sha 2>$null) -join ''
            if (-not $target) { continue }
            $dest = Join-Path $repo $rel
            $relDir = Split-Path $rel -Parent
            if ($relDir) { $base = Join-Path $repo $relDir } else { $base = $repo }
            $src  = [System.IO.Path]::GetFullPath((Join-Path $base $target))
            if (-not (Test-Path $src)) { Log "  symlink target missing: $rel -> $target"; continue }
            if (Test-Path $dest) { Remove-Item $dest -Recurse -Force }
            $destDir = Split-Path $dest -Parent
            if (-not (Test-Path $destDir)) { New-Item -ItemType Directory -Force $destDir | Out-Null }
            if (Test-Path $src -PathType Container) {
                # create the destination dir first, otherwise Copy-Item renames
                # the first child onto $dest instead of copying into it
                New-Item -ItemType Directory -Force $dest | Out-Null
                Copy-Item (Join-Path $src '*') $dest -Recurse -Force
            } else {
                Copy-Item $src $dest -Force
            }
        }
    }
}
Log ""
Log "--- materializing git symlinks (Windows checkout fix) ---"
$gitRepos = Get-ChildItem $dev -Directory | Where-Object { Test-Path (Join-Path $_.FullName '.git') }
foreach ($g in $gitRepos) {
    Repair-Symlinks $g.FullName
    Get-ChildItem $g.FullName -Directory | ForEach-Object { Repair-Symlinks $_.FullName }
}

# ---------------------------------------------------------------- step 2: MSYS2 base
$msys = 'C:\msys64'
$bash = Join-Path $msys 'usr\bin\bash.exe'
if (-not (Test-Path $bash)) {
    Log ""
    Log "=== Installing MSYS2 base ==="
    $out = & winget install --id MSYS2.MSYS2 -e --silent --accept-source-agreements --accept-package-agreements 2>&1
    $out | ForEach-Object { "$_" } | Tee-Object -FilePath $log -Append | Out-Null
}
if (-not (Test-Path $bash)) {
    Log "FAILED: $bash not found after MSYS2 install attempt."
    Log "Install MSYS2 manually from https://www.msys2.org then re-run this script."
    Log "STAGE1_FAILED"
    exit 1
}
Log ""
Log "=== MSYS2 base found: $msys ==="

# ---------------------------------------------------------------- step 3: CLANG64 toolchain via pacman
# (a fresh MSYS2 install contains only the msys subsystem; clang lives in the
#  clang64 environment and is installed through pacman)
$pkgs = 'mingw-w64-clang-x86_64-clang mingw-w64-clang-x86_64-cmake mingw-w64-clang-x86_64-ninja mingw-w64-clang-x86_64-zlib mingw-w64-clang-x86_64-lld'
$out = & $bash -lc "pacman -Sy --noconfirm" 2>&1
$out | ForEach-Object { "$_" } | Tee-Object -FilePath $log -Append | Out-Null
foreach ($i in 1..2) {
    $out = & $bash -lc "pacman -S --needed --noconfirm $pkgs" 2>&1
    $out | ForEach-Object { "$_" } | Tee-Object -FilePath $log -Append | Out-Null
    if ($LASTEXITCODE -eq 0) { break }
}

$clangxx = Join-Path $msys 'clang64\bin\clang++.exe'
if (-not (Test-Path $clangxx)) {
    Log "FAILED: $clangxx still missing after pacman - see log above."
    Log "STAGE1_FAILED"
    exit 1
}
Log ""
Log "=== CLANG64 toolchain ready: $clangxx ==="

# ---------------------------------------------------------------- step 4: configure + build
$env:PATH = (Join-Path $msys 'clang64\bin') + ';' + $env:PATH
$stage1 = Join-Path $dev 'stage1'
$build  = Join-Path $dev 'build-stage1'

Log ""
Log "=== CMake configure ==="
$out = & (Join-Path $msys 'clang64\bin\cmake.exe') -S $stage1 -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release 2>&1
$out | ForEach-Object { "$_" } | Tee-Object -FilePath $log -Append | Out-Null
if ($LASTEXITCODE -ne 0) { Log "STAGE1_FAILED (configure)"; exit 1 }

Log ""
Log "=== Build (this is where the first port errors will show) ==="
$out = & (Join-Path $msys 'clang64\bin\cmake.exe') --build $build 2>&1
$out | ForEach-Object { "$_" } | Tee-Object -FilePath $log -Append | Out-Null
if ($LASTEXITCODE -ne 0) { Log "STAGE1_FAILED (build errors - see above / log)"; exit 1 }

# ---------------------------------------------------------------- step 5: run the harness
Log ""
Log "=== Run harness ==="
$exe = Join-Path $build 'stage1.exe'
$so  = Join-Path $build 'test.so'
$out = & $exe $so 2>&1
$exit = $LASTEXITCODE
$out | ForEach-Object { "$_" } | Tee-Object -FilePath $log -Append | Out-Null

if ($exit -eq 0) {
    Log ""
    Log "STAGE1_SONAR_OK - Android ELF .so loaded and executed on Windows"
    Log "STAGE1_DONE"
} else {
    Log ""
    Log "STAGE1_FAILED (harness exit $exit - see above / log)"
}
