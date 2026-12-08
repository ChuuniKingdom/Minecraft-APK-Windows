# Minecraft-APK-Windows: beginner-release packager (ARGENT 2026-12-02)
#
# Builds the "unzip -> drop apk into apk/ -> double-click" zip:
#   mcpelauncher-client.exe (llvm-stripped)
#   bridge.so / bridge-libc.so    <- REQUIRED beside the exe (setupHybris)
#   mcpelauncher-pe-stack-patch.exe (auxiliary)
#   <transitive DLL closure>      <- collected automatically via llvm-objdump
#   Minecraft-Windows.bat / launch.ps1 / README-はじめにお読みください.txt
#   THIRD-PARTY-NOTICES.md / setup-game-data.ps1 / dllclosure.py (NIMBUS tooling)
#   apk/README-ここにAPKを入れてください.txt
#
# The Mojang APK itself is NEVER packaged (copyright).
#
# Usage:
#   powershell -File package-beginner-release.ps1 `
#       -BuildDir C:\path\to\build-stage5\client `
#       -OutZip   C:\path\to\minecraft-apk-windows-vX.zip
#
# Optional: -ExeName, -KeepStage (keep the staging dir for inspection),
#           -Clang64Bin (MSYS2 clang64 bin dir, default C:\msys64\clang64\bin)

param(
    [string]$BuildDir  = '',
    [string]$OutZip    = '',
    [string]$ExeName   = 'mcpelauncher-client.exe',
    [switch]$KeepStage,
    [switch]$NoStrip,
    [string]$Clang64Bin = 'C:\msys64\clang64\bin',
    [string]$NimbusDir = '',  # tools/nimbus/release (THIRD-PARTY-NOTICES / setup-game-data / dllclosure)
    [string]$ReleaseVersion = ''  # e.g. '1.0.6': written to release-version.txt for the auto-updater
)

$ErrorActionPreference = 'Stop'
$here  = Split-Path -Parent $MyInvocation.MyCommand.Path   # .../emulator-dev/tools/release
$tools = Split-Path -Parent $here                          # .../emulator-dev/tools

if (-not $BuildDir) {
    $guess = Join-Path (Split-Path -Parent (Split-Path -Parent $tools)) 'emulator-dev\build-stage5\client'
    if (-not (Test-Path $guess)) { $guess = $here }        # fall back: caller must pass it
    $BuildDir = $guess
}
$exePath = Join-Path $BuildDir $ExeName
if (-not (Test-Path $exePath)) { throw "exe not found: $exePath (-BuildDir to override)" }

# ---- 1. collect the transitive DLL closure --------------------------------
$objdump = Join-Path $Clang64Bin 'llvm-objdump.exe'
if (-not (Test-Path $objdump)) { throw "llvm-objdump not found: $objdump (-Clang64Bin to override)" }

function Get-DllImports([string]$file) {
    $out = & $objdump -p $file 2>$null | Select-String -Pattern 'DLL Name:\s*(\S+)'
    foreach ($line in $out) {
        if ($line.Matches.Count -gt 0 -and $line.Matches[0].Groups.Count -gt 1) {
            $line.Matches[0].Groups[1].Value.ToLower()
        }
    }
}

# Copies one launcher-side file into the staging dir. This is the single
# place that decides "missing file" handling: -Required turns it into a
# build failure, without it the file is optional and the zip stays valid
# (only a warning is printed). $stage is resolved from the caller's scope
# at call time, as usual in PowerShell.
# ARGENT 2026-12-08 (§829 refactor): replaces the eight copy-or-warn blocks
# that each repeated Test-Path / Copy-Item / Write-Warning.
function Copy-ReleaseFile {
    param(
        [Parameter(Mandatory = $true)][string]$Name,
        [string]$SrcDir = $here,
        [string]$WarnReason = '',
        [switch]$Required
    )
    $src = Join-Path $SrcDir $Name
    if (Test-Path $src) {
        Copy-Item $src (Join-Path $stage $Name)
        return $true
    }
    if ($Required) { throw "$Name missing: $src" }
    if ($WarnReason) {
        Write-Warning "$Name missing ($WarnReason): $src"
    } else {
        Write-Warning "$Name missing (optional): $src"
    }
    return $false
}

