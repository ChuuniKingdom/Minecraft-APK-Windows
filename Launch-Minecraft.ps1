# ============================================================
# Launch-Minecraft.ps1  (MCEngine custom launcher)
# One-click play: applies tuning if needed, starts BlueStacks,
# waits for Android, then launches Minecraft.
# ============================================================

$ErrorActionPreference = 'Continue'
$conf = 'C:\ProgramData\BlueStacks_nxt\bluestacks.conf'
$exe  = 'C:\Program Files\BlueStacks_nxt\HD-Player.exe'
$adb  = 'C:\Program Files\BlueStacks_nxt\HD-Adb.exe'
$port = '127.0.0.1:5555'
$pkg  = 'com.mojang.minecraftpe'

# --- 1) self-heal: apply tuning if the old slow settings are still there ---
if (Test-Path -LiteralPath $conf) {
    $untuned = Select-String -LiteralPath $conf -SimpleMatch 'bst.instance.Rvc64.max_fps="20"'
    $tuner   = Join-Path $PSScriptRoot 'MCEngine\Apply-Tuning.ps1'
    if ($untuned -and (Test-Path -LiteralPath $tuner)) {
        Write-Host 'Untuned settings detected: applying MCEngine tuning first ...'
        & $tuner
    }
}

# --- 2) start the player ---
if (-not (Get-Process -Name 'HD-Player' -ErrorAction SilentlyContinue)) {
    if (-not (Test-Path -LiteralPath $exe)) { Write-Host 'BlueStacks not found.'; exit 1 }
    Write-Host 'Starting BlueStacks ...'
    Start-Process -FilePath $exe
}

# --- 3) wait for Android to boot ---
if (-not (Test-Path -LiteralPath $adb)) {
    Write-Host 'HD-Adb.exe not found - start the game manually from BlueStacks.'
    exit 0
}
Write-Host 'Waiting for Android to boot ...'
& $adb connect $port | Out-Null
$ok = $false
$deadline = (Get-Date).AddSeconds(180)
while ((Get-Date) -lt $deadline) {
    $st = (& $adb -s $port get-state 2>$null) -join ''
    if ($st -match 'device') { $ok = $true; break }
    Start-Sleep -Seconds 3
}
if (-not $ok) {
    Write-Host 'Could not reach BlueStacks via ADB.'
    Write-Host '-> Run MCEngine\Apply-Tuning.ps1 (enables ADB), then restart BlueStacks.'
    exit 1
}

# --- 4) check the game is installed ---
$pkgs = (& $adb -s $port shell pm list packages $pkg) -join ''
if ($pkgs -notmatch [regex]::Escape($pkg)) {
    Write-Host 'Minecraft is not installed in BlueStacks yet.'
    Write-Host '-> Put your x86_64 apk into the "apks" folder, then run:'
    Write-Host '   MCEngine\Install-Game.ps1'
    exit 1
}

# --- 5) launch the game ---
Write-Host 'Launching Minecraft ...'
& $adb -s $port shell monkey -p $pkg -c android.intent.category.LAUNCHER 1 | Out-Null
Write-Host ''
Write-Host 'Tips: F11 = fullscreen, Ctrl+Shift+F8 = mouse lock, FPS shows top-right.'
exit 0
