# BETA: fetch the external build dependencies into emulator-dev\external\
#
# Run: powershell -File emulator-dev\tools\beta-fetch-externals.ps1
#
# Every dependency is pinned to an exact upstream commit, so a fresh clone
# reproduces the same tree as the one the Windows port was developed against.
#
# The port's own changes to those dependencies can NOT live in this repository
# (emulator-dev\external\ is git-ignored, like the APK and the extracted game
# data).  They are kept as unified diffs in emulator-dev\external-patches\ and
# are applied here right after the fetch.  A patch that is already applied is
# detected with "git apply --reverse --check" and is not applied twice.
#
# Idempotent: an existing dependency directory is reused, an existing patch is
# re-applied only when it is missing.
#
# Exit code 0 = every required dependency is present and patched.
# Exit code 1 = a required dependency is missing, or a patch failed to apply.
#
# NOTE: this file must stay ASCII-only.  Windows PowerShell 5.1 reads .ps1
# files in the system code page (CP932 here), so non-ASCII bytes in a comment
# turn into a parser error.
$ErrorActionPreference = 'Continue'

# ...\emulator-dev\tools  ->  ...\emulator-dev
$dev = Split-Path -Parent $PSScriptRoot
# The build looks for the dependencies in emulator-dev\external\, NOT in the
# repository root: stage5\CMakeLists.txt adds ../external/<name> for each of
# them.
$ext = Join-Path $dev 'external'
$patchDir = Join-Path $dev 'external-patches'
New-Item -ItemType Directory -Force $ext | Out-Null

# The four dependencies that no longer exist as their own repository under
# github.com/minecraft-linux are kept in the archive repository, which holds a
# frozen snapshot of all of the former sub-modules.
$archiveOwner = 'minecraft-linux'
$archiveRepo = 'mcpelauncher-archive'
$archiveSha = 'd5f6468e76e2939735074c02a09baf71faedc153'
$archiveRoot = $null

# name / kind (git|archive) / source / pin / archive sub-directory / required
$deps = @(
    @{ name = 'glfw';                     kind = 'git';     source = 'https://github.com/glfw/glfw.git';                                pin = '7b6aead9fb88b3623e3b3725ebb42670cbe4c579'; required = $true },
    @{ name = 'sdl3';                     kind = 'git';     source = 'https://github.com/libsdl-org/SDL.git';                          pin = 'c9a6709bd21750f1ad9597be21abace78c6378c9'; required = $true },
    @{ name = 'android-support-headers';  kind = 'git';     source = 'https://github.com/minecraft-linux/android-support-headers.git';  pin = '6c4fe11f8a4adaa0260a62cd6d5ed80f603f2933'; required = $true },
    @{ name = 'properties-parser';        kind = 'git';     source = 'https://github.com/minecraft-linux/properties-parser.git';        pin = '5210d2e139de53fb16146e35e785c92824006a27'; required = $true },
    @{ name = 'axml-parser';              kind = 'git';     source = 'https://github.com/minecraft-linux/axml-parser.git';              pin = '0e4d1f56b66d475beb4340db8d8370714cc20201'; required = $true },
    @{ name = 'imgui';                    kind = 'git';     source = 'https://github.com/ocornut/imgui.git';                            pin = 'dbb5eeaadffb6a3ba6a60de1290312e5802dba5a'; required = $false },
    @{ name = 'msa-daemon-client';        kind = 'git';     source = 'https://github.com/minecraft-linux/msa-daemon-client.git';        pin = 'ceb3857508d847cafe77283231634e4ea3c52713'; required = $false },
    @{ name = 'cll-telemetry';            kind = 'git';     source = 'https://github.com/minecraft-linux/cll-telemetry.git';            pin = '3f991cb324c80b1f80359058771becacf39835da'; required = $false },
    @{ name = 'mcpelauncher-errorwindow'; kind = 'git';     source = 'https://github.com/minecraft-linux/mcpelauncher-errorwindow.git'; pin = 'fc3509043ec99d4ccad8dec4c8a94632ea7d28c4'; required = $false },
    @{ name = 'argparser';                kind = 'archive'; subdir = 'arg-parser';   required = $true },
    @{ name = 'filepicker';               kind = 'archive'; subdir = 'file-picker';  required = $true },
    @{ name = 'simpleipc';                kind = 'archive'; subdir = 'simple-ipc';   required = $false },
    @{ name = 'daemon-server-utils';      kind = 'archive'; subdir = 'daemon-utils'; required = $false }
)