$stage = Join-Path $env:TEMP ("mcpe-beginner-stage-" + [guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Force $stage | Out-Null

# Windows ships these; never bundle them (bundling system DLLs is harmful).
$systemDll = '^(kernel32|user32|gdi32|shell32|ws2_32|advapi32|ole32|oleaut32|winmm|bcrypt|crypt32|secur32|iphlpapi|wldap32|imm32|version|setupapi|normaliz|dwmapi|uxtheme|shlwapi|comdlg32|winspool)\.dll$|^api-ms-win-|^ext-ms-'

try {
    Copy-Item $exePath (Join-Path $stage $ExeName)

    # Release builds here carry debug info (~95 MB exe). Strip the staged copy
    # so the beginner download stays small (alpha3's exe was ~2 MB zipped).
    $stagedExe = Join-Path $stage $ExeName
    if (-not $NoStrip) {
        $strip = Join-Path $Clang64Bin 'llvm-strip.exe'
        if (Test-Path $strip) {
            & $strip --strip-all $stagedExe
            if ($LASTEXITCODE -ne 0) { throw "llvm-strip failed (exit $LASTEXITCODE); use -NoStrip to skip" }
            Write-Host ("stripped exe: {0:N1} MB" -f ((Get-Item $stagedExe).Length / 1MB))
        } else {
            Write-Warning 'llvm-strip not found - shipping an unstripped exe (bigger zip)'
        }
    }

    $searchDirs = @($BuildDir, $Clang64Bin)
    $queue  = New-Object System.Collections.Queue
    $queue.Enqueue((Get-Item $exePath).FullName)
    $copied = @{}
    $dllList = New-Object System.Collections.ArrayList
    $dllCount = 0
    while ($queue.Count -gt 0) {
        $cur = $queue.Dequeue()
        foreach ($dll in (Get-DllImports $cur)) {
            if ($copied.ContainsKey($dll)) { continue }
            if ($dll -match $systemDll) { $copied[$dll] = $true; continue }  # mark seen, skip silently
            $src = $null
            foreach ($dir in $searchDirs) {
                $cand = Join-Path $dir $dll
                if (Test-Path $cand) { $src = $cand; break }
            }
            if (-not $src) {
                Write-Warning "dependency not found anywhere: $dll"
                continue
            }
            $copied[$dll] = $true
            $dllCount++
            Copy-Item $src (Join-Path $stage $dll)
            [void]$dllList.Add((Split-Path -Leaf $src))
            $queue.Enqueue($src)   # walk DLL deps of DLLs too
        }
    }
    Write-Host ("DLL closure: {0} files" -f $dllCount)

    # ---- 2. required runtime sidecars -------------------------------------
    # setupHybris loads bridge.so from the exe's own directory, then
    # bridge-libc.so from the same dir - without them the guest libc/log
    # interposition is broken and the game does not boot.
    foreach ($sidecar in 'bridge.so', 'bridge-libc.so') {
        $src = Join-Path $BuildDir $sidecar
        if (-not (Test-Path $src)) { throw "required sidecar missing from build dir: $src" }
        Copy-Item $src (Join-Path $stage $sidecar)
    }
    # WebView2Loader.dll is NOT part of the import table: the sign-in
    # window loads it at run time with LoadLibraryW (the MSVC static import
    # library cannot be linked into this MinGW build), so the closure
    # collector above never sees it.  Without the DLL next to the exe the
    # in-app sign-in window cannot start.
    $webview2Loader = Join-Path $BuildDir 'WebView2Loader.dll'
    if (Test-Path $webview2Loader) {
        Copy-Item $webview2Loader (Join-Path $stage 'WebView2Loader.dll')
        [void]$dllList.Add('WebView2Loader.dll')
        Write-Host 'added WebView2Loader.dll (in-app sign-in window)'
    } else {
        Write-Warning 'WebView2Loader.dll not in build dir (the in-app sign-in window cannot start)'
    }

    $patchTool = Join-Path $BuildDir 'mcpelauncher-pe-stack-patch.exe'
    if (Test-Path $patchTool) {
        Copy-Item $patchTool (Join-Path $stage 'mcpelauncher-pe-stack-patch.exe')
        if (-not $NoStrip -and (Test-Path (Join-Path $Clang64Bin 'llvm-strip.exe'))) {
            & (Join-Path $Clang64Bin 'llvm-strip.exe') --strip-all (Join-Path $stage 'mcpelauncher-pe-stack-patch.exe')
        }
    } else {
        Write-Warning 'mcpelauncher-pe-stack-patch.exe not in build dir (auxiliary tool, not required)'
    }

    # ---- 3. launcher files + apk/ ----------------------------------------
    Copy-Item (Join-Path $here 'Minecraft-Windows.bat') $stage
    # the second entry point always asks which APK (which Minecraft version)
    # to run; the first one reuses the last pick
    $null = Copy-ReleaseFile 'Minecraft-Windows-choose.bat'
    $null = Copy-ReleaseFile 'launch.ps1' -Required
    # apk-manager.ps1 carries the APK version manager: the manifest reader,
    # the version table and the upgrade/downgrade installer that launch.ps1
    # uses.  It has to travel with the launcher.
    $null = Copy-ReleaseFile 'apk-manager.ps1' -Required
    $null = Copy-ReleaseFile 'README-はじめにお読みください.txt' -Required
    # reset-to-offline.ps1 travels with the release: the README explains how
    # to get back to the first-run "Get started" screen (section 753), and
    # the instruction is useless without the script next to it.
    $null = Copy-ReleaseFile 'reset-to-offline.ps1' -WarnReason 'the README reset section needs it'
    # offline-menu.ps1 is the library launch.ps1 dot-sources for the automatic
    # offline-route adjustment (issue #32, -Offline / -OfflineMenu switches).
    # Without it launch.ps1 only prints a warning, so it has to ship too.
    $null = Copy-ReleaseFile 'offline-menu.ps1' -WarnReason 'launch.ps1 will skip the automatic offline-route adjustment'

    # pack importer (issue #43): the mods/ folder auto-import + the
    # double-click association.  launch.ps1 dot-sources pack-importer.ps1
    # before starting the game; the register bat writes the HKCU keys.
    foreach ($f in 'pack-importer.ps1', 'pack-import-onclick.ps1',
                 'register-pack-handler.ps1', 'register-pack-handler.bat',
                 'unregister-pack-handler.bat') {
        $null = Copy-ReleaseFile $f -WarnReason 'launch.ps1 will skip the mods auto-import'
    }

    # self-updater (issue #44): launch.ps1 dot-sources updater.ps1 before the
    # launch to offer "更新しますか [はい/いいえ]" when a newer release exists.
    # -ReleaseVersion stamps the version so the updater knows what is installed
    # (without the stamp it falls back to the version this script first shipped in).
    if (Copy-ReleaseFile 'updater.ps1' -WarnReason 'launch.ps1 will skip the release update check') {
        if ($ReleaseVersion) {
            Set-Content -Path (Join-Path $stage 'release-version.txt') -Encoding ascii -Value $ReleaseVersion
            Write-Host ("release-version.txt: " + $ReleaseVersion)
        }
    }
    $modsDir = Join-Path $stage 'mods'
    New-Item -ItemType Directory -Force $modsDir | Out-Null
    Set-Content -Path (Join-Path $modsDir 'README-ここにワールドやアドオンを入れてください.txt') -Encoding utf8 -Value @'
このフォルダに、配布されているワールドやアドオンを入れておくと、
次に「Minecraft-Windows.bat」を起動したときに自動で取り込み（インストール）されます。

  対応ファイル:  .mcworld  .mctemplate  .mcpack  .mcaddon

  - 新しく入れたファイル  -> 自動でインストールします
  - 前からあったファイル  -> 何も変わりません
  - 同じ名前のまま入れ替えたファイル -> 自動で更新します
  - 前にあって消したファイル -> 自動でアンインストールします

詳しくは同梱の「README-はじめにお読みください.txt」の
「配布ワールド・アドオンの入れ方」をお読みください。
'@

    # The release notes travel with the zip as well, so a beginner who only
    # has the extracted folder can still read what changed and what to do
    # when a button is missing.  UTF-8 with BOM so that the Windows notepad
    # shows the Japanese text correctly.
    $notes = Join-Path $here 'RELEASE-NOTES-beginner-draft.md'
    if (Test-Path $notes) {
        $notesText = Get-Content -Path $notes -Raw -Encoding utf8
        Set-Content -Path (Join-Path $stage 'リリースノート.txt') -Encoding utf8 -Value $notesText
        Write-Host 'release notes: リリースノート.txt'
    } else {
        Write-Warning ('release notes draft missing: ' + $notes)
    }

    # TLS trust.  The shipped libcurl is the MSYS2 OpenSSL build: it cannot
    # use the Windows certificate store and its compiled-in CA path does not
    # exist on a normal machine, so without this file every https:// request
    # fails with CURLE_PEER_FAILED_VERIFICATION (77) and the Xbox Live
    # sign-in never reaches the network.  The client looks for cacert.pem next
    # to the executable.
    $caBundle = Join-Path $here 'cacert.pem'
    if (-not (Test-Path $caBundle)) { throw "CA bundle missing: $caBundle" }
    Copy-Item $caBundle $stage

    # Runtime manifest: the launcher checks every file in it before starting,
    # so a partially extracted zip is reported in plain Japanese instead of a
    # Windows "X.dll was not found" dialog.
    $manifestFiles = @($dllList) + @('bridge.so', 'bridge-libc.so', 'cacert.pem')
    Set-Content -Path (Join-Path $stage 'runtime-dlls.txt') -Encoding ascii -Value ($manifestFiles -join "`r`n")
    Write-Host ("runtime manifest: {0} files" -f $manifestFiles.Count)

    # NIMBUS release tooling on origin/main (legal notices + manual fallback):
    # $tools = .../emulator-dev/tools  ->  nimbus tooling lives in $tools/nimbus/release
    if (-not $NimbusDir) { $NimbusDir = Join-Path $tools 'nimbus\release' }
    if (Test-Path $NimbusDir) {
        foreach ($f in 'THIRD-PARTY-NOTICES.md', 'setup-game-data.ps1', 'dllclosure.py') {
            $null = Copy-ReleaseFile $f -SrcDir $NimbusDir
        }
    } else {
        Write-Warning "nimbus release dir not found: $NimbusDir (THIRD-PARTY-NOTICES.md not shipped)"
    }
    $apkDir = Join-Path $stage 'apk'
    New-Item -ItemType Directory -Force $apkDir | Out-Null
    Set-Content -Path (Join-Path $apkDir 'README-ここにAPKを入れてください.txt') -Encoding utf8 -Value @'
Android 版 Minecraft の .apk（正規に購入・入手したもの）をこのフォルダに入れて、
「Minecraft-Windows.bat」をダブルクリックしてください。
（このフォルダに Minecraft 本体は入っていません。ご自身の APK が必要です）
'@

    # ---- 4. sanity gate: refuse to publish an unusable zip ---------------
    if ($dllCount -lt 15) {
        throw ("DLL closure looks too small ({0} files) - previous releases needed " +
               "a ~19-DLL MSYS2 runtime closure. Check -Clang64Bin / -BuildDir." -f $dllCount)
    }

    # ---- 5. zip ----------------------------------------------------------
    if (-not $OutZip) { $OutZip = Join-Path $env:TEMP 'minecraft-apk-windows-beginner.zip' }
    if (Test-Path $OutZip) { Remove-Item $OutZip -Force }
    Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $OutZip
    $zipItem = Get-Item $OutZip
    Write-Host ("OK: {0}  ({1:N0} bytes)" -f $zipItem.FullName, $zipItem.Length)
    if ($KeepStage) { Write-Host "staging dir kept: $stage" }
} finally {
    if (-not $KeepStage -and (Test-Path $stage)) { Remove-Item $stage -Recurse -Force }
}
