# MCEmulator Stage 2B - build and run the expanded libc-shim bridge
# (threads/mutex/sem from 2A, plus cond, rwlock, pthread_once, TLS keys, clocks).
$ErrorActionPreference = 'Continue'
$dev = $PSScriptRoot
$log = Join-Path $dev 'Stage2-Build-Log.txt'
if (Test-Path $log) { Remove-Item $log -Force -Confirm:$false }

function Log([string]$message) {
    $message | Tee-Object -FilePath $log -Append
}
function Capture([scriptblock]$body) {
    $output = & $body 2>&1
    $output | ForEach-Object { "$_" } | Tee-Object -FilePath $log -Append | Out-Null
    return $LASTEXITCODE
}

Log "MCEmulator Stage 2B build - $(Get-Date -Format s)"
$msys = 'C:\msys64'
$cmake = Join-Path $msys 'clang64\bin\cmake.exe'
$clang = Join-Path $msys 'clang64\bin\clang++.exe'
if (-not (Test-Path $cmake) -or -not (Test-Path $clang)) {
    Log "STAGE2B_FAILED (MSYS2 CLANG64 toolchain missing; run Stage1-Build.ps1 first)"
    exit 1
}
$env:PATH = (Join-Path $msys 'clang64\bin') + ';' + $env:PATH
$build = Join-Path $dev 'build-stage2'

Log "=== CMake configure ==="
if ((Capture { & $cmake -S (Join-Path $dev 'stage2') -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release }) -ne 0) {
    Log "STAGE2B_FAILED (configure)"
    exit 1
}
Log "=== Build ==="
if ((Capture { & $cmake --build $build }) -ne 0) {
    Log "STAGE2B_FAILED (build errors above)"
    exit 1
}
Log "=== Run real Android ELF against Windows libc-shim ==="
$exit = (Capture { & (Join-Path $build 'stage2.exe') (Join-Path $build 'test.so') (Join-Path $build 'probe-data.txt') })
if ($exit -eq 0) {
    Log "STAGE2B_SONAR_OK - guest libc, files, threads, mutexes, semaphores, condvars, rwlocks, once, TLS and clocks executed"
    Log "STAGE2B_DONE (full libc-shim and Minecraft are not complete yet)"
    exit 0
}
Log "STAGE2B_FAILED (harness exit $exit - see above)"
exit $exit