function Get-Archive {
    # Download and unpack the archive snapshot once.  Returns the directory
    # that holds its top level folders.
    if ($script:archiveRoot -and (Test-Path $script:archiveRoot)) { return $script:archiveRoot }
    $tmp = Join-Path $env:TEMP ('mcpelauncher-archive-' + [System.Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Force $tmp | Out-Null
    $tarball = Join-Path $tmp 'archive.tar.gz'
    $url = 'https://github.com/' + $archiveOwner + '/' + $archiveRepo + '/archive/' + $archiveSha + '.tar.gz'
    Write-Output ("fetching archive: {0}" -f $url)
    curl.exe -sSL -o $tarball $url
    if ($LASTEXITCODE -ne 0) {
        Write-Output ("  ARCHIVE FETCH FAILED (curl exit {0})" -f $LASTEXITCODE)
        Remove-Item $tmp -Recurse -Force -Confirm:$false -ErrorAction SilentlyContinue
        return $null
    }
    tar xzf $tarball -C $tmp
    if ($LASTEXITCODE -ne 0) {
        Write-Output ("  ARCHIVE EXTRACT FAILED (tar exit {0})" -f $LASTEXITCODE)
        Remove-Item $tmp -Recurse -Force -Confirm:$false -ErrorAction SilentlyContinue
        return $null
    }
    $root = Get-ChildItem $tmp -Directory | Select-Object -First 1
    if (-not $root) {
        Write-Output '  ARCHIVE EXTRACT FAILED (no top level directory)'
        Remove-Item $tmp -Recurse -Force -Confirm:$false -ErrorAction SilentlyContinue
        return $null
    }
    $script:archiveRoot = $root.FullName
    return $script:archiveRoot
}

function Get-GitDependency {
    param([string]$Dir, [string]$Source, [string]$Pin)
    # Fetch one exact commit.  core.autocrlf is turned off in the repository
    # so the working tree keeps the upstream LF bytes: the patches in
    # external-patches\ are generated against LF content.
    git init -q $Dir
    if ($LASTEXITCODE -ne 0) { return $false }
    git -C $Dir config core.autocrlf false
    git -C $Dir remote add origin $Source
    git -C $Dir fetch --depth 1 origin $Pin
    if ($LASTEXITCODE -ne 0) { return $false }
    git -C $Dir checkout --detach FETCH_HEAD
    if ($LASTEXITCODE -ne 0) { return $false }
    return $true
}

function Get-ArchiveDependency {
    param([string]$Dir, [string]$Subdir)
    $root = Get-Archive
    if (-not $root) { return $false }
    $src = Join-Path $root $Subdir
    if (-not (Test-Path $src)) {
        Write-Output ("  archive has no '{0}' directory" -f $Subdir)
        return $false
    }
    New-Item -ItemType Directory -Force $Dir | Out-Null
    Copy-Item -Path (Join-Path $src '*') -Destination $Dir -Recurse -Force
    return $true
}

function Set-PortPatch {
    param([string]$Dir, [string]$Name)
    # Apply the port's diff for this dependency, unless it is already applied.
    $patch = Join-Path $patchDir ($Name + '.patch')
    if (-not (Test-Path $patch)) { return 'no patch' }
    Push-Location $Dir
    try {
        git apply --reverse --check $patch 2>$null
        if ($LASTEXITCODE -eq 0) { return 'patch already applied' }
        git apply --check $patch 2>$null
        if ($LASTEXITCODE -ne 0) { return 'PATCH FAILED (does not apply to this upstream)' }
        git apply $patch
        if ($LASTEXITCODE -ne 0) { return 'PATCH FAILED (git apply error)' }
        return 'patch applied'
    } finally {
        Pop-Location
    }
}

$failed = @()
Write-Output ("=== external dependencies -> {0}" -f $ext)
foreach ($d in $deps) {
    $name = $d.name
    $dir = Join-Path $ext $name
    if (Test-Path $dir) {
        Write-Output ("[{0}] exists" -f $name)
    } else {
        Write-Output ("[{0}] fetching..." -f $name)
        $ok = $false
        if ($d.kind -eq 'git') {
            $ok = Get-GitDependency -Dir $dir -Source $d.source -Pin $d.pin
        } else {
            $ok = Get-ArchiveDependency -Dir $dir -Subdir $d.subdir
        }
        if (-not $ok) {
            Write-Output ("[{0}] FETCH FAILED" -f $name)
            $failed += $name
            continue
        }
    }
    $state = Set-PortPatch -Dir $dir -Name $name
    Write-Output ("[{0}] {1}" -f $name, $state)
    if ($state -like 'PATCH FAILED*') { $failed += $name }
}

Write-Output '=== required dependency check ==='
$missing = @()
foreach ($d in $deps) {
    if (-not $d.required) { continue }
    $dir = Join-Path $ext $d.name
    $present = Test-Path (Join-Path $dir 'CMakeLists.txt')
    if (-not $present) { $missing += $d.name }
    Write-Output ("  {0,-26} {1}" -f $d.name, $(if ($present) { 'OK' } else { 'MISSING' }))
}
if ($missing.Count -gt 0 -or $failed.Count -gt 0) {
    Write-Output ("FETCH-FAILED (missing: {0}; failed: {1})" -f ($missing -join ','), ($failed -join ','))
    exit 1
}
Write-Output 'FETCH-OK (all required dependencies present and patched)'
exit 0
