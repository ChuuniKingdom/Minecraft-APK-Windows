# Stage 5 core lane (ALPHA) - build and run the libminecraftpe.so dry-run loader.
#   1. the stage4-proven core stack links into mcpeprobe.exe
#   2. the real Android ELFs from android-root load through the ported linker
#   3. the log must show every load step ok and the MCPE_LOAD_OK verdict
$ErrorActionPreference = 'Continue'
$dev = Split-Path -Parent $PSScriptRoot
$probe = $PSScriptRoot
$log = Join-Path $probe 'McpeProbe-Build-Log.txt'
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

Log "MCEmulator MCPE load probe - $(Get-Date -Format s)"
$msys = 'C:\msys64'
$cmake = Join-Path $msys 'clang64\bin\cmake.exe'
if (-not (Test-Path $cmake)) {
    Log "MCPEPROBE_FAILED (MSYS2 CLANG64 toolchain missing)"
    exit 1
}
$env:PATH = (Join-Path $msys 'clang64\bin') + ';' + $env:PATH
$build = Join-Path $probe 'build'

Log "=== CMake configure (core stack + mcpeprobe) ==="
# The project directory was moved from a full-width Japanese name to the
# current ASCII path. CMake refuses a cache created for a different source
# directory, so always regenerate this isolated probe cache. This keeps the
# probe reproducible without touching the canonical Stage 5 build tree.
if ((Capture { & $cmake --fresh -S $probe -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release }) -ne 0) {
    Log "MCPEPROBE_FAILED (configure)"
    exit 1
}
Log "=== Build ==="
if ((Capture { & $cmake --build $build }) -ne 0) {
    Log "MCPEPROBE_FAILED (build errors above)"
    exit 1
}

$libdir = Join-Path $dev 'android-root\game\lib\x86_64'
if (-not (Test-Path (Join-Path $libdir 'libminecraftpe.so'))) {
    Log "MCPEPROBE_FAILED (game libs missing: $libdir)"
    exit 1
}
Log "=== Run dry-run loader against $libdir ==="
$exit = (Capture { & (Join-Path $build 'mcpeprobe.exe') $libdir })
$combined = Get-Content $log -Raw
$checks = [ordered]@{
    'boot'          = $combined -match '\[MCPE\] setupHybris complete'
    'stubs'         = $combined -match 'libEGL\.so / libandroid\.so stub tables registered'
    'libcxxshared'  = $combined -match 'step libc\+\+_shared\.so: ok base=0x'
    'playfab'       = $combined -match 'step libPlayFabMultiplayer\.so: ok base=0x'
    'httpclient'    = $combined -match 'step libHttpClient\.Android\.so: ok base=0x'
    'maesdk'        = $combined -match 'step libmaesdk\.so: ok base=0x'
    'minecraftpe'   = $combined -match 'step libminecraftpe\.so: ok base=0x'
    'jni exports'   = $combined -match 'exports JNI_OnLoad='
    'verdict'       = $combined -match 'MCPE_LOAD_OK'
}
$failed = @($checks.GetEnumerator() | Where-Object { -not $_.Value })
foreach ($kv in $checks.GetEnumerator()) {
    Log ("check {0}: {1}" -f $kv.Key, ($(if ($kv.Value) { 'OK' } else { 'FAIL' })))
}
if ($exit -eq 0 -and $failed.Count -eq 0) {
    Log "MCPEPROBE_OK - real Minecraft ELF chain (libc++_shared -> siblings -> libminecraftpe) dlopens through the ported linker on Windows; DT_NEEDED graph + eager relocations fully resolve"
    Log "MCPE_LOAD_DONE (next: client lane wires the window + JNI_OnLoad)"
    exit 0
}
Log "MCPEPROBE_FAILED (probe exit $exit, failed checks: $($failed.Name -join ', ') - see above)"
exit $exit
