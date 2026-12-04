# apk-manager.ps1 - APK version management for the Windows Minecraft PE port.
#
# Dot-source this file; it only defines functions:
#
#   . (Join-Path $PSScriptRoot 'apk-manager.ps1')
#
# Public helpers:
#   Get-ApkManifestInfo        package / versionCode / versionName of an APK
#   ConvertFrom-MinecraftCode  versionCode -> "1.26.62.1"
#   Get-ApkCatalog             every APK of a folder with its version
#   Select-ApkFromCatalog      pick one (explicit / saved choice / menu)
#   Install-Apk                (re)install an APK into the game dir
#   Get-ApkInstallState        what is installed right now
#   Backup-ApkGameData         copy the world data aside before a switch
#   Restore-ApkGameData        put a backup back
#
# PowerShell 5.1 compatible on purpose: the release zip ships this script and
# a beginner's Windows still runs the built-in Windows PowerShell.

Set-StrictMode -Version 2.0

# ---------------------------------------------------------------------------
# binary AndroidManifest.xml (AXML) reader
# ---------------------------------------------------------------------------

function Get-ApkManifestBytes {
    <# Reads AndroidManifest.xml out of the APK (it is a zip entry). #>
    param([Parameter(Mandatory = $true)][string]$ApkPath)

    Add-Type -AssemblyName System.IO.Compression.FileSystem -ErrorAction SilentlyContinue
    $zip = [System.IO.Compression.ZipFile]::OpenRead($ApkPath)
    try {
        $entry = $zip.GetEntry('AndroidManifest.xml')
        if (-not $entry) { throw 'AndroidManifest.xml not found in the APK' }
        $ms = New-Object System.IO.MemoryStream
        $stream = $entry.Open()
        try { $stream.CopyTo($ms) } finally { $stream.Dispose() }
        return $ms.ToArray()
    } finally {
        $zip.Dispose()
    }
}

function Read-AxmlStringPool {
    <# Decodes the AXML string pool chunk at $Offset. #>
    param([byte[]]$Bytes, [int]$Offset)

    $headerSize = [BitConverter]::ToUInt16($Bytes, $Offset + 2)
    $stringCount = [int][BitConverter]::ToUInt32($Bytes, $Offset + 8)
    $flags = [BitConverter]::ToUInt32($Bytes, $Offset + 16)
    $stringsStart = [int][BitConverter]::ToUInt32($Bytes, $Offset + 20)
    $isUtf8 = ($flags -band 0x100) -ne 0
    $offsetsBase = $Offset + $headerSize
    $stringsBase = $Offset + $stringsStart

    $pool = New-Object 'System.Collections.Generic.List[string]'
    for ($i = 0; $i -lt $stringCount; $i++) {
        $so = [int][BitConverter]::ToUInt32($Bytes, $offsetsBase + 4 * $i)
        $p = $stringsBase + $so
        if ($isUtf8) {
            # [utf16 length][utf8 length][bytes][0]
            $skip = $Bytes[$p]; $p++
            if (($skip -band 0x80) -ne 0) { $p++ }
            $len = [int]$Bytes[$p]; $p++
            if (($len -band 0x80) -ne 0) {
                $len = (($len -band 0x7F) -shl 8) -bor [int]$Bytes[$p]
                $p++
            }
            $pool.Add([System.Text.Encoding]::UTF8.GetString($Bytes, $p, $len))
        } else {
            # [utf16 length][chars][0]
            $len = [int][BitConverter]::ToUInt16($Bytes, $p); $p += 2
            if (($len -band 0x8000) -ne 0) {
                $len = (($len -band 0x7FFF) -shl 16) -bor [int][BitConverter]::ToUInt16($Bytes, $p)
                $p += 2
            }
            $pool.Add([System.Text.Encoding]::Unicode.GetString($Bytes, $p, $len * 2))
        }
    }
    return , $pool
}

