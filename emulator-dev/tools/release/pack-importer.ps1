# pack-importer.ps1 - import distributed worlds / addons from a "mods" folder
#
#   Supported: .mcworld / .mctemplate / .mcpack / .mcaddon
#   (all four are plain zip archives; .mcaddon is a zip of several packs)
#
# Rules (issue #43 + issue #45):
#   - a NEW file in the imports folder is extracted once into
#     <data-dir>\games\com.mojang\... (minecraftWorlds / resource_packs /
#     behavior_packs / skin_packs / world_templates) and remembered in a
#     state file next to the data dir (pack-imports.json)
#   - a file that was there before AND HAS THE SAME CONTENT (sha256) is
#     left alone
#   - a file with the SAME NAME but DIFFERENT CONTENT is an update: the
#     folders the old version created are removed, the new one is installed
#   - a file that was imported before and is now GONE from the folder is
#     uninstalled (the folders it created are removed)
#
# Uninstall safety does not depend on the state file alone: every installed
# payload folder also carries a marker file ".mcpe-import-meta.json" with
# (source file name, content hash).  If the state file is lost or reset, the
# markers are swept instead, so deleting a mods file still uninstalls its
# content.  Manual copies of a pack (same header.uuid, no marker) are
# superseded by the imported copy, so imports never leave duplicates behind.
#
# Usage (library, from launch.ps1):
#     . .\pack-importer.ps1
#     Import-Packs -DataDir .\data -ImportsDir .\mods
# Usage (stand-alone):
#     powershell -NoProfile -ExecutionPolicy Bypass -File pack-importer.ps1 `
#         [-DataDir <dir>] [-ImportsDir <dir>] [-Status]
#
# The state file records, per imported source file, the folders that were
# created relative to games\com.mojang plus the source content hash - that
# mapping is what makes the update / uninstall safe (we only ever delete
# paths inside games\com.mojang).

$ErrorActionPreference = 'Stop'

# ---- helpers ----------------------------------------------------------------

function Get-MojangDir([string]$DataDir) {
    return (Join-Path $DataDir 'games\com.mojang')
}

function Get-PackImportStatePath([string]$DataDir) {
    return (Join-Path $DataDir 'pack-imports.json')
}

function Get-PackKind([string]$Path) {
    switch ([System.IO.Path]::GetExtension($Path).ToLower()) {
        '.mcworld'    { 'world' }
        '.mctemplate' { 'template' }
        '.mcpack'     { 'pack' }
        '.mcaddon'    { 'addon' }
        default       { '' }
    }
}

function Get-PackImportExtensions {
    return @('.mcworld', '.mctemplate', '.mcpack', '.mcaddon')
}

# sha256 of a source file, lower-case hex ('' when it cannot be read)
function Get-SourceFileHash([string]$Path) {
    try {
        return (Get-FileHash -LiteralPath $Path -Algorithm SHA256 -ErrorAction Stop).Hash.ToLower()
    } catch {
        return ''
    }
}

# manifest.json "modules[].type" -> com.mojang subfolder the pack goes into
function Get-PackDestFolder([object]$Manifest) {
    $types = @()
    if ($Manifest -and $Manifest.modules) {
        foreach ($m in @($Manifest.modules)) {
            if ($m -and $m.type) { $types += ([string]$m.type).ToLower() }
        }
    }
    if ($types -contains 'resources') { return 'resource_packs' }
    if ($types -contains 'data' -or $types -contains 'client_data') { return 'behavior_packs' }
    if ($types -contains 'skin_pack') { return 'skin_packs' }
    if ($types -contains 'world_template') { return 'world_templates' }
    if ($types -contains 'javascript') { return 'behavior_packs' }
    return ''
}

# breadth-first search for payload folders (a folder that directly contains
# the needle file).  Pack folders are not descended into, so an .mcaddon
# holding several packs yields one result per pack.
function Find-PackPayloadDirs([string]$Root, [string[]]$Needles) {
    $found = @()
    $queue = New-Object System.Collections.Queue
    $queue.Enqueue((Get-Item -LiteralPath $Root).FullName)
    while ($queue.Count -gt 0) {
        $dir = $queue.Dequeue()
        $hit = $false
        foreach ($n in $Needles) {
            if (Test-Path -LiteralPath (Join-Path $dir $n)) { $hit = $true; break }
        }
        if ($hit) { $found += $dir; continue }
        foreach ($child in (Get-ChildItem -LiteralPath $dir -Directory -ErrorAction SilentlyContinue)) {
            $queue.Enqueue($child.FullName)
        }
    }
    return ,$found
}

