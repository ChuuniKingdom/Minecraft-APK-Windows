# updater-selftest.ps1 - offline tests for updater.ps1 (issue #44)
#   run: powershell -NoProfile -ExecutionPolicy Bypass -File updater-selftest.ps1
# No network: GitHub responses are canned JSON, downloads go through file:// URIs.

param()

$ErrorActionPreference = 'Stop'
$lib = Join-Path $PSScriptRoot 'updater.ps1'
if (-not (Test-Path $lib)) { throw "updater.ps1 not found next to this test" }
. $lib

$scratch = Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'argent-workspace\updater-selftest'
if (Test-Path $scratch) { Remove-Item $scratch -Recurse -Force }
New-Item -ItemType Directory -Force $scratch | Out-Null

$script:pass = 0
$script:fail = 0
function Check([string]$Name, [bool]$Cond) {
    if ($Cond) {
        $script:pass++
        Write-Host ("  PASS  " + $Name) -ForegroundColor Green
    } else {
        $script:fail++
        Write-Host ("  FAIL  " + $Name) -ForegroundColor Red
    }
}

# ---- fake install roots / release zips --------------------------------------

function New-FakeRoot([string]$Tag) {
    $root = Join-Path $scratch ("root-" + $Tag)
    New-Item -ItemType Directory -Force $root | Out-Null
    # launcher files (old version)
    Set-Content -Encoding ascii (Join-Path $root 'mcpelauncher-client.exe') 'OLD-EXE'
    Set-Content -Encoding ascii (Join-Path $root 'bridge.so') 'OLD-BRIDGE'
    Set-Content -Encoding ascii (Join-Path $root 'bridge-libc.so') 'OLD-BRIDGE-LIBC'
    Set-Content -Encoding ascii (Join-Path $root 'launch.ps1') '# old launch'
    Set-Content -Encoding ascii (Join-Path $root 'Minecraft-Windows.bat') 'old bat'
    Set-Content -Encoding ascii (Join-Path $root 'updater.ps1') '# old updater'
    Set-Content -Encoding ascii (Join-Path $root 'release-version.txt') '1.0.5'
    # user data the update must keep
    $w = Join-Path $root 'data\games\com.mojang\minecraftWorlds\テストワールド'
    New-Item -ItemType Directory -Force $w | Out-Null
    Set-Content -Encoding ascii (Join-Path $w 'level.dat') 'WORLD'
    New-Item -ItemType Directory -Force (Join-Path $root 'apk') | Out-Null
    Set-Content -Encoding ascii (Join-Path $root 'apk\user.apk') 'USER-APK'
    New-Item -ItemType Directory -Force (Join-Path $root 'mods') | Out-Null
    Set-Content -Encoding ascii (Join-Path $root 'mods\my-pack.mcpack') 'PACK'
    Set-Content -Encoding ascii (Join-Path $root 'mods\pack-imports.json') '[{"name":"my-pack.mcpack"}]'
    New-Item -ItemType Directory -Force (Join-Path $root 'backup') | Out-Null
    Set-Content -Encoding ascii (Join-Path $root 'backup\worlds-backup.txt') 'B'
    return $root
}

function New-FakeReleaseZip([string]$Name) {
    $stage = Join-Path $scratch ("stage-" + $Name)
    if (Test-Path $stage) { Remove-Item $stage -Recurse -Force }
    New-Item -ItemType Directory -Force $stage | Out-Null
    Set-Content -Encoding ascii (Join-Path $stage 'mcpelauncher-client.exe') 'NEW-EXE'
    Set-Content -Encoding ascii (Join-Path $stage 'bridge.so') 'NEW-BRIDGE'
    Set-Content -Encoding ascii (Join-Path $stage 'bridge-libc.so') 'NEW-BRIDGE-LIBC'
    Set-Content -Encoding ascii (Join-Path $stage 'launch.ps1') '# new launch'
    Set-Content -Encoding ascii (Join-Path $stage 'Minecraft-Windows.bat') 'new bat'
    Set-Content -Encoding ascii (Join-Path $stage 'updater.ps1') '# new updater'
    New-Item -ItemType Directory -Force (Join-Path $stage 'apk') | Out-Null
    Set-Content -Encoding utf8 (Join-Path $stage 'apk\README-ここにAPKを入れてください.txt') 'placeholder'
    New-Item -ItemType Directory -Force (Join-Path $stage 'mods') | Out-Null
    Set-Content -Encoding utf8 (Join-Path $stage 'mods\README-このフォルダについて.txt') 'placeholder'
    Set-Content -Encoding utf8 (Join-Path $stage 'リリースノート.txt') 'v1.0.9'
    $zip = Join-Path $scratch ($Name + '.zip')
    if (Test-Path $zip) { Remove-Item $zip -Force }
    Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip
    Remove-Item $stage -Recurse -Force
    return $zip
}

