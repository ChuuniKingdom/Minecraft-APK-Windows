# pack-importer.ps1 - import distributed worlds / addons from a "mods" folder
#
#   Supported: .mcworld / .mctemplate / .mcpack / .mcaddon
#   (all four are plain zip archives; .mcaddon is a zip of several packs)
#
# Rules (issue #43):
#   - a NEW file in the imports folder is extracted once into
#     <data-dir>\games\com.mojang\... (minecraftWorlds / resource_packs /
#     behavior_packs / skin_packs / world_templates) and remembered in a
#     state file next to the data dir (pack-imports.json)
#   - a file that was there before and is STILL THERE is left alone
#   - a file that was imported before and is now GONE from the folder is
#     uninstalled (the folders it created are removed)
#
# Usage (library, from launch.ps1):
#     . .\pack-importer.ps1
#     Import-Packs -DataDir .\data -ImportsDir .\mods
# Usage (stand-alone):
#     powershell -NoProfile -ExecutionPolicy Bypass -File pack-importer.ps1 `
#         [-DataDir <dir>] [-ImportsDir <dir>] [-Status]
#
# The state file records, per imported source file, the folders that were
# created relative to games\com.mojang - that mapping is what makes the
# uninstall safe (we only ever delete paths inside games\com.mojang).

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