# Windows-forbidden characters out of a folder name, plus a length cap
function Get-SafeFolderName([string]$Name) {
    $n = [string]$Name
    if (-not $n) { return 'import' }
    $n = ($n -replace '[\\/:*?"<>|]', '_').Trim().TrimEnd('.').Trim()
    if (-not $n) { $n = 'import' }
    if ($n.Length -gt 64) { $n = $n.Substring(0, 64).Trim() }
    if (-not $n) { $n = 'import' }
    return $n
}

function Get-UniqueDestDir([string]$Parent, [string]$Name) {
    $base = Get-SafeFolderName $Name
    $cand = Join-Path $Parent $base
    $i = 2
    while (Test-Path -LiteralPath $cand) {
        if ($i -gt 50) { throw ("the same folder name exists too many times: " + $cand) }
        $cand = Join-Path $Parent ("{0} ({1})" -f $base, $i)
        $i++
    }
    return $cand
}

function Expand-PackArchive([string]$ZipPath, [string]$DestDir) {
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    New-Item -ItemType Directory -Force $DestDir | Out-Null
    [System.IO.Compression.ZipFile]::ExtractToDirectory($ZipPath, $DestDir)
}

function New-ImportTempDir {
    $t = Join-Path ([System.IO.Path]::GetTempPath()) ("mcpe-import-" + [guid]::NewGuid().ToString('N').Substring(0, 8))
    New-Item -ItemType Directory -Force $t | Out-Null
    return $t
}

# ---- import markers (uninstall bookkeeping that lives on disk) --------------

function Get-ImportMarkerPath([string]$Dir) {
    return (Join-Path $Dir '.mcpe-import-meta.json')
}

function Write-ImportMarker([string]$Dir, [string]$SourceName, [string]$Hash) {
    $marker = @{
        tool   = 'minecraft-apk-windows pack-importer'
        source = $SourceName
        hash   = $Hash
        time   = (Get-Date).ToString('yyyy-MM-ddTHH:mm:ss')
    }
    $json = $marker | ConvertTo-Json
    Set-Content -LiteralPath (Get-ImportMarkerPath $Dir) -Value $json -Encoding UTF8
}

function Read-ImportMarker([string]$Dir) {
    $p = Get-ImportMarkerPath $Dir
    if (-not (Test-Path -LiteralPath $p)) { return $null }
    try {
        return (Get-Content -LiteralPath $p -Raw -Encoding UTF8 | ConvertFrom-Json)
    } catch {
        return $null
    }
}

# scan the five com.mojang payload roots for folders that carry a marker;
# returns a hashtable: lower-case source file name -> list of
# @{ dir = full path; root = com.mojang subfolder; leaf = folder name;
#    hash = marker hash; source = marker source name }
function Get-MarkedDirsBySource([string]$MojangDir) {
    $map = @{}
    $roots = @('minecraftWorlds', 'world_templates', 'resource_packs', 'behavior_packs', 'skin_packs')
    foreach ($r in $roots) {
        $rootDir = Join-Path $MojangDir $r
        if (-not (Test-Path -LiteralPath $rootDir)) { continue }
        foreach ($d in (Get-ChildItem -LiteralPath $rootDir -Directory -ErrorAction SilentlyContinue)) {
            $m = Read-ImportMarker $d.FullName
            if ($m -and $m.source) {
                $k = ([string]$m.source).ToLower()
                if (-not $map.ContainsKey($k)) { $map[$k] = New-Object System.Collections.ArrayList }
                [void]$map[$k].Add(@{
                    dir    = $d.FullName
                    root   = $r
                    leaf   = $d.Name
                    hash   = [string]$m.hash
                    source = [string]$m.source
                })
            }
        }
    }
    return $map
}