function Get-ApkManifestInfo {
    <#
    Decodes the bits of the manifest the launcher needs.
    Returns a hashtable with Package / VersionCode / VersionName /
    Permissions / Activities / LauncherActivity.
    #>
    param([Parameter(Mandatory = $true)][string]$ApkPath)

    $bytes = Get-ApkManifestBytes -ApkPath $ApkPath
    $info = @{
        Package        = ''
        VersionCode    = $null
        VersionName    = ''
        Permissions    = @()
        Activities     = @()
        LauncherActivity = ''
    }

    $strings = New-Object 'System.Collections.Generic.List[string]'
    $stack = New-Object System.Collections.Stack
    $activityStack = New-Object 'System.Collections.Generic.List[string]'
    $inFilter = $false
    $hasMain = $false
    $hasLauncher = $false

    $off = 0
    while ($off + 8 -le $bytes.Length) {
        $ctype = [BitConverter]::ToUInt16($bytes, $off)
        $headerSize = [BitConverter]::ToUInt16($bytes, $off + 2)
        $chunkSize = [int][BitConverter]::ToUInt32($bytes, $off + 4)
        if ($chunkSize -eq 0) { break }

        if ($ctype -eq 0x0003) {
            # RES_XML_TYPE: a container header, the chunks follow it
            $off += $headerSize
            continue
        }
        if ($ctype -eq 0x0001) {
            # RES_STRING_POOL_TYPE
            $strings = Read-AxmlStringPool -Bytes $bytes -Offset $off
            $off += $chunkSize
            continue
        }
        if ($ctype -eq 0x0102) {
            # RES_XML_START_ELEMENT_TYPE
            $nameIdx = [int][BitConverter]::ToUInt32($bytes, $off + 20)
            $attrStart = [int][BitConverter]::ToUInt16($bytes, $off + 24)
            $attrSize = [int][BitConverter]::ToUInt16($bytes, $off + 26)
            $attrCount = [int][BitConverter]::ToUInt16($bytes, $off + 28)
            $attrs = @{}
            $base = $off + 16 + $attrStart
            for ($i = 0; $i -lt $attrCount; $i++) {
                $a = $base + $i * $attrSize
                # attribute layout: ns(4) name(4) rawValue(4) typedValue(8)
                $anameIdx = [int][BitConverter]::ToUInt32($bytes, $a + 4)
                $dataType = [int]$bytes[$a + 15]
                $data = [BitConverter]::ToUInt32($bytes, $a + 16)
                $aname = ''
                if ($anameIdx -lt $strings.Count) { $aname = $strings[$anameIdx] }
                if ($dataType -eq 0x03) {
                    $value = ''
                    if ($data -lt $strings.Count) { $value = $strings[$data] }
                } elseif ($dataType -eq 0x01) {
                    $value = '0x{0:x8}' -f $data
                } elseif ($dataType -eq 0x12) {
                    $value = ($data -ne 0)
                } else {
                    $value = $data
                }
                $attrs[$aname] = $value
            }
            $elem = ''
            if ($nameIdx -lt $strings.Count) { $elem = $strings[$nameIdx] }
            $stack.Push($elem)

            switch ($elem) {
                'manifest' {
                    $info.Package = [string]$attrs['package']
                    if ($attrs.ContainsKey('versionCode')) { $info.VersionCode = $attrs['versionCode'] }
                    if ($attrs.ContainsKey('versionName')) { $info.VersionName = [string]$attrs['versionName'] }
                }
                'uses-permission' {
                    $n = [string]$attrs['name']
                    if ($n) { $info.Permissions += $n }
                }
                'activity' {
                    $n = [string]$attrs['name']
                    if ($n) {
                        $info.Activities += $n
                        $activityStack.Add($n)
                    }
                }
                'intent-filter' { $inFilter = $true }
                'action' {
                    if ([string]$attrs['name'] -eq 'android.intent.action.MAIN') { $hasMain = $true }
                }
                'category' {
                    if ([string]$attrs['name'] -eq 'android.intent.category.LAUNCHER') { $hasLauncher = $true }
                }
            }
            $off += $chunkSize
            continue
        }
        if ($ctype -eq 0x0103) {
            # RES_XML_END_ELEMENT_TYPE
            $elem = ''
            if ($stack.Count -gt 0) { $elem = [string]$stack.Pop() }
            if ($elem -eq 'intent-filter') {
                $inFilter = $false
                if ($hasMain -and $hasLauncher -and $activityStack.Count -gt 0) {
                    $info.LauncherActivity = $activityStack[$activityStack.Count - 1]
                }
                $hasMain = $false
                $hasLauncher = $false
            } elseif ($elem -eq 'activity') {
                if ($activityStack.Count -gt 0) { $activityStack.RemoveAt($activityStack.Count - 1) }
            }
            $off += $chunkSize
            continue
        }
        $off += $chunkSize
    }
    return $info
}

