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

function Say([string]$Message) {
    # [Console]::WriteLine instead of Write-Output: the latter writes to the
    # PowerShell pipeline and would become part of a function's return value.
    [Console]::WriteLine($Message)
}

# ...\emulator-dev\tools  ->  ...\emulator-dev
$dev = Split-Path -Parent $PSScriptRoot
# The build looks for the dependencies in emulator-dev\external\, NOT in the
# repository root: stage5\CMakeLists.txt adds ../external/<name> for each of
# them.
$ext = Join-Path $dev 'external'
$patchDir = Join-Path $dev 'external-patches'
New-Item -ItemType Directory -Force $ext | Out-Null

# bsdtar understands Windows paths.  The GNU tar of MSYS2 treats "C:\..." as a
# remote host specification ("tar: Cannot connect to C: resolve failed"), so it
# must not be used here.
$tarExe = Join-Path $env:SystemRoot 'System32\tar.exe'
if (-not (Test-Path $tarExe)) { $tarExe = 'tar' }

# The four dependencies that no longer exist as their own repository under
# github.com/minecraft-linux are kept in the archive repository, which holds a
# frozen snapshot of all of the former sub-modules.
$archiveOwner = 'minecraft-linux'
$archiveRepo = 'mcpelauncher-archive'
$archiveSha = 'd5f6468e76e2939735074c02a09baf71faedc153'
# The archive contains 107 symbolic links (in fake-jni/ and mcpelauncher-linker/).
# Windows cannot create those without extra privileges, so only the four
# directories that are actually needed are unpacked.
$archiveSubdirs = @('arg-parser', 'file-picker', 'simple-ipc', 'daemon-utils')
$archiveTop = 'mcpelauncher-archive-' + $archiveSha
$archiveRoot = $null

# name / kind (git|archive) / source / pin / archive sub-directory / marker / required
#
# "marker" is the file that has to exist in the dependency directory for the
# dependency to count as present.  Most dependencies are CMake projects and
# have a root CMakeLists.txt; imgui is a header-only library without one, and
# daemon-server-utils only has one per sub-project (client/, server/).
$deps = @(
    @{ name = 'glfw';                     kind = 'git';     source = 'https://github.com/glfw/glfw.git';                                pin = '7b6aead9fb88b3623e3b3725ebb42670cbe4c579'; required = $true;  marker = 'CMakeLists.txt' },
    @{ name = 'sdl3';                     kind = 'git';     source = 'https://github.com/libsdl-org/SDL.git';                          pin = 'c9a6709bd21750f1ad9597be21abace78c6378c9'; required = $true;  marker = 'CMakeLists.txt' },
    @{ name = 'android-support-headers';  kind = 'git';     source = 'https://github.com/minecraft-linux/android-support-headers.git';  pin = '6c4fe11f8a4adaa0260a62cd6d5ed80f603f2933'; required = $true;  marker = 'CMakeLists.txt' },
    @{ name = 'properties-parser';        kind = 'git';     source = 'https://github.com/minecraft-linux/properties-parser.git';        pin = '5210d2e139de53fb16146e35e785c92824006a27'; required = $true;  marker = 'CMakeLists.txt' },
    @{ name = 'axml-parser';              kind = 'git';     source = 'https://github.com/minecraft-linux/axml-parser.git';              pin = '0e4d1f56b66d475beb4340db8d8370714cc20201'; required = $true;  marker = 'CMakeLists.txt' },
    @{ name = 'imgui';                    kind = 'git';     source = 'https://github.com/ocornut/imgui.git';                            pin = 'dbb5eeaadffb6a3ba6a60de1290312e5802dba5a'; required = $false; marker = 'imgui.h' },
    @{ name = 'msa-daemon-client';        kind = 'git';     source = 'https://github.com/minecraft-linux/msa-daemon-client.git';        pin = 'ceb3857508d847cafe77283231634e4ea3c52713'; required = $false; marker = 'CMakeLists.txt' },
    @{ name = 'cll-telemetry';            kind = 'git';     source = 'https://github.com/minecraft-linux/cll-telemetry.git';            pin = '3f991cb324c80b1f80359058771becacf39835da'; required = $false; marker = 'CMakeLists.txt' },
    @{ name = 'mcpelauncher-errorwindow'; kind = 'git';     source = 'https://github.com/minecraft-linux/mcpelauncher-errorwindow.git'; pin = 'fc3509043ec99d4ccad8dec4c8a94632ea7d28c4'; required = $false; marker = 'CMakeLists.txt' },
    @{ name = 'argparser';                kind = 'archive'; subdir = 'arg-parser';   required = $true;  marker = 'CMakeLists.txt' },
    @{ name = 'filepicker';               kind = 'archive'; subdir = 'file-picker';  required = $true;  marker = 'CMakeLists.txt' },
    @{ name = 'simpleipc';                kind = 'archive'; subdir = 'simple-ipc';   required = $false; marker = 'CMakeLists.txt' },
    @{ name = 'daemon-server-utils';      kind = 'archive'; subdir = 'daemon-utils'; required = $false; marker = 'client/CMakeLists.txt' },
    # WebView2 SDK for the in-app sign-in window (headers + static loader).
    # Not required: without it the client falls back to the system-browser
    # sign-in flow, and the build stays green.
    @{ name = 'webview2-sdk';             kind = 'nuget';   package = 'Microsoft.Web.WebView2'; version = '1.0.4370.26'; required = $false; marker = 'include/WebView2.h' }
)