function Get-FileText([string]$Path) {
    if (Test-Path -LiteralPath $Path) { return [IO.File]::ReadAllText($Path).Trim() }
    return '<missing>'
}

# ---- 1. version comparison --------------------------------------------------

Write-Host '[1] Test-IsNewerVersion'
Check 'v1.0.6 > 1.0.5'        (Test-IsNewerVersion 'v1.0.6' '1.0.5')
Check '1.0.10 > 1.0.9'        (Test-IsNewerVersion '1.0.10' '1.0.9')
Check '0.2.0 not > 1.0.5'     (-not (Test-IsNewerVersion '0.2.0' '1.0.5'))
Check 'v1.0.5 not > 1.0.5'    (-not (Test-IsNewerVersion 'v1.0.5' '1.0.5'))
Check '1.0.4 not > v1.0.6'    (-not (Test-IsNewerVersion '1.0.4' 'v1.0.6'))
Check 'garbage not > 1.0.5'   (-not (Test-IsNewerVersion 'garbage' '1.0.5'))
$t = Get-UpdateVersionTriple 'v1.2.3'
Check 'triple(v1.2.3) = 1,2,3' ($t -and $t[0] -eq 1 -and $t[1] -eq 2 -and $t[2] -eq 3)

# ---- 2. installed version ---------------------------------------------------

Write-Host '[2] Get-InstalledReleaseVersion'
$r2 = New-FakeRoot 'ver'
Check 'no file -> baseline 1.0.6' ((Get-InstalledReleaseVersion (Join-Path $scratch 'root-empty-does-not-exist')) -eq '1.0.6')
Remove-Item (Join-Path $r2 'release-version.txt') -Force
Check 'no file in root -> baseline' ((Get-InstalledReleaseVersion $r2) -eq '1.0.6')
Set-Content -Encoding ascii (Join-Path $r2 'release-version.txt') "1.0.5`r`n"
Check 'file -> 1.0.5'          ((Get-InstalledReleaseVersion $r2) -eq '1.0.5')

# ---- 3. GitHub response parsing ----------------------------------------------

Write-Host '[3] Get-LatestRelease (canned JSON)'
$r3 = New-FakeRoot 'json'
$zipA = New-FakeReleaseZip 'canary-a'
$json3 = @{
    tag_name = 'v1.0.9'
    name     = 'v1.0.9'
    assets   = @(@{ name = 'minecraft-apk-windows-v1.0.9.zip'; browser_download_url = ([Uri]$zipA).AbsoluteUri })
} | ConvertTo-Json -Depth 4
$rel3 = Get-LatestRelease -ResponseJson $json3
Check 'tag parsed'               ($rel3 -and $rel3.TagName -eq 'v1.0.9')
Check 'zip url picked'           ($rel3 -and $rel3.ZipUrl -eq ([Uri]$zipA).AbsoluteUri)
$jsonNoZip = @{ tag_name = 'v1.0.9'; assets = @(@{ name = 'only.txt'; browser_download_url = 'https://x/only.txt' }) } | ConvertTo-Json -Depth 4
Check 'no zip asset -> null'     ($null -eq (Get-LatestRelease -ResponseJson $jsonNoZip))
Check 'malformed -> null'        ($null -eq (Get-LatestRelease -ResponseJson '{ not json'))
Check 'no tag -> null'           ($null -eq (Get-LatestRelease -ResponseJson '{"assets":[]}'))