function ConvertFrom-MinecraftCode {
    <#
    Decodes the Minecraft versionCode layout that Mojang uses:

        versionCode = <train> * 10000000 + minor * 100000 + patch * 100 + revision

    The train is 95..99 for the current Android builds (98 for the 1.26 line)
    and the ChromeOS builds add 1900000000.  The old port only decoded the
    trains 95..99, so a future APK (train 100+) came up as "0.0.0.0" and every
    version gated workaround silently switched itself off.  Decoding the
    packed part only keeps unknown trains readable.
    #>
    param($Code)

    if ($null -eq $Code) { return '' }
    try { $n = [int64]$Code } catch { return '' }
    if ($n -lt 950000000) { return '' }
    $parts = $n % 10000000
    $minor = [int]($parts / 100000)
    $parts = $parts % 100000
    $patch = [int]($parts / 100)
    $revision = [int]($parts % 100)
    if ($minor -gt 99) { return '' }
    return ('1.{0}.{1}.{2}' -f $minor, $patch, $revision)
}

# ---------------------------------------------------------------------------
# catalog
# ---------------------------------------------------------------------------

function Get-ApkCatalog {
    <#
    Builds the list of APKs the user can choose from.
    Every entry carries the version that was read out of the APK itself, so
    the menu can say "1.26.62.1" instead of only the file name.
    #>
    param(
        [Parameter(Mandatory = $true)][string[]]$ApkPaths
    )

    $list = New-Object System.Collections.Generic.List[object]
    foreach ($p in $ApkPaths) {
        if (-not (Test-Path -LiteralPath $p)) { continue }
        $item = Get-Item -LiteralPath $p
        $entry = [ordered]@{
            Path           = $item.FullName
            FileName       = $item.Name
            Size           = [int64]$item.Length
            LastWriteTime  = $item.LastWriteTime
            Stamp          = ('{0}|{1}' -f $item.Length, $item.LastWriteTimeUtc.Ticks)
            Package        = ''
            VersionCode    = $null
            VersionName    = ''
            DisplayVersion = ''
            Readable       = $false
            Error          = ''
        }
        try {
            $m = Get-ApkManifestInfo -ApkPath $item.FullName
            $entry.Package = $m.Package
            $entry.VersionCode = $m.VersionCode
            $entry.VersionName = $m.VersionName
            $decoded = ConvertFrom-MinecraftCode $m.VersionCode
            if ($decoded) { $entry.DisplayVersion = $decoded } else { $entry.DisplayVersion = $m.VersionName }
            $entry.Readable = $true
        } catch {
            $entry.Error = $_.Exception.Message
        }
        $list.Add([pscustomobject]$entry)
    }
    # Newest game first: the menu and the -List output then agree on the
    # order, and the newest version is the one a beginner should run.
    $sorted = @($list.ToArray() | Sort-Object -Property `
        @{ Expression = { if ($_.Readable -and $_.VersionCode) { 1 } else { 0 } }; Descending = $true },
        @{ Expression = { if ($_.Readable -and $_.VersionCode) { [int64]$_.VersionCode } else { [int64]0 } }; Descending = $true },
        @{ Expression = { $_.LastWriteTime }; Descending = $true })
    return , $sorted
}

function Select-NewestApkEntry {
    <#
    Picks the catalog entry with the highest Minecraft version code.

    The file size says nothing about the version: 1.26.45.1 is a bigger APK
    than 1.26.66.1, so "largest file wins" installs an older game.  The
    version is read out of the APK's own manifest instead, so the newest
    game wins.

    Returns a catalog entry or $null.
    #>
    param(
        [Parameter(Mandatory = $true)]$Catalog
    )

    $items = @($Catalog)
    if ($items.Count -eq 0) { return $null }

    $readable = @($items | Where-Object { $_.Readable -and $_.VersionCode })
    if ($readable.Count -gt 0) {
        return ($readable |
            Sort-Object -Property @{ Expression = { [int64]$_.VersionCode }; Descending = $true },
                                  @{ Expression = { $_.LastWriteTime }; Descending = $true } |
            Select-Object -First 1)
    }

    # No manifest could be read out of any APK: fall back to the newest file.
    return ($items | Sort-Object LastWriteTime -Descending | Select-Object -First 1)
}

function Select-NewestApk {
    <#
    Picks the APK with the highest Minecraft version code (see
    Select-NewestApkEntry).  Used by the setup scripts, which have to pick
    one APK without asking anybody.

    Returns a catalog entry or $null.
    #>
    param(
        [Parameter(Mandatory = $true)][string[]]$ApkPaths
    )

    $catalog = Get-ApkCatalog -ApkPaths $ApkPaths
    if (-not $catalog -or $catalog.Count -eq 0) { return $null }

    return (Select-NewestApkEntry -Catalog $catalog)
}

function Format-ApkSize {
    param([int64]$Bytes)
    if ($Bytes -ge 1GB) { return ('{0:N2} GB' -f ($Bytes / 1GB)) }
    if ($Bytes -ge 1MB) { return ('{0:N1} MB' -f ($Bytes / 1MB)) }
    if ($Bytes -ge 1KB) { return ('{0:N1} KB' -f ($Bytes / 1KB)) }
    return "$Bytes B"
}

function Format-ApkStamp {
    param([int64]$Bytes)
    if ($null -eq $Bytes) { return '' }
    return ('{0}|{1}' -f $Bytes, (Get-Date ([DateTime]::MinValue)).Ticks)
}

# ---------------------------------------------------------------------------
# install state
# ---------------------------------------------------------------------------

function Get-ApkInstallState {
    <# Reads game.apk.state.json; returns $null when nothing is installed. #>
    param([Parameter(Mandatory = $true)][string]$StateFile)

    if (-not (Test-Path -LiteralPath $StateFile)) { return $null }
    try {
        $raw = Get-Content -LiteralPath $StateFile -Raw -Encoding UTF8
        if (-not $raw) { return $null }
        return ($raw | ConvertFrom-Json)
    } catch {
        Write-Warning ("the install state file is broken, ignoring it: " + $_.Exception.Message)
        return $null
    }
}

function Save-ApkInstallState {
    param(
        [Parameter(Mandatory = $true)][string]$StateFile,
        [Parameter(Mandatory = $true)]$State
    )
    $json = $State | ConvertTo-Json -Depth 4
    Set-Content -LiteralPath $StateFile -Value $json -Encoding UTF8
}

function Get-ApkChoice {
    <# The APK the user picked last time (file name only). #>
    param([Parameter(Mandatory = $true)][string]$ChoiceFile)
    if (-not (Test-Path -LiteralPath $ChoiceFile)) { return '' }
    try {
        return ((Get-Content -LiteralPath $ChoiceFile -Raw -Encoding UTF8).Trim())
    } catch {
        return ''
    }
}

function Save-ApkChoice {
    param(
        [Parameter(Mandatory = $true)][string]$ChoiceFile,
        [Parameter(Mandatory = $true)][string]$FileName
    )
    Set-Content -LiteralPath $ChoiceFile -Value $FileName -Encoding ASCII
}

# ---------------------------------------------------------------------------
# selection
# ---------------------------------------------------------------------------

function Select-ApkFromCatalog {
    <#
    Picks the APK to run.

      -ExplicitPath  a path the caller already resolved (command line)
      -ChoiceFile    the file that remembers the last pick
      -InstalledName the file name that is installed right now
      -NoMenu        never ask, take the newest version
      -ForceMenu     always ask, even when a previous pick is remembered
      -AllowCancel   the menu may return $null (the user quit)

    Returns a catalog entry or $null.
    #>
    param(
        [Parameter(Mandatory = $true)]$Catalog,
        [string]$ExplicitPath = '',
        [string]$ChoiceFile = '',
        [string]$InstalledName = '',
        [switch]$NoMenu,
        [switch]$ForceMenu,
        [switch]$AllowCancel
    )

    if (-not $Catalog -or $Catalog.Count -eq 0) { return $null }

    if ($ExplicitPath) {
        $full = [System.IO.Path]::GetFullPath($ExplicitPath)
        foreach ($e in $Catalog) {
            if ([string]::Equals($e.Path, $full, [System.StringComparison]::OrdinalIgnoreCase)) { return $e }
        }
        # not in the catalog (an explicit path outside of it): read it anyway
        return (Get-ApkCatalog -ApkPaths @($ExplicitPath))[0]
    }

    if (-not $ForceMenu) {
        if ($Catalog.Count -eq 1) { return $Catalog[0] }

        # the last pick wins, as long as the file is still there
        if ($ChoiceFile) {
            $saved = Get-ApkChoice -ChoiceFile $ChoiceFile
            if ($saved) {
                foreach ($e in $Catalog) {
                    if ([string]::Equals($e.FileName, $saved, [System.StringComparison]::OrdinalIgnoreCase)) { return $e }
                }
            }
        }

        if ($NoMenu) {
            # The newest version wins, not the newest file and not the
            # biggest file: 1.26.45.1 is a bigger APK than 1.26.66.1, so
            # sorting by size or by date installs an older game than the
            # one the user put there.
            return (Select-NewestApkEntry -Catalog $Catalog)
        }
    }

    Write-Host ''
    Write-Host '=== Minecraft APK の選択 ===' -ForegroundColor Cyan
    Write-Host ''
    Write-Host ('  {0,-3} {1,-14} {2,-11} {3,-19} {4}' -f '#', 'version', 'size', 'updated', 'file')
    Write-Host ('  {0}' -f ('-' * 74))
    $i = 1
    foreach ($e in $Catalog) {
        $mark = ''
        if ($e.FileName -eq $InstalledName) { $mark = '  [installed]' }
        $ver = $e.DisplayVersion
        if (-not $ver) { $ver = '(unknown)' }
        Write-Host ('  {0,-3} {1,-14} {2,-11} {3,-19} {4}{5}' -f `
            $i, $ver, (Format-ApkSize $e.Size), $e.LastWriteTime.ToString('yyyy/MM/dd HH:mm'), $e.FileName, $mark)
        $i++
    }
    Write-Host ''
    Write-Host '  0) 終了（起動しない）'
    Write-Host ''

    while ($true) {
        $answer = Read-Host '  起動するバージョンを番号で指定してください'
        if ($null -eq $answer) { return $null }
        $answer = $answer.Trim()
        if ($answer -eq '0') {
            if ($AllowCancel) { return $null }
            Write-Host '  0 は選べません。' -ForegroundColor Yellow
            continue
        }
        $n = 0
        if ([int]::TryParse($answer, [ref]$n) -and $n -ge 1 -and $n -le $Catalog.Count) {
            return $Catalog[$n - 1]
        }
        Write-Host '  番号が違います。もう一度入力してください。' -ForegroundColor Yellow
    }
}

