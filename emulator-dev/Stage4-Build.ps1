# MCEmulator Stage 4 - build and run the launcher-core sonar:
#   1. mcpelauncher-core (the full launcher runtime layer) compiles and links
#      on Windows on top of the stage 1-3 stack (linker, libc-shim, jnivm,
#      logger, file-util, mcpelauncher-common, minecraft-imported-symbols)
#   2. MinecraftUtils::setupHybris() registers the virtual libraries and the
#      guest SysV variadic bridge ELF takes over __android_log_print /
#      __android_log_assert / mcpelauncher_log
#   3. a real Android probe ELF calls those variadic entry points plus the
#      bridged variadic CallStaticIntMethod slot; the host verifies the
#      formatted log output and the JNI return value.
$ErrorActionPreference = 'Continue'
$dev = $PSScriptRoot
$log = Join-Path $dev 'Stage4-Build-Log.txt'
if (Test-Path $log) { Remove-Item $log -Force -Confirm:$false }

function Log([string]$message) {
    $message | Tee-Object -FilePath $log -Append
}
function Capture([scriptblock]$body) {
    $output = & $body 2>&1
    $output | ForEach-Object {
        $line = "$_"
        $line | Tee-Object -FilePath $log -Append | Out-Null
        Write-Host $line
    }
    return $LASTEXITCODE
}

Log "MCEmulator Stage 4 build - $(Get-Date -Format s)"
$msys = 'C:\msys64'
$cmake = Join-Path $msys 'clang64\bin\cmake.exe'
if (-not (Test-Path $cmake)) {
    Log "STAGE4_FAILED (MSYS2 CLANG64 toolchain missing; run Stage1-Build.ps1 first)"
    exit 1
}
$env:PATH = (Join-Path $msys 'clang64\bin') + ';' + $env:PATH
$build = Join-Path $dev 'build-stage4'

Log "=== CMake configure (full core stack) ==="
if ((Capture { & $cmake -S (Join-Path $dev 'stage4') -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release }) -ne 0) {
    Log "STAGE4_FAILED (configure)"
    exit 1
}
Log "=== Build (mcpelauncher-core + guest SysV bridge) ==="
if ((Capture { & $cmake --build $build }) -ne 0) {
    Log "STAGE4_FAILED (build errors above)"
    exit 1
}
Log "=== Run launcher-core sonar with the Android probe ELF ==="
$exit = (Capture { & (Join-Path $build 'stage4.exe') (Join-Path $build 'test.so') })
$combined = Get-Content $log -Raw
$checks = [ordered]@{
    'sonar'                = $combined -match 'STAGE4A_SONAR_OK'
    'android log fmt'      = $combined -match '\[S4L\] int=42 str=ok dbl=2\.5'
    'mod log fmt (%ld 64)' = $combined -match '\[S4M\] mod=7 arg 1234567890'
    'wide %ld (>2^31)'     = $combined -match 'big=9000000000'
    'wide pad line'        = $combined -match 'tail=ok'
    'libz round trip'      = $combined -match '\[S4Z\] zlib ok in=31 out=\d+ crc=[0-9a-f]+'
    'libm shim sin/pow'    = $combined -match '\[S4M2\] sin\(0\.5\)=0\.47942[56] pow=1024\.0'
    'libm registered'      = $combined -match 'libm\.so virtual library: [^ ]'
}
$failed = @($checks.GetEnumerator() | Where-Object { -not $_.Value })
foreach ($kv in $checks.GetEnumerator()) {
    Log ("check {0}: {1}" -f $kv.Key, ($(if ($kv.Value) { 'OK' } else { 'FAIL' })))
}
if ($exit -eq 0 -and $failed.Count -eq 0) {
    Log "STAGE4_SONAR_OK - launcher core links on Windows; guest SysV bridge serves __android_log_print/__android_log_assert/mcpelauncher_log with correct va_list decoding (incl. 64-bit %ld normalization); production setupHybris path verified"
    Log "STAGE4_DONE (next: mcpelauncher-client + game-window, then the real APK)"
    exit 0
}
Log "STAGE4_FAILED (harness exit $exit, failed checks: $($failed.Name -join ', ') - see above)"
exit $exit