# list response (GET /releases shape): newest stable wins; prerelease/draft skipped
$listJson = @(
    @{ tag_name = 'v1.0.7'; name = 'v1.0.7'; prerelease = $false; draft = $false;
       assets = @(@{ name = 'minecraft-apk-windows-v1.0.7.zip'; browser_download_url = ([Uri]$zipA).AbsoluteUri }) },
    @{ tag_name = 'v1.0.8'; name = 'v1.0.8'; prerelease = $true; draft = $false;
       assets = @(@{ name = 'minecraft-apk-windows-v1.0.8.zip'; browser_download_url = 'https://x/v108.zip' }) },
    @{ tag_name = 'v1.0.6'; name = 'v1.0.6'; prerelease = $false; draft = $false;
       assets = @(@{ name = 'minecraft-apk-windows-v1.0.6.zip'; browser_download_url = 'https://x/v106.zip' }) }
) | ConvertTo-Json -Depth 5
$relList = Get-LatestRelease -ResponseJson $listJson
Check 'list: newest stable picked'  ($relList -and $relList.TagName -eq 'v1.0.7')
Check 'list: picked zip url'        ($relList -and $relList.ZipUrl -eq ([Uri]$zipA).AbsoluteUri)
$listOnlyPre = @( @{ tag_name = 'v1.1.0'; prerelease = $true; draft = $false;
                    assets = @(@{ name = 'z.zip'; browser_download_url = 'https://x/z.zip' }) } ) | ConvertTo-Json -Depth 5
Check 'list: only prerelease -> null' ($null -eq (Get-LatestRelease -ResponseJson $listOnlyPre))
$listOnlyDraft = @( @{ tag_name = 'v1.1.0'; prerelease = $false; draft = $true;
                      assets = @(@{ name = 'z.zip'; browser_download_url = 'https://x/z.zip' }) } ) | ConvertTo-Json -Depth 5
Check 'list: only draft -> null'      ($null -eq (Get-LatestRelease -ResponseJson $listOnlyDraft))
Check 'list: empty -> null'           ($null -eq (Get-LatestRelease -ResponseJson '[]'))

# ---- 4. Invoke-ReleaseUpdate with a local zip ---------------------------------

Write-Host '[4] Invoke-ReleaseUpdate (local zip)'
$r4 = New-FakeRoot 'apply'
$zip4 = New-FakeReleaseZip 'apply'
$res4 = Invoke-ReleaseUpdate -Root $r4 -NewVersion 'v1.0.9' -ZipPath $zip4
Check 'Updated = true'                    ($res4.Updated)
Check 'exe replaced'                      ((Get-FileText (Join-Path $r4 'mcpelauncher-client.exe')) -eq 'NEW-EXE')
Check 'bridge.so replaced'                ((Get-FileText (Join-Path $r4 'bridge.so')) -eq 'NEW-BRIDGE')
Check 'launch.ps1 replaced'               ((Get-FileText (Join-Path $r4 'launch.ps1')) -eq '# new launch')
Check 'version file -> v1.0.9'            ((Get-FileText (Join-Path $r4 'release-version.txt')) -eq 'v1.0.9')
Check 'apk\user.apk kept'                 ((Get-FileText (Join-Path $r4 'apk\user.apk')) -eq 'USER-APK')
Check 'world level.dat kept'              ((Get-FileText (Join-Path $r4 'data\games\com.mojang\minecraftWorlds\テストワールド\level.dat')) -eq 'WORLD')
Check 'mods\my-pack.mcpack kept'          ((Get-FileText (Join-Path $r4 'mods\my-pack.mcpack')) -eq 'PACK')
Check 'mods\pack-imports.json kept'       ((Get-FileText (Join-Path $r4 'mods\pack-imports.json')) -eq '[{"name":"my-pack.mcpack"}]')
Check 'backup\worlds-backup.txt kept'     ((Get-FileText (Join-Path $r4 'backup\worlds-backup.txt')) -eq 'B')
Check 'backup\prev-release has old exe'   ((Get-FileText (Join-Path $r4 'backup\prev-release\mcpelauncher-client.exe')) -eq 'OLD-EXE')
Check 'backup\prev-release has old ver'   ((Get-FileText (Join-Path $r4 'backup\prev-release\release-version.txt')) -eq '1.0.5')
Check 'invalid zip rejected'              (-not (Invoke-ReleaseUpdate -Root $r4 -NewVersion 'v1.0.9' -ZipPath (Join-Path $scratch 'root-apply\mods\my-pack.mcpack')).Updated)
Remove-Item (Join-Path $r4 '.update-tmp') -Recurse -Force -ErrorAction SilentlyContinue   # ZipPath flow keeps tmp by design