# ---------------------------------------------------------------------------
# install / switch
# ---------------------------------------------------------------------------

function Expand-ApkToDirectory {
    <# Unpacks an APK, refusing any path that would escape $Destination. #>
    param(
        [Parameter(Mandatory = $true)][string]$ApkPath,
        [Parameter(Mandatory = $true)][string]$Destination
    )

    Add-Type -AssemblyName System.IO.Compression.FileSystem -ErrorAction SilentlyContinue
    if (Test-Path -LiteralPath $Destination) {
        Remove-Item -LiteralPath $Destination -Recurse -Force
    }
    New-Item -ItemType Directory -Force -Path $Destination | Out-Null

    $destRoot = [System.IO.Path]::GetFullPath($Destination)
    if (-not $destRoot.EndsWith([System.IO.Path]::DirectorySeparatorChar)) {
        $destRoot += [System.IO.Path]::DirectorySeparatorChar
    }

    $zip = [System.IO.Compression.ZipFile]::OpenRead($ApkPath)
    try {
        $total = $zip.Entries.Count
        if ($total -le 0) { throw ("the APK cannot be opened (is it damaged?): " + $ApkPath) }
        $i = 0
        foreach ($e in $zip.Entries) {
            $i++
            if (($i % 2000) -eq 0) {
                Write-Host ('  ... {0} / {1} ファイル' -f $i, $total)
            }
            $name = $e.FullName -replace '/', '\'
            if ($e.FullName.EndsWith('/')) {
                $d = [System.IO.Path]::GetFullPath((Join-Path $destRoot $name))
                if (-not $d.StartsWith($destRoot, [System.StringComparison]::OrdinalIgnoreCase)) {
                    throw ("the APK contains an invalid path: " + $e.FullName)
                }
                New-Item -ItemType Directory -Force -Path $d | Out-Null
                continue
            }
            $dest = [System.IO.Path]::GetFullPath((Join-Path $destRoot $name))
            if (-not $dest.StartsWith($destRoot, [System.StringComparison]::OrdinalIgnoreCase)) {
                throw ("the APK contains an invalid path: " + $e.FullName)
            }
            $dir = Split-Path -Parent $dest
            if ($dir -and -not (Test-Path -LiteralPath $dir)) {
                New-Item -ItemType Directory -Force -Path $dir | Out-Null
            }
            [System.IO.Compression.ZipFileExtensions]::ExtractToFile($e, $dest, $true)
        }
    } finally {
        $zip.Dispose()
    }
}

