# MCEmulator Stage 5 - build mcpelauncher-client + game-window on Windows (BETA)
# Prereqs: emulator-dev\external\ populated (tools\beta-fetch-externals.ps1) and
#          stage4 stack green. MSYS2 CLANG64 toolchain (same as Stage 1-4).
# Smoke test: mcpelauncher-client.exe --version creates a real 32x32 GLFW window,
#             queries GL vendor/renderer/version, then exits 0.
param(
    [string]$BuildDirectory = 'build-stage5',
    [string]$LogFile = 'Stage5-Build-Log.txt'
)
$ErrorActionPreference = 'Continue'
$dev = $PSScriptRoot
$build = if ([System.IO.Path]::IsPathRooted($BuildDirectory)) {
    $BuildDirectory
} else {
    Join-Path $dev $BuildDirectory
}
$log = if ([System.IO.Path]::IsPathRooted($LogFile)) {
    $LogFile
} else {
    Join-Path $dev $LogFile
}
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

Log "MCEmulator Stage 5 build - $(Get-Date -Format s)"
$msys = 'C:\msys64'
$cmake = Join-Path $msys 'clang64\bin\cmake.exe'
if (-not (Test-Path $cmake)) {
    Log "STAGE5_FAILED (MSYS2 CLANG64 toolchain missing)"
    exit 1
}
$env:PATH = (Join-Path $msys 'clang64\bin') + ';' + $env:PATH

if (-not (Test-Path (Join-Path $dev 'external\argparser'))) {
    Log "STAGE5_FAILED (external deps missing - run emulator-dev\tools\beta-fetch-externals.ps1 first)"
    exit 1
}

# client CMakeLists does find_package(CURL REQUIRED) unconditionally (lib_http_client*)
$curlH = Join-Path $msys 'clang64\include\curl\curl.h'
if (-not (Test-Path $curlH)) {
    Log "STAGE5_FAILED (clang64 curl dev missing)"
    Log "  fix: C:\msys64\usr\bin\pacman.exe -S --needed mingw-w64-clang-x86_64-curl"
    exit 1
}
Log "prereq curl: OK ($curlH)"

Log "=== CMake configure (client superproject) ==="
# --fresh discards a cache generated under the workspace's former full-width
# Japanese path. Without it, CMake refuses the ASCII workspace path and Ninja
# tries to recreate the old path outside the sandbox.
if ((Capture { & $cmake --fresh -S (Join-Path $dev 'stage5') -B $build -G Ninja -DCMAKE_BUILD_TYPE=Release }) -ne 0) {
    Log "STAGE5_FAILED (configure)"
    exit 1
}
Log "=== Build (mcpelauncher-client + game-window + stack) ==="
if ((Capture { & $cmake --build $build }) -ne 0) {
    Log "STAGE5_FAILED (build errors above)"
    exit 1
}
Log "=== Smoke test: client --version (creates a real GLFW window) ==="
$exit = (Capture { & (Join-Path $build 'client\mcpelauncher-client.exe') --version })
$combined = Get-Content $log -Raw
$checks = [ordered]@{
    'GL vendor'   = $combined -match 'GL Vendor:\s*\S+'
    'GL renderer' = $combined -match 'GL Renderer:\s*\S+'
    'GL version'  = $combined -match 'GL Version:\s*\S+'
    'bridge.so beside client' = Test-Path (Join-Path $build 'client\bridge.so')
    'bridge-libc.so beside client' = Test-Path (Join-Path $build 'client\bridge-libc.so')
}
$failed = @($checks.GetEnumerator() | Where-Object { -not $_.Value })
foreach ($kv in $checks.GetEnumerator()) {
    Log ("check {0}: {1}" -f $kv.Key, ($(if ($kv.Value) { 'OK' } else { 'FAIL' })))
}
if ($exit -eq 0 -and $failed.Count -eq 0) {
    Log "STAGE5_SONAR_OK - mcpelauncher-client builds and creates a native window on Windows (GLFW/WGL), GL context queried"
    Log "STAGE5_DONE (next: launch the real game from android-root\game)"
    exit 0
}
Log "STAGE5_FAILED (smoke exit $exit, failed checks: $($failed.Name -join ', ') - see above)"
exit $exit
