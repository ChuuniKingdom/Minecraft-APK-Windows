# =====================================================================
# vendor-for-github.ps1
#
# Purpose:
#   Every component under emulator-dev/ is a clone of an upstream repo
#   (github.com/minecraft-linux/*) and carries its own .git directory.
#   The Windows port's changes live as UNCOMMITTED working-tree changes
#   inside those clones, so recording them as submodules (gitlinks) would
#   silently drop the port diff.
#
#   This script moves the nested .git directories and .gitmodules files
#   into a backup directory (emulator-dev/.nested-git-backup, gitignored)
#   so the parent repository tracks all sources as ordinary files - i.e.
#   it "vendors" the upstream clones together with the port diff.
#
# Safety:
#   - The nested .git dirs contain upstream packs and the upstream base
#     commit only; the port diff is uncommitted and therefore lives in the
#     working tree, which this script does not touch.
#   - Nothing is deleted. -Restore puts every entry back.
#
# Usage:
#   powershell -File emulator-dev/tools/vendor-for-github.ps1
#   powershell -File emulator-dev/tools/vendor-for-github.ps1 -Restore
# =====================================================================
param(
    [switch]$Restore,
    [string]$DevDir = ""
)

$ErrorActionPreference = "Stop"

if (-not $DevDir) {
    # .../Minecraft emulator/emulator-dev/tools -> .../Minecraft emulator/emulator-dev
    $DevDir = Split-Path -Parent $PSScriptRoot
}
$DevDir = (Resolve-Path $DevDir).Path
$BackupDir = Join-Path $DevDir ".nested-git-backup"
$ManifestPath = Join-Path $BackupDir "manifest.json"

Write-Host "vendor-for-github: DevDir = $DevDir"

# --- safety guard ---------------------------------------------------
# DevDir must be a SUBTREE of the outer repository, never the outer
# repository's own root.  If it were the root, this script would move the
# outer .git itself into the backup and destroy the repository.
$outerTop = $null
try {
    $outerTop = (& git -C $DevDir rev-parse --show-toplevel 2>$null | Select-Object -First 1)
} catch {
    $outerTop = $null
}
if ($outerTop) {
    $outerTop = (Resolve-Path $outerTop).Path
    if ($outerTop -eq $DevDir) {
        Write-Error "Refusing to run: DevDir ($DevDir) is itself a git repository root. Point -DevDir at a subtree (e.g. emulator-dev) instead."
        exit 2
    }
}

if ($Restore) {
    if (-not (Test-Path $ManifestPath)) {
        Write-Host "restore: manifest not found ($ManifestPath) - nothing to do"
        exit 0
    }
    $manifest = Get-Content $ManifestPath -Raw | ConvertFrom-Json
    foreach ($entry in $manifest) {
        $dest = Join-Path $DevDir $entry.path
        $src = Join-Path $BackupDir $entry.backup
        if (Test-Path $src) {
            New-Item -ItemType Directory -Force (Split-Path -Parent $dest) | Out-Null
            Move-Item -Force $src $dest
            Write-Host "restored: $dest"
        }
    }
    Write-Host "restore: done. backup dir can be removed manually: $BackupDir"
    exit 0
}

New-Item -ItemType Directory -Force $BackupDir | Out-Null

# --- enumerate ------------------------------------------------------
# Skip the backup directory itself and any CMake build tree.
$skipRegex = '\\build[^\\]*(\\|$)'

function Test-Skipped([string]$full) {
    if ($full.StartsWith($BackupDir, [System.StringComparison]::OrdinalIgnoreCase)) { return $true }
    if ($full -match $skipRegex) { return $true }
    return $false
}

$targets = @()

$gitDirs = Get-ChildItem -Path $DevDir -Recurse -Force -Directory -Filter ".git" -ErrorAction SilentlyContinue
foreach ($d in $gitDirs) {
    if (Test-Skipped $d.FullName) { continue }
    $targets += [pscustomobject]@{ path = (Resolve-Path -Relative $d.FullName); full = $d.FullName; kind = "gitdir" }
}

$gitFiles = Get-ChildItem -Path $DevDir -Recurse -Force -File -Filter ".git" -ErrorAction SilentlyContinue
foreach ($f in $gitFiles) {
    if (Test-Skipped $f.FullName) { continue }
    $targets += [pscustomobject]@{ path = (Resolve-Path -Relative $f.FullName); full = $f.FullName; kind = "gitfile" }
}

$modules = Get-ChildItem -Path $DevDir -Recurse -Force -File -Filter ".gitmodules" -ErrorAction SilentlyContinue
foreach ($m in $modules) {
    if (Test-Skipped $m.FullName) { continue }
    $targets += [pscustomobject]@{ path = (Resolve-Path -Relative $m.FullName); full = $m.FullName; kind = "gitmodules" }
}

Write-Host "found $($targets.Count) nested git entries to vendor"

# --- move -----------------------------------------------------------
$manifest = @()
$i = 0
foreach ($t in $targets) {
    $i++
    $safe = ($t.path -replace '^[./\\]+', '') -replace '[\\/]+', '__'
    $backupName = "$safe.$($t.kind)"

    $src = Join-Path $BackupDir $backupName
    if (-not (Test-Path $t.full)) {
        Write-Host "  [$i/$($targets.Count)] already vendored: $($t.path)"
        $manifest += [pscustomobject]@{ path = $t.path; backup = $backupName; kind = $t.kind }
        continue
    }

    Move-Item -Force $t.full $src
    Write-Host "  [$i/$($targets.Count)] vendored: $($t.path) -> .nested-git-backup/$backupName"
    $manifest += [pscustomobject]@{ path = $t.path; backup = $backupName; kind = $t.kind }
}

$manifest | ConvertTo-Json -Depth 4 | Set-Content -Path $ManifestPath -Encoding utf8
Write-Host "vendor-for-github: manifest written to $ManifestPath"
Write-Host "vendor-for-github: done."