# only ever delete inside games\com.mojang
function Remove-ImportedDir([string]$MojangDir, [string]$RelPath) {
    $root = [System.IO.Path]::GetFullPath($MojangDir).TrimEnd('\')
    $full = [System.IO.Path]::GetFullPath((Join-Path $MojangDir $RelPath))
    if (-not $full.StartsWith($root + '\', [System.StringComparison]::OrdinalIgnoreCase)) {
        return (Get-SafeFolderName $RelPath)   # refuse anything outside com.mojang
    }
    if (Test-Path -LiteralPath $full) {
        Remove-Item -LiteralPath $full -Recurse -Force
    }
    return $null
}

# ---- state ------------------------------------------------------------------

function Read-PackImportState([string]$StatePath) {
    if (-not (Test-Path -LiteralPath $StatePath)) {
        return @{ version = 1; imports = @() }
    }
    try {
        $raw = Get-Content -LiteralPath $StatePath -Raw -Encoding UTF8
        $obj = $raw | ConvertFrom-Json
    } catch {
        # a corrupt state file would silently forget the uninstall mapping -
        # keep it aside and start a new one (worlds are never touched by this)
        try { Move-Item -LiteralPath $StatePath -Destination ($StatePath + '.broken-' + (Get-Date -Format 'yyyyMMdd-HHmmss')) -Force } catch {}
        return @{ version = 1; imports = @() }
    }
    $imports = @()
    if ($obj -and $obj.imports) { $imports = @($obj.imports) }
    return @{ version = 1; imports = $imports }
}

function Save-PackImportState([string]$StatePath, $State) {
    $dir = Split-Path -Parent $StatePath
    if ($dir -and -not (Test-Path -LiteralPath $dir)) { New-Item -ItemType Directory -Force $dir | Out-Null }
    $json = @{ version = 1; imports = @($State.imports) } | ConvertTo-Json -Depth 4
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

  - 新しく入れたファイル  -> 自動でインストールします
  - 前からあったファイル  -> 何も変わりません
  - 前にあって消したファイル -> 自動でアンインストールします
    （このフォルダから削除しても、ゲーム内のワールド一覧などから消えるだけです）

ここに入れたファイル自体は消えません（取り込み後もこのまま置いておいてください。
消すとインストールした内容もまとめて消えます）。
'@
    return $readme
}

# ---- main entry -------------------------------------------------------------

# Imports new files / uninstalls removed files / leaves unchanged files alone.
# Returns a summary object; prints only when something actually happened.
function Import-Packs {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory = $true)] [string]$DataDir,
        [string]$ImportsDir = '',
        [switch]$Silent     # suppress the console output (popups print their own)
    )

    $result = [pscustomobject]@{
        Imported    = @()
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

    $state = Read-PackImportState $StatePath
    $knownNames = Get-StateNames $state

    # current files in the imports folder
    $exts = Get-PackImportExtensions
    $current = @()
    foreach ($f in (Get-ChildItem -LiteralPath $ImportsDir -File -ErrorAction SilentlyContinue)) {
        if ($exts -contains $f.Extension.ToLower()) { $current += $f }
    }
    $currentNames = @($current | ForEach-Object { $_.Name.ToLower() })

    # ---- 1. files that disappeared from the folder -> uninstall -------------
    $newImports = New-Object System.Collections.ArrayList
    foreach ($entry in @($state.imports)) {
        $name = [string]$entry.file
        if (-not $name) { continue }
        if ($currentNames -contains $name.ToLower()) {
            [void]$newImports.Add($entry)
            continue
        }
        $removedNote = @()
        foreach ($rel in @($entry.installed)) {
            $gone = Remove-ImportedDir $mojang ([string]$rel)
            if ($gone) { $removedNote += $gone }
        }
        if (-not $Silent) {
            Write-Host ("[mods] 前回のファイルが消えたためアンインストールしました: {0}" -f $name) -ForegroundColor Yellow
            if ($removedNote.Count -gt 0) {
                Write-Host ("       （消したフォルダ: {0}）" -f ($removedNote -join ', ')) -ForegroundColor DarkYellow
            }
        }
        $result.Uninstalled = @($result.Uninstalled) + @($name)
    }
    $state.imports = @($newImports)

    # ---- 2. new files -> import ---------------------------------------------
    foreach ($f in $current) {
        $lower = $f.Name.ToLower()
        if ($knownNames -contains $lower) {
            $result.Kept = @($result.Kept) + @($f.Name)
            continue   # was there last time: change nothing
        }
        $temp = $null
        try {
            $kind = Get-PackKind $f.FullName
            $temp = New-ImportTempDir
            Expand-PackArchive $f.FullName $temp
            $needle = if ($kind -eq 'world' -or $kind -eq 'template') { @('level.dat', 'levelname.txt') } else { @('manifest.json') }
            $payloads = Find-PackPayloadDirs $temp $needle
            if ($payloads.Count -eq 0) { throw "この中にワールド / パックの中身が見つかりませんでした" }

            $installedRel = @()
            foreach ($p in $payloads) {
                if ($kind -eq 'world' -or $kind -eq 'template') {
                    $destRoot = if ($kind -eq 'template') { 'world_templates' } else { 'minecraftWorlds' }
                    $name = $f.BaseName
                    $lnFile = Join-Path $p 'levelname.txt'
                    if (Test-Path -LiteralPath $lnFile) {
                        try { $ln = (Get-Content -LiteralPath $lnFile -TotalCount 1 -Encoding UTF8 -ErrorAction Stop); if ($ln) { $name = [string]$ln } } catch {}
                    }
                    $destRootDir = Join-Path $mojang $destRoot
                    New-Item -ItemType Directory -Force $destRootDir | Out-Null
                    $dest = Get-UniqueDestDir $destRootDir $name
                } else {
                    $manifest = $null
                    try { $manifest = Get-Content -LiteralPath (Join-Path $p 'manifest.json') -Raw -Encoding UTF8 | ConvertFrom-Json } catch {}
                    $destRoot = Get-PackDestFolder $manifest
                    if (-not $destRoot) { throw "manifest.json が読めないため、どの種類のパックか分かりません" }
                    $destRootDir = Join-Path $mojang $destRoot
                    New-Item -ItemType Directory -Force $destRootDir | Out-Null
                    # folder name: the pack's own name when the manifest has one
                    $packName = $f.BaseName
                    if ($manifest -and $manifest.header -and $manifest.header.name) { $packName = [string]$manifest.header.name }
                    $dest = Get-UniqueDestDir $destRootDir $packName
                }
                Move-Item -LiteralPath $p -Destination $dest
                $installedRel += ($destRoot + '\' + (Split-Path -Leaf $dest))
            }

            $entry = [pscustomobject]@{
                file      = $f.Name
                installed = @($installedRel)
                time      = (Get-Date).ToString('yyyy-MM-ddTHH:mm:ss')
            }
            [void]$newImports.Add($entry)
            $state.imports = @($newImports)
            $knownNames += $lower
            $result.Imported = @($result.Imported) + @($f.Name)
            if (-not $Silent) {
                Write-Host ("[mods] インストールしました: {0}" -f $f.Name) -ForegroundColor Green
                foreach ($rel in $installedRel) { Write-Host ("       -> {0}" -f $rel) -ForegroundColor DarkGray }
            }
        } catch {
            # not recorded in the state: the next launch will try again
            $result.Failed = @($result.Failed) + @($f.Name)
            if (-not $Silent) {
                Write-Host ("[mods] 取り込みに失敗しました: {0}" -f $f.Name) -ForegroundColor Red
                Write-Host ("       {0}" -f $_.Exception.Message) -ForegroundColor DarkRed
            }
        } finally {
            if ($temp -and (Test-Path -LiteralPath $temp)) { Remove-Item -LiteralPath $temp -Recurse -Force -ErrorAction SilentlyContinue }
        }
    }

    # ---- 3. persist the state ------------------------------------------------
    $changed = ($result.Imported.Count -gt 0) -or ($result.Uninstalled.Count -gt 0)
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