# ---- 5. rollback ---------------------------------------------------------------

Write-Host '[5] Invoke-ReleaseRollback'
Check 'rollback succeeds'               (Invoke-ReleaseRollback -Root $r4)
Check 'exe restored to OLD-EXE'         ((Get-FileText (Join-Path $r4 'mcpelauncher-client.exe')) -eq 'OLD-EXE')
Check 'launch.ps1 restored'             ((Get-FileText (Join-Path $r4 'launch.ps1')) -eq '# old launch')
Check 'version restored to 1.0.5'       ((Get-FileText (Join-Path $r4 'release-version.txt')) -eq '1.0.5')
Check 'user apk still kept'             ((Get-FileText (Join-Path $r4 'apk\user.apk')) -eq 'USER-APK')

# ---- 6. Update-CheckAndPrompt end-to-end (canned net + scripted answer) ---------

Write-Host '[6] Update-CheckAndPrompt'
$zip6 = New-FakeReleaseZip 'prompt'
$json6 = @{
    tag_name = 'v1.0.9'
    name     = 'v1.0.9 test release'
    assets   = @(@{ name = 'minecraft-apk-windows-v1.0.9.zip'; browser_download_url = ([Uri]$zip6).AbsoluteUri })
} | ConvertTo-Json -Depth 4

$r6 = New-FakeRoot 'yes'
$upd6 = Update-CheckAndPrompt -Root $r6 -ResponseJson $json6 -AnswerOverride 'はい'
Check 'yes: Updated = true'             ($upd6.Updated)
Check 'yes: exe is now NEW-EXE'         ((Get-FileText (Join-Path $r6 'mcpelauncher-client.exe')) -eq 'NEW-EXE')
Check 'yes: data kept'                  ((Get-FileText (Join-Path $r6 'data\games\com.mojang\minecraftWorlds\テストワールド\level.dat')) -eq 'WORLD')
Check 'yes: .update-tmp cleaned'        (-not (Test-Path (Join-Path $r6 '.update-tmp')))

$r6b = New-FakeRoot 'no'
$upd6b = Update-CheckAndPrompt -Root $r6b -ResponseJson $json6 -AnswerOverride 'いいえ'
Check 'no: Updated = false'             (-not $upd6b.Updated)
Check 'no: exe unchanged'               ((Get-FileText (Join-Path $r6b 'mcpelauncher-client.exe')) -eq 'OLD-EXE')

$r6c = New-FakeRoot 'same'
Set-Content -Encoding ascii (Join-Path $r6c 'release-version.txt') 'v1.0.9'
$upd6c = Update-CheckAndPrompt -Root $r6c -ResponseJson $json6 -AnswerOverride 'はい'
Check 'same version: no update'         ($upd6c.Checked -and -not $upd6c.Updated)

$upd6d = Update-CheckAndPrompt -Root (New-FakeRoot 'badnet') -ResponseJson '{"broken'
Check 'failed query: silent skip'       (-not $upd6d.Checked -and -not $upd6d.Updated)

# ---- summary ---------------------------------------------------------------------

Write-Host ''
Write-Host ("updater-selftest: {0} PASS / {1} FAIL" -f $script:pass, $script:fail) -ForegroundColor $(if ($script:fail -eq 0) { 'Green' } else { 'Red' })
if ($script:fail -gt 0) { exit 1 }
exit 0
