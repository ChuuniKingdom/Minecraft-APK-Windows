# pack-import-onclick.ps1 - the entry point behind the double-click
# association (registered by register-pack-handler.ps1, HKCU only).
#
#   powershell ... -File pack-import-onclick.ps1 <clicked-file>
#
# What it does: copies the clicked .mcworld/.mcpack/.mcaddon into the mods
# folder of THIS install, runs the same import the launcher does, reports
# with a message box, and offers to start the game (like real Minecraft).
# No console window: the registry command starts this with -WindowStyle
# Hidden, so all output has to reach the user through the message box.

param(
    [Parameter(Mandatory = $true, Position = 0)] [string]$File,
    [switch]$NoLaunch
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $MyInvocation.MyCommand.Path

Add-Type -AssemblyName System.Windows.Forms

function Show-Note([string]$text, [string]$caption, [System.Windows.Forms.MessageBoxButtons]$buttons, [System.Windows.Forms.MessageBoxIcon]$icon) {
    try {
        return [System.Windows.Forms.MessageBox]::Show($text, $caption, $buttons, $icon,
            [System.Windows.Forms.MessageBoxDefaultButton]::Button1, [System.Windows.Forms.MessageBoxOptions]::DefaultDesktopOnly)
    } catch {
        return [System.Windows.Forms.MessageBox]::Show($text, $caption, $buttons, $icon)
    }
}

$caption = 'Minecraft-APK-Windows'

if (-not (Test-Path -LiteralPath $File)) {
    Show-Note ("ファイルが見つかりませんでした:" + [char]10 + $File) $caption 'OK' 'Error' | Out-Null
    exit 1
}

$importer = Join-Path $root 'pack-importer.ps1'
if (-not (Test-Path -LiteralPath $importer)) {
    Show-Note ("pack-importer.ps1 が見つかりません。zip をすべて解凍したフォルダから登録してください。") $caption 'OK' 'Error' | Out-Null
    exit 1
}
. $importer

$dataDir = Join-Path $root 'data'
$modsDir = Join-Path $root 'mods'

try {
    # park a copy in the mods folder so the launcher state and the folder
    # content stay consistent (re-clicking the same name just refreshes it)
    New-Item -ItemType Directory -Force $modsDir | Out-Null
    $dest = Join-Path $modsDir (Split-Path -Leaf $File)
    Copy-Item -LiteralPath $File -Destination $dest -Force

    $res = Import-Packs -DataDir $dataDir -ImportsDir $modsDir -Silent

    $lines = New-Object System.Collections.Generic.List[string]
    foreach ($n in $res.Imported) { $lines.Add("インストールしました: " + $n) }
    foreach ($n in $res.Updated) { $lines.Add("更新しました（上書き検知）: " + $n) }
    foreach ($n in $res.Kept) { $lines.Add("もう入っています（変更なし）: " + $n) }
    foreach ($n in $res.Failed) { $lines.Add("取り込みに失敗しました: " + $n) }
    if ($lines.Count -eq 0) { $lines.Add("取り込めるファイルが見つかりませんでした。") }

    $msg = ($lines -join [char]10)
    $ok = ($res.Failed.Count -eq 0)
    $buttons = if ($ok -and -not $NoLaunch) { [System.Windows.Forms.MessageBoxButtons]::YesNo } else { [System.Windows.Forms.MessageBoxButtons]::OK }
    $icon = if ($ok) { [System.Windows.Forms.MessageBoxIcon]::Information } else { [System.Windows.Forms.MessageBoxIcon]::Warning }

    $answer = Show-Note $msg $caption $buttons $icon
    if ($ok -and -not $NoLaunch -and $answer -eq [System.Windows.Forms.DialogResult]::Yes) {
        $bat = Join-Path $root 'Minecraft-Windows.bat'
        if (Test-Path -LiteralPath $bat) {
            Start-Process -FilePath $bat -WorkingDirectory $root
        } else {
            Show-Note ("Minecraft-Windows.bat が見つかりません。手動で起動してください。") $caption 'OK' 'Warning' | Out-Null
        }
    }
    exit 0
} catch {
    Show-Note ("取り込み中に問題が起きました:" + [char]10 + $_.Exception.Message) $caption 'OK' 'Error' | Out-Null
    exit 1
}