function Test-ApkGameTree {
    <# Checks that an extracted tree really is a Minecraft PE x86_64 APK. #>
    param([Parameter(Mandatory = $true)][string]$GameDir)

    if (-not (Test-Path -LiteralPath (Join-Path $GameDir 'AndroidManifest.xml'))) {
        return 'the extracted APK has no AndroidManifest.xml (the APK is damaged?)'
    }
    if (-not (Test-Path -LiteralPath (Join-Path $GameDir 'lib\x86_64\libminecraftpe.so'))) {
        return 'this APK has no x86_64 Minecraft (lib/x86_64/libminecraftpe.so). Use an x86_64 APK.'
    }
    return ''
}

function Install-Apk {
    <#
    Installs an APK into the game directory.

    The new tree is unpacked next to the old one and only swapped in after it
    has been validated, so a broken APK never leaves the user without a
    working game.  The previous version stays in game.prev so a rollback is
    a rename away.

    Returns a hashtable: Installed, Changed, Previous, Reason
    #>
    param(
        [Parameter(Mandatory = $true)][string]$ApkPath,
        [Parameter(Mandatory = $true)][string]$GameDir,
        [string]$StateFile = '',
        [switch]$Force,
        [switch]$NoKeepPrevious
    )

    $result = @{ Installed = $false; Changed = $false; Previous = ''; Reason = '' }
    if (-not (Test-Path -LiteralPath $ApkPath)) {
        $result.Reason = ("the APK was not found: " + $ApkPath)
        return $result
    }

    $apkItem = Get-Item -LiteralPath $ApkPath
    $stamp = ('{0}|{1}' -f $apkItem.Length, $apkItem.LastWriteTimeUtc.Ticks)

    $state = $null
    if ($StateFile) { $state = Get-ApkInstallState -StateFile $StateFile }
    if ($state -and $state.Stamp -eq $stamp -and -not $Force) {
        # the same APK is already installed
        if (Test-Path -LiteralPath (Join-Path $GameDir 'AndroidManifest.xml')) {
            $result.Installed = $true
            $result.Changed = $false
            return $result
        }
    }

    $newDir = $GameDir + '.new'
    $prevDir = $GameDir + '.prev'
    $oldDir = $GameDir + '.old'

    Write-Host ('APK を展開しています: ' + $apkItem.Name) -ForegroundColor Cyan
    Write-Host '（初回は 1 分ほどかかります。SSD でも 30 秒以上かかることがあります）'
    try {
        Expand-ApkToDirectory -ApkPath $apkItem.FullName -Destination $newDir
    } catch {
        if (Test-Path -LiteralPath $newDir) { Remove-Item -LiteralPath $newDir -Recurse -Force -ErrorAction SilentlyContinue }
        $result.Reason = ("the APK could not be unpacked: " + $_.Exception.Message)
        return $result
    }

    $problem = Test-ApkGameTree -GameDir $newDir
    if ($problem) {
        Remove-Item -LiteralPath $newDir -Recurse -Force -ErrorAction SilentlyContinue
        $result.Reason = $problem
        return $result
    }

    # swap: game -> game.old, game.new -> game
    if (Test-Path -LiteralPath $oldDir) { Remove-Item -LiteralPath $oldDir -Recurse -Force }
    $hadPrevious = Test-Path -LiteralPath $GameDir
    if ($hadPrevious) {
        [System.IO.Directory]::Move($GameDir, $oldDir)
    }
    [System.IO.Directory]::Move($newDir, $GameDir)

    if ($hadPrevious) {
        if ($NoKeepPrevious) {
            Remove-Item -LiteralPath $oldDir -Recurse -Force -ErrorAction SilentlyContinue
        } else {
            if (Test-Path -LiteralPath $prevDir) { Remove-Item -LiteralPath $prevDir -Recurse -Force }
            [System.IO.Directory]::Move($oldDir, $prevDir)
        }
    }

    $manifest = $null
    try { $manifest = Get-ApkManifestInfo -ApkPath $apkItem.FullName } catch { $manifest = $null }

    $newState = [ordered]@{
        apkFile          = $apkItem.Name
        apkPath          = $apkItem.FullName
        apkSize          = [int64]$apkItem.Length
        Stamp            = $stamp
        Package          = ''
        VersionCode      = $null
        VersionName      = ''
        installedAtUtc   = (Get-Date).ToUniversalTime().ToString('s')
        previousApkFile  = ''
        previousVersion  = ''
        previousVersionCode = $null
        previousStamp    = ''
        previousApkSize  = 0
        previousApkPath  = ''
    }
    if ($manifest) {
        $newState.Package = $manifest.Package
        $newState.VersionCode = $manifest.VersionCode
        $newState.VersionName = $manifest.VersionName
    }
    if ($state) {
        $newState.previousApkFile = $state.apkFile
        $newState.previousVersion = $state.VersionName
        $newState.previousVersionCode = $state.VersionCode
        $newState.previousStamp = $state.Stamp
        $newState.previousApkSize = $state.apkSize
        $newState.previousApkPath = $state.apkPath
    }
    if ($StateFile) { Save-ApkInstallState -StateFile $StateFile -State $newState }

    $result.Installed = $true
    $result.Changed = $true
    if ($state) { $result.Previous = [string]$state.apkFile }
    return $result
}

