# MCEmulator Stage 3A + 3B - build and run the jnivm JNI bridge sonar:
# Stage 3A: a real Android ELF runs JNI_OnLoad (JavaVM GetEnv, JNIEnv table
#   calls, RegisterNatives), attaches a guest thread, and the host invokes
#   the guest-registered native back through jnivm.
# Stage 3B: the host SysV va_list walker decodes guest *MethodV calls
#   (int/float/interleaved I/F/J/object), and a guest-ELF SysV variadic
#   bridge serves the variadic Call*Method slots.
$ErrorActionPreference = 'Continue'
$dev = $PSScriptRoot
$log = Join-Path $dev 'Stage3-Build-Log.txt'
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

Log "MCEmulator Stage 3A+3B build - $(Get-Date -Format s)"
$msys = 'C:\msys64'
$cmake = Join-Path $msys 'clang64\bin\cmake.exe'
$clang = Join-Path $msys 'clang64\bin\clang++.exe'
if (-not (Test-Path $cmake) -or -not (Test-Path $clang)) {
    Log "STAGE3A_FAILED (MSYS2 CLANG64 toolchain missing; run Stage1-Build.ps1 first)"
    exit 1
}
$env:PATH = (Join-Path $msys 'clang64\bin') + ';' + $env:PATH
$build = Join-Path $dev 'build-stage3'

Log "=== CMake configure ==="
if ((Capture { & $cmake -S (Join-Path $dev 'stage3') -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release }) -ne 0) {
    Log "STAGE3A_FAILED (configure)"
    exit 1
}
Log "=== Build (jnivm with SysV va_list walker + bridge) ==="
if ((Capture { & $cmake --build $build }) -ne 0) {
    Log "STAGE3A_FAILED (build errors above)"
    exit 1
}
Log "=== Run real Android ELF through the jnivm JNI bridge ==="
$exit = (Capture { & (Join-Path $build 'stage3.exe') (Join-Path $build 'test.so') })
if ($exit -eq 0) {
    Log "STAGE3A_SONAR_OK - guest JNI_OnLoad, JNIEnv table calls, RegisterNatives, thread attach and host->guest native invoke executed"
    Log "STAGE3B_SONAR_OK - SysV va_list walker decodes guest *MethodV calls (int/float/IFJ/object); guest-ELF SysV bridge serves the variadic Call*Method slots"
    Log "STAGE3B_DONE (full jnivm coverage, mcpelauncher-core and Minecraft are not complete yet)"
    exit 0
}
Log "STAGE3A_FAILED (harness exit $exit - see above)"
exit $exit