# make sure every recorded payload folder carries a marker (repairs markers
# the user deleted, and back-fills markers for pre-marker imports)
function Ensure-ImportMarkers([string]$MojangDir, $InstalledRel, [string]$SourceName, [string]$Hash) {
    foreach ($rel in @($InstalledRel)) {
        $dir = Join-Path $MojangDir ([string]$rel)
        if (-not (Test-Path -LiteralPath $dir)) { continue }
        if (Test-Path -LiteralPath (Get-ImportMarkerPath $dir)) { continue }
        try { Write-ImportMarker $dir $SourceName $Hash } catch {}
    }
}

# ---- deletion (only ever inside games\com.mojang) ---------------------------

function Remove-ImportedPathFull([string]$MojangDir, [string]$FullPath) {
    $root = [System.IO.Path]::GetFullPath($MojangDir).TrimEnd('\')
    $full = [System.IO.Path]::GetFullPath($FullPath)
    if (-not $full.StartsWith($root + '\', [System.StringComparison]::OrdinalIgnoreCase)) {
        return (Get-SafeFolderName $FullPath)   # refuse anything outside com.mojang
    }
    if (Test-Path -LiteralPath $full) {
        Remove-Item -LiteralPath $full -Recurse -Force
    }
    return $null
}

# only ever delete inside games\com.mojang (relative-path form)
function Remove-ImportedDir([string]$MojangDir, [string]$RelPath) {
    $full = [System.IO.Path]::GetFullPath((Join-Path $MojangDir $RelPath))
    return (Remove-ImportedPathFull $MojangDir $full)
}

# remove every folder a source file installed: the ones the state file
# remembers (rel paths) plus the ones its markers mark (full paths)
function Remove-DirsForSource([string]$MojangDir, $InstalledRel, $MarkedList) {
    foreach ($rel in @($InstalledRel)) {
        if ($rel) { Remove-ImportedDir $MojangDir ([string]$rel) | Out-Null }
    }
    foreach ($mk in @($MarkedList)) {
        if ($mk -and $mk.dir) { Remove-ImportedPathFull $MojangDir ([string]$mk.dir) | Out-Null }
    }
}

# supersede manual / orphan copies of the same pack (same header.uuid):
# after a successful import, remove sibling folders in the same root whose
# manifest uuid matches, unless their marker belongs to a different source
function Remove-UnmarkedUuidSiblings([string]$MojangDir, [string]$DestRoot, [string]$Uuid, [string]$KeepDir, [string]$SourceName) {
    if (-not $Uuid) { return }
    $rootDir = Join-Path $MojangDir $DestRoot
    if (-not (Test-Path -LiteralPath $rootDir)) { return }
    # compare normalized full paths: $KeepDir can arrive in 8.3 short form
    # (e.g. C:\Users\GALLER~1\...) while Get-ChildItem reports long paths,
    # and a raw -ieq would then treat the folder we just installed as a
    # "manual copy" and delete it
    $keepFull = [System.IO.Path]::GetFullPath($KeepDir).TrimEnd('\')
    foreach ($d in (Get-ChildItem -LiteralPath $rootDir -Directory -ErrorAction SilentlyContinue)) {
        if (([System.IO.Path]::GetFullPath($d.FullName).TrimEnd('\')) -ieq $keepFull) { continue }
        $mf = Join-Path $d.FullName 'manifest.json'
        if (-not (Test-Path -LiteralPath $mf)) { continue }
        $m = $null
        try { $m = Get-Content -LiteralPath $mf -Raw -Encoding UTF8 | ConvertFrom-Json } catch {}
        if (-not $m -or -not $m.header -or -not $m.header.uuid) { continue }
        if ([string]$m.header.uuid -ne $Uuid) { continue }
        $mk = Read-ImportMarker $d.FullName
        if ($mk -and $mk.source -and (([string]$mk.source).ToLower() -ne $SourceName.ToLower())) { continue }
        Remove-ImportedPathFull $MojangDir $d.FullName | Out-Null
    }
}

# ---- install one source file ------------------------------------------------

# extract $File and move every payload folder into com.mojang; each moved
# folder carries an import marker.  Returns the rel paths of what was
# installed.  Throws on failure (nothing is recorded in the state then).
function Install-PackSource($File, [string]$MojangDir, [string]$Hash) {
    $kind = Get-PackKind $File.FullName
    $temp = $null
    try {
        $temp = New-ImportTempDir
        Expand-PackArchive $File.FullName $temp
        $needle = if ($kind -eq 'world' -or $kind -eq 'template') { @('level.dat', 'levelname.txt') } else { @('manifest.json') }
        $payloads = Find-PackPayloadDirs $temp $needle
        if ($payloads.Count -eq 0) { throw "この中にワールド / パックの中身が見つかりませんでした" }

        $installedRel = @()
        foreach ($p in $payloads) {
            if ($kind -eq 'world' -or $kind -eq 'template') {
                $destRoot = if ($kind -eq 'template') { 'world_templates' } else { 'minecraftWorlds' }
                $name = $File.BaseName
                $lnFile = Join-Path $p 'levelname.txt'
                if (Test-Path -LiteralPath $lnFile) {
                    try { $ln = (Get-Content -LiteralPath $lnFile -TotalCount 1 -Encoding UTF8 -ErrorAction Stop); if ($ln) { $name = [string]$ln } } catch {}
                }
                $destRootDir = Join-Path $MojangDir $destRoot
                New-Item -ItemType Directory -Force $destRootDir | Out-Null
                $dest = Get-UniqueDestDir $destRootDir $name
                $uuid = ''
            } else {
                $manifest = $null
                try { $manifest = Get-Content -LiteralPath (Join-Path $p 'manifest.json') -Raw -Encoding UTF8 | ConvertFrom-Json } catch {}
                $destRoot = Get-PackDestFolder $manifest
                if (-not $destRoot) { throw "manifest.json が読めないため、どの種類のパックか分かりません" }
                $destRootDir = Join-Path $MojangDir $destRoot
                New-Item -ItemType Directory -Force $destRootDir | Out-Null
                # folder name: the pack's own name when the manifest has one
                $packName = $File.BaseName
                if ($manifest -and $manifest.header -and $manifest.header.name) { $packName = [string]$manifest.header.name }
                $dest = Get-UniqueDestDir $destRootDir $packName
                $uuid = ''
                if ($manifest -and $manifest.header -and $manifest.header.uuid) { $uuid = [string]$manifest.header.uuid }
            }
            # the marker travels with the payload: write it before the move
            Write-ImportMarker $p $File.Name $Hash
            Move-Item -LiteralPath $p -Destination $dest
            $installedRel += ($destRoot + '\' + (Split-Path -Leaf $dest))
            if ($uuid) { Remove-UnmarkedUuidSiblings $MojangDir $destRoot $uuid $dest $File.Name }
        }
        return ,@($installedRel)
    } finally {
        if ($temp -and (Test-Path -LiteralPath $temp)) { Remove-Item -LiteralPath $temp -Recurse -Force -ErrorAction SilentlyContinue }
    }
}

# ---- state ------------------------------------------------------------------

function Read-PackImportState([string]$StatePath) {
    if (-not (Test-Path -LiteralPath $StatePath)) {
        return @{ version = 2; imports = @() }
    }
    try {
        $raw = Get-Content -LiteralPath $StatePath -Raw -Encoding UTF8
        $obj = $raw | ConvertFrom-Json
    } catch {
        # a corrupt state file would silently forget the uninstall mapping -
        # keep it aside and start a new one (markers still cover uninstall)
        try { Move-Item -LiteralPath $StatePath -Destination ($StatePath + '.broken-' + (Get-Date -Format 'yyyyMMdd-HHmmss')) -Force } catch {}
        return @{ version = 2; imports = @() }
    }
    $imports = @()
    if ($obj -and $obj.imports) { $imports = @($obj.imports) }
    $version = 1
    if ($obj -and $obj.version) { try { $version = [int]$obj.version } catch { $version = 1 } }
    # normalize: every entry has file / installed / hash (pre-hash entries get '')
    foreach ($e in $imports) {
        if (-not ($e.PSObject.Properties['installed']) -or $null -eq $e.installed) {
            $e | Add-Member -NotePropertyName installed -NotePropertyValue @() -Force
        }
        if (-not ($e.PSObject.Properties['hash']) -or $null -eq $e.hash) {
            $e | Add-Member -NotePropertyName hash -NotePropertyValue '' -Force
        }
    }
    return @{ version = $version; imports = $imports }
}

function Save-PackImportState([string]$StatePath, $State) {
    $dir = Split-Path -Parent $StatePath
    if ($dir -and -not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Force $dir | Out-Null }
    $json = @{ version = 2; imports = @($State.imports) } | ConvertTo-Json -Depth 4
    # ASCII-safe if possible, but keep the file UTF8 so file names survive
    Set-Content -LiteralPath $StatePath -Value $json -Encoding UTF8
}

function Get-StateNames($State) {
    $names = @()
    foreach ($e in @($State.imports)) { if ($e.file) { $names += ([string]$e.file).ToLower() } }
    return $names
}

# ---- the imports folder (with a beginner-readable note) ---------------------

function New-ImportsDirReadme([string]$ImportsDir) {
    $readme = Join-Path $ImportsDir 'README-ここにワールドやアドオンを入れてください.txt'
    if (Test-Path -LiteralPath $readme) { return $readme }
    Set-Content -LiteralPath $readme -Encoding utf8 -Value @'
このフォルダに、配布されているワールドやアドオンを入れておくと、
次に「Minecraft-Windows.bat」を起動したときに自動で取り込み（インストール）されます。

  対応ファイル:  .mcworld  .mctemplate  .mcpack  .mcaddon

  - 新しく入れたファイル            -> 自動でインストールします
  - 前からあった同じファイル         -> 何も変わりません
  - 同じ名前のまま入れ替えたファイル -> 自動で更新します
      （前にインストールした内容は消えて、新しいファイルの内容に置き替わります。
        ワールドの場合、前のワールドのプレイ状態も新しいワールドに置き替わるので
        続きで遊びたいときは置き替えないでください）
  - 前にあって消したファイル        -> 自動でアンインストールします
    （このフォルダから削除すると、ゲーム内のワールド一覧などからも消えます）

ここに入れたファイル自体は消えません（取り込み後もこのまま置いておいてください。
消すとインストールした内容もまとめて消えます）。
'@
    return $readme
}

# ---- main entry -------------------------------------------------------------

# Imports new files / updates overwritten files / uninstalls removed files /
# leaves unchanged files alone.  Returns a summary object; prints only when
# something actually happened.
function Import-Packs {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory = $true)] [string]$DataDir,
        [string]$ImportsDir = '',
        [switch]$Silent     # suppress the console output (popups print their own)
    )

    $result = [pscustomobject]@{
        Imported    = @()
        Updated     = @()
        Uninstalled = @()
        Kept        = @()
        Failed      = @()
        StatePath   = ''
    }

    if (-not $ImportsDir) { $ImportsDir = Join-Path $DataDir 'games\com.mojang' }
    $mojang = Get-MojangDir $DataDir
    $statePath = Get-PackImportStatePath $DataDir
    $result.StatePath = $statePath

    New-Item -ItemType Directory -Force $ImportsDir | Out-Null
    New-Item -ItemType Directory -Force $mojang | Out-Null
    New-ImportsDirReadme $ImportsDir | Out-Null

    $state = Read-PackImportState $statePath
    $marked = Get-MarkedDirsBySource $mojang

    # current files in the imports folder (+ their content hashes)
    $exts = Get-PackImportExtensions
    $current = @()
    foreach ($f in (Get-ChildItem -LiteralPath $ImportsDir -File -ErrorAction SilentlyContinue)) {
        if ($exts -contains $f.Extension.ToLower()) { $current += $f }
    }
    $currentNames = @($current | ForEach-Object { $_.Name.ToLower() })
    $hashByName = @{}
    foreach ($f in $current) { $hashByName[$f.Name.ToLower()] = Get-SourceFileHash $f.FullName }

    $keptNames = @{}
    $handled = @{}        # source names already decided in sections 1-2
    $updateNames = @{}    # source names to re-import as an update in section 3
    $changed = $false
    $newImports = New-Object System.Collections.ArrayList

    # ---- 1. reconcile the imports the state file remembers ------------------
    foreach ($entry in @($state.imports)) {
        $name = [string]$entry.file
        if (-not $name) { continue }
        $lower = $name.ToLower()
        $handled[$lower] = $true

        # gone from the folder -> uninstall (state folders + marker folders)
        if (-not ($currentNames -contains $lower)) {
            $markedList = @()
            if ($marked.ContainsKey($lower)) { $markedList = @($marked[$lower]) }
            Remove-DirsForSource $mojang $entry.installed $markedList
            $result.Uninstalled = @($result.Uninstalled) + @($name)
            $changed = $true
            if (-not $Silent) {
                Write-Host ("[mods] 前回のファイルが消えたためアンインストールしました: {0}" -f $name) -ForegroundColor Yellow
            }
            continue
        }

        $hash = [string]$hashByName[$lower]

        # install destination missing (user deleted the folder by hand) -> repair
        $allThere = $true
        foreach ($rel in @($entry.installed)) {
            if (-not (Test-Path -LiteralPath (Join-Path $mojang ([string]$rel)))) { $allThere = $false; break }
        }
        if (-not $allThere) {
            $markedList = @()
            if ($marked.ContainsKey($lower)) { $markedList = @($marked[$lower]) }
            Remove-DirsForSource $mojang $entry.installed $markedList
            $updateNames[$lower] = $true
            $changed = $true
            continue
        }

        # legacy entry (installed before hashes existed): adopt current content
        if (-not ([string]$entry.hash)) {
            $entry.hash = $hash
            Ensure-ImportMarkers $mojang $entry.installed $name $hash
            [void]$newImports.Add($entry)
            $keptNames[$lower] = $true
            $result.Kept = @($result.Kept) + @($name)
            $changed = $true
            continue
        }

        # same content -> nothing to do (repair any lost markers, cheap)
        if ([string]$entry.hash -eq $hash) {
            Ensure-ImportMarkers $mojang $entry.installed $name $hash
            [void]$newImports.Add($entry)
            $keptNames[$lower] = $true
            $result.Kept = @($result.Kept) + @($name)
            continue
        }

        # same name, different content -> update: remove the old, re-import below
        $markedList = @()
        if ($marked.ContainsKey($lower)) { $markedList = @($marked[$lower]) }
        Remove-DirsForSource $mojang $entry.installed $markedList
        $updateNames[$lower] = $true
        $changed = $true
    }
    $state.imports = @($newImports)

    # ---- 2. marker-only leftovers (state file lost or reset) ----------------
    # these have no state entry; their marker files still say where they came
    # from, so they can be uninstalled, adopted, or updated like state entries
    foreach ($lower in @($marked.Keys)) {
        if ($handled.ContainsKey($lower)) { continue }
        $handled[$lower] = $true
        $list = @($marked[$lower])

        $dispName = $lower
        foreach ($f in $current) { if ($f.Name.ToLower() -eq $lower) { $dispName = $f.Name; break } }

        if (-not ($currentNames -contains $lower)) {
            # the mods file is gone but the state entry was lost: still uninstall
            foreach ($mk in $list) { Remove-ImportedPathFull $mojang ([string]$mk.dir) | Out-Null }
            $result.Uninstalled = @($result.Uninstalled) + @($dispName)
            $changed = $true
            if (-not $Silent) {
                Write-Host ("[mods] 前回のファイルが消えたためアンインストールしました: {0}" -f $dispName) -ForegroundColor Yellow
            }
            continue
        }

        $hash = [string]$hashByName[$lower]
        $markedHashes = @($list | ForEach-Object { $_.hash } | Where-Object { $_ } | Select-Object -Unique)

        if ($markedHashes.Count -eq 1 -and $markedHashes[0] -eq $hash) {
            # same content: rebuild the state entry from the markers, no re-import
            $installedRel = @()
            foreach ($mk in $list) { $installedRel += ([string]$mk.root + '\' + [string]$mk.leaf) }
            $entry = [pscustomobject]@{
                file      = $dispName
                installed = @($installedRel)
                hash      = $hash
                time      = (Get-Date).ToString('yyyy-MM-ddTHH:mm:ss')
            }
            [void]$newImports.Add($entry)
            $keptNames[$lower] = $true
            $result.Kept = @($result.Kept) + @($dispName)
            $changed = $true
            continue
        }

        # content differs: remove the old, re-import below as an update
        foreach ($mk in $list) { Remove-ImportedPathFull $mojang ([string]$mk.dir) | Out-Null }
        $updateNames[$lower] = $true
        $changed = $true
    }
    $state.imports = @($newImports)

    # ---- 3. new and updated files -> import ---------------------------------
    foreach ($f in $current) {
        $lower = $f.Name.ToLower()
        if ($keptNames.ContainsKey($lower)) { continue }   # already decided: change nothing
        $isUpdate = $updateNames.ContainsKey($lower)
        $hash = [string]$hashByName[$lower]
        try {
            $installedRel = Install-PackSource -File $f -MojangDir $mojang -Hash $hash
            $entry = [pscustomobject]@{
                file      = $f.Name
                installed = @($installedRel)
                hash      = $hash
                time      = (Get-Date).ToString('yyyy-MM-ddTHH:mm:ss')
            }
            [void]$newImports.Add($entry)
            $state.imports = @($newImports)
            $changed = $true
            if ($isUpdate) {
                $result.Updated = @($result.Updated) + @($f.Name)
                if (-not $Silent) {
                    Write-Host ("[mods] 上書きを検知したので更新しました: {0}" -f $f.Name) -ForegroundColor Green
                    foreach ($rel in $installedRel) { Write-Host ("       -> {0}" -f $rel) -ForegroundColor DarkGray }
                }
            } else {
                $result.Imported = @($result.Imported) + @($f.Name)
                if (-not $Silent) {
                    Write-Host ("[mods] インストールしました: {0}" -f $f.Name) -ForegroundColor Green
                    foreach ($rel in $installedRel) { Write-Host ("       -> {0}" -f $rel) -ForegroundColor DarkGray }
                }
            }
        } catch {
            # not recorded in the state: the next launch will try again
            $result.Failed = @($result.Failed) + @($f.Name)
            if (-not $Silent) {
                Write-Host ("[mods] 取り込みに失敗しました: {0}" -f $f.Name) -ForegroundColor Red
                Write-Host ("       {0}" -f $_.Exception.Message) -ForegroundColor DarkRed
            }
        }
    }

    # ---- 4. persist the state ------------------------------------------------
    if ($changed) { Save-PackImportState $statePath $state }
    return $result
}

# ---- status (stand-alone) ---------------------------------------------------

function Show-PackImportStatus {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory = $true)] [string]$DataDir,
        [string]$ImportsDir = ''
    )
    $state = Read-PackImportState (Get-PackImportStatePath $DataDir)
    Write-Host ("取り込み状態ファイル: {0}" -f (Get-PackImportStatePath $DataDir))
    if (@($state.imports).Count -eq 0) { Write-Host '  （まだ何も取り込んでいません）'; return }
    foreach ($e in @($state.imports)) {
        Write-Host ("  {0}" -f $e.file)
        foreach ($rel in @($e.installed)) { Write-Host ("    -> {0}" -f $rel) }
        if ($e.hash) { Write-Host ("     hash: {0}" -f ([string]$e.hash).Substring(0, 12) + '…') }
    }
}

# ---- CLI dispatch (does nothing when dot-sourced as a library) ---------------

if ($MyInvocation.InvocationName -ne '.') {
    $cliRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
    $cliData = Join-Path $cliRoot 'data'
    $cliMods = Join-Path $cliRoot 'mods'
    $doStatus = $false
    $doImport = $false
    for ($i = 0; $i -lt $args.Count; $i++) {
        switch -Regex ($args[$i]) {
            '^(?i)-?(status)$' { $doStatus = $true }
            '^(?i)-?(import)$' { $doImport = $true }
            '^(?i)-?(datadir)$' { $i++; if ($i -lt $args.Count) { $cliData = $args[$i] } }
            '^(?i)-?(importsdir)$' { $i++; if ($i -lt $args.Count) { $cliMods = $args[$i] } }
        }
    }
    if (-not ($doStatus -or $doImport)) { $doImport = $true }   # default: run the import
    if ($doStatus) { Show-PackImportStatus -DataDir $cliData }
    if ($doImport) { $null = Import-Packs -DataDir $cliData -ImportsDir $cliMods }
}