function Set-ApkStateProp {
    <# Sets a property on the install state, adding it when it is missing. #>
    param(
        [Parameter(Mandatory = $true)]$State,
        [Parameter(Mandatory = $true)][string]$Name,
        $Value
    )
    $State | Add-Member -MemberType NoteProperty -Name $Name -Value $Value -Force
}

function Restore-ApkPrevious {
    <# Puts the previous version back (game.prev -> game). #>
    param(
        [Parameter(Mandatory = $true)][string]$GameDir,
        [string]$StateFile = '',
        [string[]]$ApkPaths = @()
    )

    $prevDir = $GameDir + '.prev'
    if (-not (Test-Path -LiteralPath $prevDir)) {
        return @{ Restored = $false; Reason = 'there is no previous version to go back to' }
    }
    $oldDir = $GameDir + '.old'
    if (Test-Path -LiteralPath $oldDir) { Remove-Item -LiteralPath $oldDir -Recurse -Force }
    $hadCurrent = Test-Path -LiteralPath $GameDir
    if ($hadCurrent) {
        [System.IO.Directory]::Move($GameDir, $oldDir)
    }
    [System.IO.Directory]::Move($prevDir, $GameDir)
    if ($hadCurrent) {
        # the version we came from becomes the new "previous", so rolling back
        # and forth does not need a re-install (and a re-download of nothing)
        if (Test-Path -LiteralPath $prevDir) { Remove-Item -LiteralPath $prevDir -Recurse -Force }
        [System.IO.Directory]::Move($oldDir, $prevDir)
    }

    if ($StateFile) {
        $state = Get-ApkInstallState -StateFile $StateFile
        if ($state) {
            # swap current <-> previous for every field that describes the
            # installed tree, so the launcher does not think the rolled back
            # version is still the installed one
            $pairs = @(
                @('apkFile', 'previousApkFile'),
                @('apkPath', 'previousApkPath'),
                @('apkSize', 'previousApkSize'),
                @('Stamp', 'previousStamp'),
                @('VersionCode', 'previousVersionCode'),
                @('VersionName', 'previousVersion')
            )
            foreach ($p in $pairs) {
                $cur = $state.($p[0])
                $old = $state.($p[1])
                $curEmpty = ($null -eq $cur) -or ("$cur" -eq '')
                $oldEmpty = ($null -eq $old) -or ("$old" -eq '')
                if ($curEmpty -and $oldEmpty) { continue }
                if ($oldEmpty) { continue }      # nothing to roll back to
                Set-ApkStateProp -State $state -Name $p[0]  -Value $old
                Set-ApkStateProp -State $state -Name $p[1]  -Value $cur
            }
            Set-ApkStateProp -State $state -Name 'installedAtUtc' `
                -Value ((Get-Date).ToUniversalTime().ToString('s'))

            # A state file written by an older launcher has no previousStamp
            # field, so the stamp of the restored APK is recomputed here.
            if (-not $state.Stamp -and $ApkPaths) {
                foreach ($p in $ApkPaths) {
                    if (-not (Test-Path -LiteralPath $p)) { continue }
                    $it = Get-Item -LiteralPath $p
                    if ([string]::Equals($it.Name, [string]$state.apkFile, [System.StringComparison]::OrdinalIgnoreCase)) {
                        Set-ApkStateProp -State $state -Name 'Stamp' `
                            -Value ('{0}|{1}' -f $it.Length, $it.LastWriteTimeUtc.Ticks)
                        Set-ApkStateProp -State $state -Name 'apkPath' -Value $it.FullName
                        Set-ApkStateProp -State $state -Name 'apkSize' -Value ([int64]$it.Length)
                        break
                    }
                }
            }
            Save-ApkInstallState -StateFile $StateFile -State $state
        }
    }
    return @{ Restored = $true; Reason = '' }
}

