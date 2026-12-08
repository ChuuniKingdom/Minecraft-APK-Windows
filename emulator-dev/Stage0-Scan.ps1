# ============================================================
# MCEmulator :: Stage 0
# From-scratch Windows port of the Android-native Bedrock runtime.
# This script:
#   1. checks the build toolchain
#   2. clones the runtime sources (13 core repositories)
#   3. scans the code for Windows-incompatible sites (real port workload)
#   4. writes emulator-dev\PORT-REPORT.md
# ============================================================

$ErrorActionPreference = 'Continue'
$root = Split-Path $PSScriptRoot -Parent
$dev  = Join-Path $root 'emulator-dev'
New-Item -ItemType Directory -Force -Path $dev | Out-Null

$report = New-Object System.Collections.Generic.List[string]
$report.Add('# MCEmulator - Windows Port Report')
$report.Add('')
$report.Add('Generated: ' + (Get-Date -Format s))
$report.Add('')

Write-Host '=== MCEmulator Stage 0 ==='
Write-Host ''

# ---------- 1. toolchain ----------
Write-Host '[1/4] Checking toolchain ...'
$report.Add('## Toolchain')
$report.Add('')
$tools = @('git', 'cmake', 'ninja', 'python')
foreach ($t in $tools) {
    $c = Get-Command $t -ErrorAction SilentlyContinue
    if ($c) { $line = "$t : OK ($($c.Source))" } else { $line = "$t : MISSING" }
    Write-Host "  $line"
    $report.Add('- ' + $line)
}
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (Test-Path $vswhere) {
    $vs = & $vswhere -products * -latest -property displayName
    Write-Host "  msvc : OK ($vs)"
    $report.Add("- msvc : OK ($vs)")
} else {
    Write-Host '  msvc : MISSING (Visual Studio Build Tools not installed)'
    $report.Add('- msvc : MISSING (Visual Studio Build Tools not installed)')
}
$report.Add('')

# ---------- 2. clone ----------
Write-Host '[2/4] Cloning runtime sources ...'
$repos = @(
    'mcpelauncher-core', 'mcpelauncher-client', 'game-window', 'libc-shim',
    'android_bionic', 'mcpelauncher-linker', 'fake-jni', 'baron',
    'mcpelauncher-common', 'minecraft-symbols', 'minecraft-imported-symbols',
    'mcpelauncher-elfinfo', 'mcpelauncher-apkinfo'
)
$report.Add('## Sources')
$report.Add('')
$okClones = 0
foreach ($r in $repos) {
    $dst = Join-Path $dev $r
    if (-not (Test-Path $dst)) {
        git clone --quiet --depth 1 "https://github.com/minecraft-linux/$r" $dst 2>$null
    }
    if (Test-Path (Join-Path $dst '.git')) { $status = 'OK'; $okClones++ } else { $status = 'FAILED (git missing or network)' }
    Write-Host ("  {0}: {1}" -f $r, $status)
    $report.Add("- $r : $status")
}
$report.Add('')

if ($okClones -eq 0) {
    Write-Host 'No sources cloned - install git (https://git-scm.com) and run again.'
    $report | Set-Content -LiteralPath (Join-Path $dev 'PORT-REPORT.md') -Encoding utf8
    exit 1
}

# ---------- 3. scan for Windows blockers ----------
Write-Host '[3/4] Scanning for Windows-incompatible code (the real port workload) ...'
$patterns = [ordered]@{
    '__linux__ / __unix__ guards' = '__linux__|__unix__'
    '__APPLE__ guards'            = '__APPLE__'
    'epoll (Linux event loop)'    = 'epoll'
    'pthread-specific calls'      = 'pthread_(create|mutex|cond|rwlock|key)'
    'dlopen/dlsym'                = 'dl(o|_)open|dlsym|dladdr|dlclose'
    '/proc filesystem reads'      = '/proc/'
    'fork/daemon/process'         = '\bfork\s*\(|\bdaemon\s*\(|posix_spawn'
    'unix domain sockets'         = 'AF_UNIX|sockaddr_un'
    'memfd/shm/mmap anon'         = 'memfd|shm_open|MAP_ANONYMOUS'
    'eventfd/timerfd'             = 'eventfd|timerfd'
    'Unix headers (unistd/sys)'   = '#include\s+<(unistd|sys/(mman|epoll|eventfd|socket|prctl|ptrace|stat|uio))\.h>'
    'Signals (POSIX)'             = 'sigaction|SIGSEGV|siglongjmp'
}
$report.Add('## Windows blocker scan (count of code sites per repository)')
$report.Add('')
$report.Add('| repository | ' + ($patterns.Keys -join ' | ') + ' |')
$report.Add('|' + ('---|' * ($patterns.Count + 1)))
foreach ($r in $repos) {
    $dst = Join-Path $dev $r
    if (-not (Test-Path $dst)) { continue }
    $row = @()
    foreach ($p in $patterns.Values) {
        $n = (Get-ChildItem -LiteralPath $dst -Recurse -Include *.c,*.cpp,*.cc,*.h,*.hpp,*.in -File -ErrorAction SilentlyContinue |
              Select-String -Pattern $p -AllMatches -ErrorAction SilentlyContinue |
              Measure-Object).Count
        $row += [string]$n
    }
    $report.Add('| ' + $r + ' | ' + ($row -join ' | ') + ' |')
}
$report.Add('')

# ---------- 4. write report ----------
Write-Host '[4/4] Writing PORT-REPORT.md ...'
$report | Set-Content -LiteralPath (Join-Path $dev 'PORT-REPORT.md') -Encoding utf8
Write-Host ('Report: ' + (Join-Path $dev 'PORT-REPORT.md'))
Write-Host ''
Write-Host '=== STAGE0_DONE ==='
Write-Host 'Next: Stage 1 = build a Windows harness that loads an Android .so (linker + libc shim).'