function Get-Archive {
    # Download and unpack the archive snapshot once.  Returns the directory
    # that holds the unpacked sub-directories, or $null on failure.
    if ($script:archiveRoot -and (Test-Path $script:archiveRoot)) { return $script:archiveRoot }
    $tmp = Join-Path $env:TEMP ('mcpelauncher-archive-' + [System.Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Force $tmp | Out-Null
    # The snapshot is about 84 MiB, so it is cached between runs.
    $tarball = Join-Path $env:TEMP ('mcpelauncher-archive-' + $archiveSha + '.tar.gz')
    if ((Test-Path $tarball) -and ((Get-Item $tarball).Length -gt 1048576)) {
        Say ("  using cached archive: {0}" -f $tarball)
    } else {
        $url = 'https://github.com/' + $archiveOwner + '/' + $archiveRepo + '/archive/' + $archiveSha + '.tar.gz'
        Say ("  fetching archive: {0}" -f $url)
        curl.exe -sSL -o $tarball $url
        if ($LASTEXITCODE -ne 0) {
            Say ("  ARCHIVE FETCH FAILED (curl exit {0})" -f $LASTEXITCODE)
            Remove-Item $tmp -Recurse -Force -Confirm:$false -ErrorAction SilentlyContinue
            return $null
        }
    }
    # Unpack only the four directories that are needed.  The rest of the
    # snapshot contains symbolic links that cannot be created on Windows.
    $members = @()
    foreach ($s in $archiveSubdirs) { $members += ($archiveTop + '/' + $s) }
    $out = & $tarExe xzf $tarball -C $tmp $members 2>&1
    if ($LASTEXITCODE -ne 0) {
        Say ("  ARCHIVE EXTRACT FAILED (tar exit {0}): {1}" -f $LASTEXITCODE, (($out | Out-String).Trim()))
        Remove-Item $tmp -Recurse -Force -Confirm:$false -ErrorAction SilentlyContinue
        return $null
    }
    $root = Join-Path $tmp $archiveTop
    if (-not (Test-Path -LiteralPath $root)) {
        Say '  ARCHIVE EXTRACT FAILED (no top level directory)'
        Remove-Item $tmp -Recurse -Force -Confirm:$false -ErrorAction SilentlyContinue
        return $null
    }
    $script:archiveRoot = $root
    return $script:archiveRoot
}

function Get-GitDependency {
    param([string]$Dir, [string]$Source, [string]$Pin)
    # Fetch one exact commit.  core.autocrlf is turned off in the repository
    # so the working tree keeps the upstream LF bytes: the patches in
    # external-patches\ are generated against LF content.
    $out = & git init -q $Dir 2>&1
    if ($LASTEXITCODE -ne 0) {
        Say ("  git init failed: {0}" -f (($out | Out-String).Trim()))
        return $false
    }
    & git -C $Dir config core.autocrlf false *> $null
    & git -C $Dir remote add origin $Source *> $null
    # One retry: a fetch that is interrupted by the network must not fail the
    # whole bootstrap.
    $ok = $false
    for ($attempt = 1; $attempt -le 2 -and -not $ok; $attempt++) {
        $out = & git -C $Dir fetch --depth 1 origin $Pin 2>&1
        if ($LASTEXITCODE -eq 0) { $ok = $true } else {
            Say ("  git fetch failed (attempt {0}): {1}" -f $attempt, (($out | Out-String).Trim()))
        }
    }
    if (-not $ok) { return $false }
    $out = & git -C $Dir checkout --detach FETCH_HEAD 2>&1
    if ($LASTEXITCODE -ne 0) {
        Say ("  git checkout failed: {0}" -f (($out | Out-String).Trim()))
        return $false
    }
    return $true
}

function Get-ArchiveDependency {
    param([string]$Dir, [string]$Subdir)
    $root = Get-Archive
    if (-not $root) { return $false }
    $src = Join-Path $root $Subdir
    if (-not (Test-Path -LiteralPath $src)) {
        Say ("  archive has no '{0}' directory" -f $Subdir)
        return $false
    }
    New-Item -ItemType Directory -Force $Dir | Out-Null
    foreach ($item in (Get-ChildItem -LiteralPath $src -Force)) {
        Copy-Item -LiteralPath $item.FullName -Destination $Dir -Recurse -Force
    }
    # The dependency becomes its own git repository.  Without it "git apply"
    # would use the repository of the enclosing project, where the paths of
    # the patch do not exist (external\ is git-ignored), and it would report
    # success without applying anything.
    & git init -q $Dir *> $null
    if ($LASTEXITCODE -ne 0) { return $false }
    return $true
}

function Get-NugetDependency {
    # Fetch one NuGet package (a plain zip) and copy the listed directories
    # out of it.  Used for the WebView2 SDK, which is only published on
    # nuget.org.  The package is cached in %TEMP% between runs.
    param([string]$Dir, [string]$Package, [string]$Version, [hashtable]$Map)
    $flat = $Package.ToLowerInvariant()
    $cache = Join-Path $env:TEMP ($flat + '.' + $Version + '.nupkg')
    if ((Test-Path $cache) -and ((Get-Item $cache).Length -gt 1024)) {
        Say ("  using cached package: {0}" -f $cache)
    } else {
        $url = 'https://api.nuget.org/v3-flatcontainer/' + $flat + '/' + $Version + '/' + $flat + '.' + $Version + '.nupkg'
        Say ("  fetching package: {0}" -f $url)
        curl.exe -sSL -o $cache $url
        if ($LASTEXITCODE -ne 0) {
            Say ("  PACKAGE FETCH FAILED (curl exit {0})" -f $LASTEXITCODE)
            return $false
        }
    }
    $tmp = Join-Path $env:TEMP ('nuget-' + [System.Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Force $tmp | Out-Null
    $out = & $tarExe xf $cache -C $tmp 2>&1
    if ($LASTEXITCODE -ne 0) {
        Say ("  PACKAGE EXTRACT FAILED (tar exit {0}): {1}" -f $LASTEXITCODE, (($out | Out-String).Trim()))
        Remove-Item $tmp -Recurse -Force -Confirm:$false -ErrorAction SilentlyContinue
        return $false
    }
    foreach ($src in $Map.Keys) {
        $from = Join-Path $tmp $src
        if (-not (Test-Path -LiteralPath $from)) {
            Say ("  package has no '{0}'" -f $src)
            Remove-Item $tmp -Recurse -Force -Confirm:$false -ErrorAction SilentlyContinue
            return $false
        }
        $to = Join-Path $Dir $Map[$src]
        New-Item -ItemType Directory -Force (Split-Path $to -Parent) | Out-Null
        Copy-Item -LiteralPath $from -Destination $to -Recurse -Force
    }
    Remove-Item $tmp -Recurse -Force -Confirm:$false -ErrorAction SilentlyContinue
    return $true
}

function Get-PatchFile {
    param([string]$Name)
    # Returns the path of the patch to apply, or $null when there is none.
    $src = Join-Path $patchDir ($Name + '.patch')
    if (-not (Test-Path $src)) { return $null }
    # A Windows Git installation ships with core.autocrlf=true, which can
    # rewrite the LF of a patch into CRLF on checkout.  The context lines of a
    # CRLF patch no longer match the LF working tree of the dependency, and
    # "git apply" fails with "does not apply to this upstream".  The
    # .gitattributes next to the patches prevents that, but the patch is
    # normalized here as well so that an older clone, or a patch that was
    # copied in by hand, still applies.
    $text = [System.IO.File]::ReadAllText($src)
    if ($text.Contains("`r`n")) {
        $dst = Join-Path $env:TEMP ('portpatch-' + $Name + '-' + [System.Guid]::NewGuid().ToString('N') + '.patch')
        [System.IO.File]::WriteAllText($dst, $text.Replace("`r`n", "`n"), (New-Object System.Text.UTF8Encoding($false)))
        return $dst
    }
    return $src
}

function Set-PortPatch {
    param([string]$Dir, [string]$Name)
    # Apply the port's diff for this dependency, unless it is already applied.
    $patch = Get-PatchFile -Name $Name
    if (-not $patch) { return 'no patch' }
    Push-Location $Dir
    try {
        git apply --reverse --check $patch *> $null
        if ($LASTEXITCODE -eq 0) { return 'patch already applied' }
        git apply --check $patch *> $null
        if ($LASTEXITCODE -ne 0) { return 'PATCH FAILED (does not apply to this upstream)' }
        git apply $patch *> $null
        if ($LASTEXITCODE -ne 0) { return 'PATCH FAILED (git apply error)' }
        # Confirm that the patch really took effect.  "git apply" can report
        # success while doing nothing when the paths of the patch are outside
        # the repository it resolved against, and the reverse check is what
        # tells the difference.
        git apply --reverse --check $patch *> $null
        if ($LASTEXITCODE -ne 0) { return 'PATCH FAILED (applied but not verifiable)' }
        return 'patch applied'
    } finally {
        Pop-Location
        if ($patch -ne (Join-Path $patchDir ($Name + '.patch'))) {
            Remove-Item $patch -Force -ErrorAction SilentlyContinue
        }
    }
}

$failed = @()
Say ("=== external dependencies -> {0}" -f $ext)
foreach ($d in $deps) {
    $name = $d.name
    $dir = Join-Path $ext $name
    $marker = Join-Path $dir $d.marker
    if (Test-Path $marker) {
        Say ("[{0}] exists" -f $name)
    } else {
        Say ("[{0}] fetching..." -f $name)
        if (Test-Path $dir) { Remove-Item $dir -Recurse -Force -Confirm:$false }
        $ok = $false
        if ($d.kind -eq 'git') {
            $ok = Get-GitDependency -Dir $dir -Source $d.source -Pin $d.pin
        } elseif ($d.kind -eq 'nuget') {
            $map = @{
                'build/native/include' = 'include'
                'build/native/x64/WebView2Loader.dll' = 'lib/x64/WebView2Loader.dll'
                'build/native/x64/WebView2Loader.dll.lib' = 'lib/x64/WebView2Loader.dll.lib'
                'build/native/x64/WebView2LoaderStatic.lib' = 'lib/x64/WebView2LoaderStatic.lib'
            }
            $ok = Get-NugetDependency -Dir $dir -Package $d.package -Version $d.version -Map $map
        } else {
            $ok = Get-ArchiveDependency -Dir $dir -Subdir $d.subdir
        }
        # The marker file is the proof that the dependency was really fetched.
        # Without this check an empty directory would look like a success and
        # the patch step below would report a vacuous "patch already applied".
        if (-not $ok -or -not (Test-Path $marker)) {
            Say ("[{0}] FETCH FAILED (no {1})" -f $name, $d.marker)
            if (Test-Path $dir) { Remove-Item $dir -Recurse -Force -Confirm:$false -ErrorAction SilentlyContinue }
            $failed += $name
            continue
        }
    }
    $state = Set-PortPatch -Dir $dir -Name $name
    Say ("[{0}] {1}" -f $name, $state)
    if ($state -like 'PATCH FAILED*') { $failed += $name }
}

Say '=== required dependency check ==='
$missing = @()
foreach ($d in $deps) {
    if (-not $d.required) { continue }
    $dir = Join-Path $ext $d.name
    $present = Test-Path (Join-Path $dir $d.marker)
    if (-not $present) { $missing += $d.name }
    Say ("  {0,-26} {1}" -f $d.name, $(if ($present) { 'OK' } else { 'MISSING' }))
}
if ($missing.Count -gt 0 -or $failed.Count -gt 0) {
    Say ("FETCH-FAILED (missing: {0}; failed: {1})" -f ($missing -join ','), ($failed -join ','))
    exit 1
}
Say 'FETCH-OK (all required dependencies present and patched)'
exit 0
