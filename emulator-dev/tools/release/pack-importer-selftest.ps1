# pack-importer-selftest.ps1 - checks Import-Packs without a real game
#
#   powershell -NoProfile -ExecutionPolicy Bypass -File pack-importer-selftest.ps1
#
# Builds tiny fake packs in %TEMP% (they are just zips, like the real ones),
# imports them, and verifies the three rules from issue #43:
#   1. a new file is imported once
#   2. the same file next time changes nothing
#   3. a removed file is uninstalled
# plus name-collision handling and the outside-com.mojang delete guard.
# Exit code 0 = all checks passed, 1 = something failed.

$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
. (Join-Path $here 'pack-importer.ps1')
Set-StrictMode -Off

$fail = 0
$pass = 0

function Check([string]$name, [bool]$ok, [string]$detail = '') {
    if ($ok) {
        Write-Host ("  PASS  " + $name) -ForegroundColor Green
        $script:pass++
    } else {
        Write-Host ("  FAIL  " + $name + "   " + $detail) -ForegroundColor Red
        $script:fail++
    }
}

$root = Join-Path $env:TEMP ('pack-importer-selftest-' + [guid]::NewGuid().ToString('N').Substring(0, 8))
$dataDir = Join-Path $root 'data'
$modsDir = Join-Path $root 'mods'
$mojang = Join-Path $dataDir 'games\com.mojang'
New-Item -ItemType Directory -Force $modsDir | Out-Null

function New-JsonFile([string]$path, [string]$json) {
    $dir = Split-Path -Parent $path
    New-Item -ItemType Directory -Force $dir | Out-Null
    # UTF8 no BOM, like the files the game itself writes
    [IO.File]::WriteAllText($path, $json, (New-Object System.Text.UTF8Encoding($false)))
}

