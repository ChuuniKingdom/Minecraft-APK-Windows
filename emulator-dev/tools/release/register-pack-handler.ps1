# register-pack-handler.ps1 - user-level double-click association for
# .mcworld / .mctemplate / .mcpack / .mcaddon (issue #43).
#
#   powershell -File register-pack-handler.ps1 -Register     (default)
#   powershell -File register-pack-handler.ps1 -Unregister
#
# Writes HKCU\Software\Classes only: no admin rights, no other software
# touched.  The keys are marked with an identifying value so -Unregister
# removes exactly what we wrote.

param(
    [switch]$Unregister,
    [string]$InstallRoot = ''
)

$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
if (-not $InstallRoot) { $InstallRoot = $here }

$progId = 'MinecraftApkWindows.Pack'
$markerName = 'MinecraftApkWindows-Root'
$exts = @('.mcworld', '.mctemplate', '.mcpack', '.mcaddon')

function Get-ProgIdKey { return ('HKCU:\Software\Classes\' + $progId) }

function Register-PackHandler {
    $onclick = Join-Path $InstallRoot 'pack-import-onclick.ps1'
    if (-not (Test-Path -LiteralPath $onclick)) {
        throw ("pack-import-onclick.ps1 が見つかりません: " + $onclick)
    }
    $psExe = Join-Path $env:SystemRoot 'System32\WindowsPowerShell\v1.0\powershell.exe'
    $cmd = '"{0}" -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "{1}" "%1"' -f $psExe, $onclick

    New-Item -Path (Get-ProgIdKey) -Force | Out-Null
    Set-ItemProperty -Path (Get-ProgIdKey) -Name '(default)' -Value 'Minecraft-APK-Windows のワールド・アドオン'
    Set-ItemProperty -Path (Get-ProgIdKey) -Name $markerName -Value $InstallRoot
    New-Item -Path ((Get-ProgIdKey) + '\shell\open\command') -Force | Out-Null
    Set-ItemProperty -Path ((Get-ProgIdKey) + '\shell\open\command') -Name '(default)' -Value $cmd
    New-Item -Path ((Get-ProgIdKey) + '\DefaultIcon') -Force | Out-Null
    Set-ItemProperty -Path ((Get-ProgIdKey) + '\DefaultIcon') -Name '(default)' -Value '%SystemRoot%\System32\imageres.dll,-2'

    foreach ($ext in $exts) {
        $key = 'HKCU:\Software\Classes\' + $ext
        New-Item -Path $key -Force | Out-Null
        Set-ItemProperty -Path $key -Name '(default)' -Value $progId
        Set-ItemProperty -Path $key -Name $markerName -Value $InstallRoot
    }
    Write-Host 'ダブルクリックの関連付けを登録しました:' -ForegroundColor Green
    Write-Host ('  ' + ($exts -join '  '))
    Write-Host ('対象のフォルダ: ' + $InstallRoot)
    Write-Host 'これ以降、これらのファイルをダブルクリックすると mods フォルダに取り込まれます。'
    Write-Host '（エクスプローラーに反映されるまで数秒かかることがあります）'
}

function Unregister-PackHandler {
    $removed = 0
    # remove the extension key only when it still carries our marker and
    # holds nothing besides our own (default) + marker values
    foreach ($ext in $exts) {
        $key = 'HKCU:\Software\Classes\' + $ext
        if (Test-Path $key) {
            $item = Get-Item -Path $key -ErrorAction SilentlyContinue
            if ($item -and $item.GetValue($markerName) -ne $null) {
                $own = @($item.GetValueNames() | Where-Object { $_ -eq '' -or $_ -eq $markerName })
                if ($own.Count -eq @($item.GetValueNames()).Count) {
                    Remove-Item -Path $key -Recurse -Force
                } else {
                    # someone else added values too: only clear ours
                    Set-Item -Path $key -Value $null
                    Remove-ItemProperty -Path $key -Name $markerName -ErrorAction SilentlyContinue
                }
                $removed++
            }
        }
    }
    if (Test-Path (Get-ProgIdKey)) {
        $props = Get-ItemProperty -Path (Get-ProgIdKey) -ErrorAction SilentlyContinue
        if ($props -and $props.$markerName -ne $null) {
            Remove-Item -Path (Get-ProgIdKey) -Recurse -Force
            $removed++
        }
    }
    Write-Host ("ダブルクリックの関連付けを解除しました（削除したキー: {0}）" -f $removed) -ForegroundColor Green
    Write-Host '（エクスプローラーに反映されるまで数秒かかることがあります）'
}

if ($Unregister) { Unregister-PackHandler } else { Register-PackHandler }
