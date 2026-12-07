# pack-importer-selftest.ps1 - checks Import-Packs without a real game
#
#   powershell -NoProfile -ExecutionPolicy Bypass -File pack-importer-selftest.ps1
#
# Builds tiny fake packs in %TEMP% (they are just zips, like the real ones),
# imports them, and verifies the three rules from issue #43:
#   1. a new file is imported once
#   2. the same file next time changes nothing
#   3. a removed file is uninstalled
# plus the issue #45 rules:
#   4. an overwritten file (same name, different content) is updated
#   5. uninstall survives a lost state file (marker sweep)
#   6. a lost state file is rebuilt from markers without duplicates
#   7. a manual copy of the same pack is superseded on import
#   8. pre-hash (v1.0.5/6) state entries are migrated
# and name-collision handling / the outside-com.mojang delete guard.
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

    $statePath = Get-PackImportStatePath $dataDir

    # --- 7. overwriting a file (same name, new content) updates the install --
    # world whose levelname CHANGES (old folder must vanish, new one appears)
    New-FakeWorld (Join-Path $modsDir 'ow.mcworld') '上書きワールド'
    # pack whose version CHANGES but uuid stays (one folder, no (2))
    $owManifest1 = '{"format_version":2,"header":{"name":"FAKE-OW-PACK","uuid":"99999999-9999-9999-9999-999999999999","version":[1,0,0]},"modules":[{"type":"resources","uuid":"88888888-8888-8888-8888-888888888888","version":[1,0,0]}]}'
    $owManifest2 = '{"format_version":2,"header":{"name":"FAKE-OW-PACK","uuid":"99999999-9999-9999-9999-999999999999","version":[2,0,0]},"modules":[{"type":"resources","uuid":"88888888-8888-8888-8888-888888888888","version":[2,0,0]}]}'
    New-FakePack (Join-Path $modsDir 'ow-pack.mcpack') @{ 'OWP' = @('manifest.json', $owManifest1) }
    $r7a = Import-Packs -DataDir $dataDir -ImportsDir $modsDir -Silent
    Check 'run 7a: 2 files imported' ($r7a.Imported.Count -eq 2) ($r7a.Imported -join ',')
    Check 'run 7a: world folder exists' (Test-Path -LiteralPath (Join-Path $mojang 'minecraftWorlds\上書きワールド\level.dat')) 'world missing'
    Check 'run 7a: markers written' `
          ((Test-Path -LiteralPath (Get-ImportMarkerPath (Join-Path $mojang 'minecraftWorlds\上書きワールド'))) -and `
           (Test-Path -LiteralPath (Get-ImportMarkerPath (Join-Path $mojang 'resource_packs\FAKE-OW-PACK')))) 'marker missing'
    # now overwrite both sources with different content (levelname differs -> hash differs)
    New-FakeWorld (Join-Path $modsDir 'ow.mcworld') '上書きワールド改'
    New-FakePack (Join-Path $modsDir 'ow-pack.mcpack') @{ 'OWP' = @('manifest.json', $owManifest2) }
    $r7b = Import-Packs -DataDir $dataDir -ImportsDir $modsDir -Silent
    Check 'run 7b: 2 files updated' ($r7b.Updated.Count -eq 2) ($r7b.Updated -join ',')
    Check 'run 7b: nothing re-imported as new' ($r7b.Imported.Count -eq 0) ($r7b.Imported -join ',')
    Check 'run 7b: nothing failed' ($r7b.Failed.Count -eq 0) ($r7b.Failed -join ',')
    Check 'run 7b: OLD world folder gone (name changed)' `
          (-not (Test-Path -LiteralPath (Join-Path $mojang 'minecraftWorlds\上書きワールド'))) 'old world still there'
    Check 'run 7b: NEW world folder present' `
          (Test-Path -LiteralPath (Join-Path $mojang 'minecraftWorlds\上書きワールド改\level.dat')) 'new world missing'
    Check 'run 7b: pack updated in place (no (2) copy)' `
          ((Test-Path -LiteralPath (Join-Path $mojang 'resource_packs\FAKE-OW-PACK\manifest.json')) -and `
           (-not (Test-Path -LiteralPath (Join-Path $mojang 'resource_packs\FAKE-OW-PACK (2)')))) 'pack duplicated'
    Check 'run 7b: pack manifest really is version 2' `
          ((Get-Content -LiteralPath (Join-Path $mojang 'resource_packs\FAKE-OW-PACK\manifest.json') -Raw).Contains('"version":[2,0,0]')) 'version not bumped'
    Check 'run 7b: state hash tracks the new content' `
          ((@((Read-PackImportState $statePath).imports) | Where-Object { $_.file -eq 'ow.mcworld' }).hash -eq (Get-SourceFileHash (Join-Path $modsDir 'ow.mcworld'))) 'hash stale'

    # --- 8. uninstall survives a LOST state file (marker sweep, issue #45) ---
    New-FakeWorld (Join-Path $modsDir 'sweep.mcworld') '掃引ワールド'
    $sweepManifest = '{"format_version":2,"header":{"name":"FAKE-SWEEP-PACK","uuid":"cccccccc-cccc-cccc-cccc-cccccccccccc","version":[1,0,0]},"modules":[{"type":"resources","uuid":"cccccccc-dddd-cccc-cccc-cccccccccccc","version":[1,0,0]}]}'
    New-FakePack (Join-Path $modsDir 'sweep.mcpack') @{ 'SWP' = @('manifest.json', $sweepManifest) }
    $null = Import-Packs -DataDir $dataDir -ImportsDir $modsDir -Silent
    Remove-Item -LiteralPath $statePath -Force          # simulate lost / reset state
    Remove-Item -LiteralPath (Join-Path $modsDir 'sweep.mcworld') -Force
    Remove-Item -LiteralPath (Join-Path $modsDir 'sweep.mcpack') -Force
    $r8 = Import-Packs -DataDir $dataDir -ImportsDir $modsDir -Silent
    Check 'run 8: 2 files uninstalled via markers (state was lost)' ($r8.Uninstalled.Count -eq 2) ($r8.Uninstalled -join ',')
    Check 'run 8: swept world folder gone' (-not (Test-Path -LiteralPath (Join-Path $mojang 'minecraftWorlds\掃引ワールド'))) 'world left behind'
    Check 'run 8: swept pack folder gone' (-not (Test-Path -LiteralPath (Join-Path $mojang 'resource_packs\FAKE-SWEEP-PACK'))) 'pack left behind'
    Check 'run 8: surviving file kept (no re-import)' ($r8.Imported.Count -eq 0) ($r8.Imported -join ',')

    # --- 9. lost state + file still present -> rebuilt, no duplicates --------
    New-FakeWorld (Join-Path $modsDir 'heal.mcworld') '自己修復'
    $null = Import-Packs -DataDir $dataDir -ImportsDir $modsDir -Silent
    Remove-Item -LiteralPath $statePath -Force          # lose the state again
    $r9 = Import-Packs -DataDir $dataDir -ImportsDir $modsDir -Silent
    Check 'run 9: file adopted as kept (rebuilt from markers)' `
          ($r9.Kept -contains 'heal.mcworld') ($r9.Kept -join ',')
    Check 'run 9: nothing duplicated' `
          (-not (Test-Path -LiteralPath (Join-Path $mojang 'minecraftWorlds\自己修復 (2)'))) '(2) folder appeared'
    Check 'run 9: world folder still there' `
          (Test-Path -LiteralPath (Join-Path $mojang 'minecraftWorlds\自己修復\level.dat')) 'world missing'
    Check 'run 9: state file re-created' (Test-Path -LiteralPath $statePath) 'no state file'
    Check 'run 9: rebuilt entry carries the hash' `
          ((@((Read-PackImportState $statePath).imports) | Where-Object { $_.file -eq 'heal.mcworld' }).hash -eq (Get-SourceFileHash (Join-Path $modsDir 'heal.mcworld'))) 'no hash'

    # --- 10. a manual copy of the same pack is superseded on import ----------
    $dupManifest = '{"format_version":2,"header":{"name":"FAKE-DEDUPE-PACK","uuid":"ddddeeee-1111-2222-3333-444455556666","version":[1,0,0]},"modules":[{"type":"resources","uuid":"ddddeeee-1111-2222-3333-444455557777","version":[1,0,0]}]}'
    $manual = Join-Path $mojang 'resource_packs\MANUAL-COPY'
    New-Item -ItemType Directory -Force $manual | Out-Null
    New-JsonFile (Join-Path $manual 'manifest.json') $dupManifest   # same uuid, no marker
    New-FakePack (Join-Path $modsDir 'dedupe.mcpack') @{ 'DDP' = @('manifest.json', $dupManifest) }
    $null = Import-Packs -DataDir $dataDir -ImportsDir $modsDir -Silent
    Check 'run 10: manual copy removed on import' `
          (-not (Test-Path -LiteralPath $manual)) 'manual copy left behind'
    Check 'run 10: imported copy in place (single copy)' `
          (Test-Path -LiteralPath (Join-Path $mojang 'resource_packs\FAKE-DEDUPE-PACK\manifest.json')) 'import missing'

    # --- 11. pre-hash (v1.0.5/6) state entries are migrated ------------------
    New-FakeWorld (Join-Path $modsDir 'leg.mcworld') 'レガシー'
    $null = Import-Packs -DataDir $dataDir -ImportsDir $modsDir -Silent
    $st = Read-PackImportState $statePath
    $legacyImports = @()
    foreach ($e in @($st.imports)) {
        $legacyImports += [pscustomobject]@{ file = [string]$e.file; installed = @($e.installed); time = '2026-12-07T00:00:00' }
    }
    [IO.File]::WriteAllText($statePath, (@{ version = 1; imports = $legacyImports } | ConvertTo-Json -Depth 4), (New-Object System.Text.UTF8Encoding($false)))
    Remove-Item -LiteralPath (Get-ImportMarkerPath (Join-Path $mojang 'minecraftWorlds\レガシー')) -Force  # v1.0.5/6 had no markers
    $r11 = Import-Packs -DataDir $dataDir -ImportsDir $modsDir -Silent
    Check 'run 11: legacy entry kept (no re-import)' ($r11.Kept -contains 'leg.mcworld') ($r11.Kept -join ',')
    Check 'run 11: nothing failed' ($r11.Failed.Count -eq 0) ($r11.Failed -join ',')
    Check 'run 11: marker back-filled into the old install' `
          (Test-Path -LiteralPath (Get-ImportMarkerPath (Join-Path $mojang 'minecraftWorlds\レガシー'))) 'no marker'
    Check 'run 11: state migrated to v2 with hash' `
          (((Read-PackImportState $statePath).version -eq 2) -and `
           ((@((Read-PackImportState $statePath).imports) | Where-Object { $_.file -eq 'leg.mcworld' }).hash -eq (Get-SourceFileHash (Join-Path $modsDir 'leg.mcworld')))) 'migration incomplete'
} finally {
    if (Test-Path $root) { Remove-Item $root -Recurse -Force }
}

Write-Host ''
Write-Host ("pack-importer selftest: {0} passed, {1} failed" -f $pass, $fail)
if ($fail -gt 0) { exit 1 }
exit 0