function New-FakePack([string]$zipPath, [hashtable]$folders) {
    $stage = Join-Path $root ('stage-' + [guid]::NewGuid().ToString('N').Substring(0, 6))
    foreach ($k in $folders.Keys) { New-JsonFile (Join-Path $stage ($k + '\' + $folders[$k][0])) $folders[$k][1] }
    if (Test-Path $zipPath) { Remove-Item $zipPath -Force }
    # Compress-Archive only accepts .zip, so write .zip and rename
    $tmpZip = $zipPath + '.zip'
    Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $tmpZip
    Move-Item -LiteralPath $tmpZip -Destination $zipPath
    Remove-Item $stage -Recurse -Force
}

function New-FakeWorld([string]$zipPath, [string]$worldName) {
    $stage = Join-Path $root ('stage-' + [guid]::NewGuid().ToString('N').Substring(0, 6))
    $w = Join-Path $stage 'W1'
    New-Item -ItemType Directory -Force $w | Out-Null
    [IO.File]::WriteAllBytes((Join-Path $w 'level.dat'), @(1, 2, 3, 4))
    [IO.File]::WriteAllText((Join-Path $w 'levelname.txt'), $worldName, (New-Object System.Text.UTF8Encoding($false)))
    if (Test-Path $zipPath) { Remove-Item $zipPath -Force }
    $tmpZip = $zipPath + '.zip'
    Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $tmpZip
    Move-Item -LiteralPath $tmpZip -Destination $zipPath
    Remove-Item $stage -Recurse -Force
}

$rpManifest = '{"format_version":2,"header":{"name":"FAKE-RESOURCE-PACK","uuid":"11111111-1111-1111-1111-111111111111","version":[1,0,0]},"modules":[{"type":"resources","uuid":"22222222-2222-2222-2222-222222222222","version":[1,0,0]}]}'
$bpManifest = '{"format_version":2,"header":{"name":"FAKE-BEHAVIOR-PACK","uuid":"33333333-3333-3333-3333-333333333333","version":[1,0,0]},"modules":[{"type":"data","uuid":"44444444-4444-4444-4444-444444444444","version":[1,0,0]}]}'

$rpZip = Join-Path $modsDir 'resource-pack.mcpack'
$bpZip = Join-Path $modsDir 'behavior-pack.mcpack'
$addonZip = Join-Path $modsDir 'double-pack.mcaddon'
$worldZip = Join-Path $modsDir 'my-world.mcworld'
New-FakePack $rpZip @{ 'RPF' = @('manifest.json', $rpManifest) }
New-FakePack $bpZip @{ 'BPF' = @('manifest.json', $bpManifest) }
New-FakePack $addonZip @{
    'RP2' = @('manifest.json', $rpManifest)
    'BP2' = @('manifest.json', $bpManifest)
}
New-FakeWorld $worldZip 'テストワールド'

try {
    Write-Host 'pack-importer selftest' -ForegroundColor Cyan
    Write-Host ''

    # --- 1. first import installs everything --------------------------------
    $r1 = Import-Packs -DataDir $dataDir -ImportsDir $modsDir -Silent
    Check 'run 1: 4 files imported' ($r1.Imported.Count -eq 4) ($r1.Imported -join ',')
    Check 'run 1: nothing failed' ($r1.Failed.Count -eq 0) ($r1.Failed -join ',')
    Check 'run 1: world installed underlevelname.txt name' `
          (Test-Path -LiteralPath (Join-Path $mojang 'minecraftWorlds\テストワールド\level.dat')) 'level.dat missing'
    Check 'run 1: resource pack installed' `
          (Test-Path -LiteralPath (Join-Path $mojang 'resource_packs\FAKE-RESOURCE-PACK\manifest.json')) 'rp missing'
    Check 'run 1: behavior pack installed' `
          (Test-Path -LiteralPath (Join-Path $mojang 'behavior_packs\FAKE-BEHAVIOR-PACK\manifest.json')) 'bp missing'
    Check 'run 1: mcaddon installed both sides (header name + (2) suffix)' `
          ((Test-Path -LiteralPath (Join-Path $mojang 'resource_packs\FAKE-RESOURCE-PACK (2)\manifest.json')) -and `
           (Test-Path -LiteralPath (Join-Path $mojang 'behavior_packs\FAKE-BEHAVIOR-PACK (2)\manifest.json'))) 'addon sides missing'
    Check 'run 1: state file written' (Test-Path -LiteralPath (Get-PackImportStatePath $dataDir)) 'no state file'
    Check 'run 1: readme note created in mods' `
          (Test-Path -LiteralPath (Join-Path $modsDir 'README-ここにワールドやアドオンを入れてください.txt')) 'no readme'

    # --- 2. second run with the same files changes nothing -------------------
    $before = Get-ChildItem -LiteralPath $mojang -Recurse -File | Measure-Object
    $stamp1 = (Get-Item -LiteralPath (Join-Path $mojang 'resource_packs\FAKE-RESOURCE-PACK\manifest.json')).LastWriteTimeUtc
    $r2 = Import-Packs -DataDir $dataDir -ImportsDir $modsDir -Silent
    $after = Get-ChildItem -LiteralPath $mojang -Recurse -File | Measure-Object
    $stamp2 = (Get-Item -LiteralPath (Join-Path $mojang 'resource_packs\FAKE-RESOURCE-PACK\manifest.json')).LastWriteTimeUtc
    Check 'run 2: 4 files kept' ($r2.Kept.Count -eq 4) ($r2.Kept -join ',')
    Check 'run 2: nothing imported' ($r2.Imported.Count -eq 0) ($r2.Imported -join ',')
    Check 'run 2: nothing uninstalled' ($r2.Uninstalled.Count -eq 0) ($r2.Uninstalled -join ',')
    Check 'run 2: no files were touched' ($before.Count -eq $after.Count) ("{0} -> {1}" -f $before.Count, $after.Count)
    Check 'run 2: install stamp unchanged' ($stamp1 -eq $stamp2) 'manifest rewritten'

    # --- 3. removing a source file uninstalls what it installed --------------
    Remove-Item -LiteralPath $worldZip -Force
    Remove-Item -LiteralPath $bpZip -Force
    $r3 = Import-Packs -DataDir $dataDir -ImportsDir $modsDir -Silent
    Check 'run 3: 2 files uninstalled' ($r3.Uninstalled.Count -eq 2) ($r3.Uninstalled -join ',')
    Check 'run 3: world folder gone' (-not (Test-Path -LiteralPath (Join-Path $mojang 'minecraftWorlds\テストワールド'))) 'world still there'
    Check 'run 3: behavior pack gone' (-not (Test-Path -LiteralPath (Join-Path $mojang 'behavior_packs\FAKE-BEHAVIOR-PACK'))) 'bp still there'
    Check 'run 3: resource pack kept' (Test-Path -LiteralPath (Join-Path $mojang 'resource_packs\FAKE-RESOURCE-PACK\manifest.json')) 'rp vanished'
    Check 'run 3: addon sides kept' `
          ((Test-Path -LiteralPath (Join-Path $mojang 'resource_packs\FAKE-RESOURCE-PACK (2)\manifest.json')) -and `
           (Test-Path -LiteralPath (Join-Path $mojang 'behavior_packs\FAKE-BEHAVIOR-PACK (2)\manifest.json'))) 'addon sides vanished'
    Check 'run 3: state updated to 2 entries' `
          (@((Read-PackImportState (Get-PackImportStatePath $dataDir)).imports).Count -eq 2) 'state count wrong'

    # --- 4. two worlds with the same level name: second gets a (2) suffix ----
    New-FakeWorld (Join-Path $modsDir 'dup-a.mcworld') 'コリジョン'
    New-FakeWorld (Join-Path $modsDir 'dup-b.mcworld') 'コリジョン'
    $r4 = Import-Packs -DataDir $dataDir -ImportsDir $modsDir -Silent
    Check 'run 4: first same-named world imported plain' `
          (Test-Path -LiteralPath (Join-Path $mojang 'minecraftWorlds\コリジョン\level.dat')) 'first missing'
    Check 'run 4: second same-named world imported with (2)' `
          (Test-Path -LiteralPath (Join-Path $mojang 'minecraftWorlds\コリジョン (2)\level.dat')) 'no (2) folder'

    # --- 5. the delete guard refuses paths outside com.mojang ----------------
    $escaped = Remove-ImportedDir $mojang '..\..\something'
    Check 'run 5: outside path refused' ($escaped -ne $null) 'guard did not trip'
    Check 'run 5: nothing was deleted outside' (Test-Path -LiteralPath $root) 'root damaged'

    # --- 6. the CLI entry runs stand-alone and does not run on dot-source ----
    $cliData = Join-Path $root 'cli-data'
    & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $here 'pack-importer.ps1') -DataDir $cliData -ImportsDir $modsDir | Out-Null
    Check 'run 6: CLI -DataDir imports into that data dir' `
          (Test-Path -LiteralPath (Join-Path $cliData 'games\com.mojang\resource_packs\FAKE-RESOURCE-PACK\manifest.json')) 'cli import failed'
} finally {
    if (Test-Path $root) { Remove-Item $root -Recurse -Force }
}

Write-Host ''
Write-Host ("pack-importer selftest: {0} passed, {1} failed" -f $pass, $fail)
if ($fail -gt 0) { exit 1 }
exit 0