# ---------------------------------------------------------------------------
# game data (worlds, settings)
# ---------------------------------------------------------------------------

function Backup-ApkGameData {
    <#
    Copies the writable game data (worlds, options) aside before a version
    switch.  A newer Minecraft can write a world that an older one refuses
    to load, so the backup is the way back.
    #>
    param(
        [Parameter(Mandatory = $true)][string]$DataDir,
        [string]$BackupRoot = '',
        [int]$Keep = 3
    )

    if (-not $BackupRoot) { $BackupRoot = Join-Path (Split-Path -Parent $DataDir) 'backup' }
    $src = Join-Path $DataDir 'games\com.mojang\minecraftpe'
    if (-not (Test-Path -LiteralPath $src)) { return '' }

    New-Item -ItemType Directory -Force -Path $BackupRoot | Out-Null
    $dest = Join-Path $BackupRoot (Get-Date -Format 'yyyyMMdd-HHmmss')
    if (Test-Path -LiteralPath $dest) { Remove-Item -LiteralPath $dest -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $dest | Out-Null
    Write-Host '  ワールドデータをバックアップしています...' -ForegroundColor DarkGray
    Copy-Item -Path (Join-Path $src '*') -Destination $dest -Recurse -Force -ErrorAction SilentlyContinue

    # keep only the newest $Keep backups
    $old = @(Get-ChildItem -Path $BackupRoot -Directory -ErrorAction SilentlyContinue |
             Sort-Object Name -Descending | Select-Object -Skip $Keep)
    foreach ($d in $old) {
        Remove-Item -LiteralPath $d.FullName -Recurse -Force -ErrorAction SilentlyContinue
    }
    return $dest
}

function Restore-ApkGameData {
    <# Puts a backup of the world data back. #>
    param(
        [Parameter(Mandatory = $true)][string]$DataDir,
        [Parameter(Mandatory = $true)][string]$BackupPath
    )

    if (-not (Test-Path -LiteralPath $BackupPath)) {
        return $false
    }
    $dest = Join-Path $DataDir 'games\com.mojang\minecraftpe'
    New-Item -ItemType Directory -Force -Path $dest | Out-Null
    Copy-Item -Path (Join-Path $BackupPath '*') -Destination $dest -Recurse -Force -ErrorAction SilentlyContinue
    return $true
}
