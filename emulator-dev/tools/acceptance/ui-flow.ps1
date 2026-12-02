# ARGENT - drive the guest through a sequence of UI screens with real clicks.
#
# The acceptance runner sends exactly one synthetic click at a fixed point.
# To follow a menu path (main menu -> Get started -> Create New World ->
# game mode -> skin -> world) you need a *sequence* of clicks at known
# client coordinates, with a screenshot before and after each one so the
# next target can be read off the previous shot.
#
# Non-invasive: touches no product source, only observes and clicks the
# running client window.
#
# Usage:
#   powershell -File emulator-dev/tools/acceptance/ui-flow.ps1 -Label flow1 `
#              -Exe <exe> -WorkDir <game tree> -DataDir <data dir> `
#              -Steps "20:360,273;34:360,258;48:360,200" `
#              [-TimeoutSec 90] [-Method print]
#
# -Steps syntax: "<seconds>:<clientX>,<clientY>[:<vk>[,<vk>...]]" items
# separated by ";".  The seconds are measured from the client start.
# The coordinates are CLIENT coordinates - the same space as the PNGs this
# script writes (720x480), so a target can be read straight off a previous
# shot.  They are converted to window coordinates before the click.
#
# Output (next to this script):
#   acc-flow-<label>.log.txt     one line per step and per capture
#   acc-flow-<label>.step-<n>-<method>.png

param(
    [string]$Label = "flow",
    [string]$Exe = "",
    [string]$WorkDir = "",
    [string]$DataDir = "",
    [int]$TimeoutSec = 90,
    [int]$CaptureEverySec = 6,
    [string]$Steps = "",
    [string]$Method = "print"
)

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..\..\..")).Path
if (-not $Exe) {
    $candidates = @(Get-ChildItem -Path (Join-Path $repoRoot "emulator-dev") -Directory -Filter "build-stage*" -ErrorAction SilentlyContinue |
        ForEach-Object { Join-Path $_.FullName "client\mcpelauncher-client.exe" } |
        Where-Object { Test-Path $_ })
    if ($candidates.Count -eq 0) { Write-Host "ACC_FAILED no client executable found"; exit 3 }
    $Exe = ($candidates | Sort-Object { (Get-Item $_).LastWriteTime } -Descending | Select-Object -First 1)
}
if (-not (Test-Path $Exe)) { Write-Host "ACC_FAILED client executable not found: $Exe"; exit 3 }
if (-not $WorkDir) { $WorkDir = Join-Path $repoRoot "emulator-dev\android-root\game" }

$helper = Join-Path $PSScriptRoot "nimbus-capture.cs"
if (-not (Test-Path $helper)) { Write-Host "ACC_FAILED missing $helper"; exit 3 }
Add-Type -AssemblyName System.Drawing
try {
    Add-Type -Path $helper -ReferencedAssemblies "System.Drawing" -ErrorAction Stop
} catch {
    Write-Host "ACC_FAILED capture helper does not compile: $($_.Exception.Message)"
    exit 3
}

$log = Join-Path $PSScriptRoot "acc-flow-$Label.log.txt"
if (Test-Path $log) { Remove-Item $log -Force }
function Say([string]$m) {
    $line = "{0:HH:mm:ss} {1}" -f (Get-Date), $m
    Write-Host $line
    Add-Content -Path $log -Value $line -Encoding utf8
}

# --- parse the step list ---------------------------------------------------
$stepList = @()
foreach ($item in ($Steps -split ";")) {
    if (-not $item.Trim()) { continue }
    $parts = $item.Trim() -split ":"
    $t = [double]$parts[0]
    $xy = $parts[1] -split ","
    $x = [int]$xy[0]
    $y = [int]$xy[1]
    $keys = @()
    if ($parts.Count -ge 3 -and $parts[2].Trim()) {
        foreach ($k in ($parts[2] -split ",")) {
            if ($k.Trim()) { $keys += [int]$k.Trim() }
        }
    }
    $stepList += @{ t = $t; x = $x; y = $y; keys = [int[]]$keys }
}
if ($stepList.Count -eq 0) { Say "no steps given - observation only"; }

$env:PATH = "C:\msys64\clang64\bin;" + $env:PATH
$env:MCPELAUNCHER_CRASH_QUIET = "repairable"
$env:MCPELAUNCHER_CRASH_MAX = "100000"

$clientArgs = @("--data-dir", "`"$DataDir`"")
$p = Start-Process -FilePath $Exe -ArgumentList $clientArgs -WorkingDirectory $WorkDir `
    -RedirectStandardOutput (Join-Path $PSScriptRoot "acc-flow-$Label.out.txt") `
    -RedirectStandardError (Join-Path $PSScriptRoot "acc-flow-$Label.err.txt") -PassThru
$null = $p.Handle
$pid0 = $p.Id
Say "client started pid=$pid0 exe=$Exe"

$start = Get-Date
$shotIndex = 0
$lastCapture = -999
$hwnd = [IntPtr]::Zero
$stepIndex = 0

function Grab([string]$tag) {
    $script:shotIndex++
    $path = Join-Path $PSScriptRoot ("acc-flow-{0}.step-{1:d2}-{2}-{3}.png" -f $Label, $script:stepIndex, $script:shotIndex, $tag)
    $e = ""
    $m = [NimbusCapture]::Shot($script:hwnd, $path, $Method, [ref]$e)
    if ($e -ne "") { Say "capture failed: $e"; return $null }
    Say "capture $tag -> $(Split-Path -Leaf $path) $m"
    return $path
}

# Client coordinates (the space of the PNGs this script writes) -> the
# window-relative coordinates NimbusCapture::Input() expects (it adds the
# window origin itself).
function ToWindowCoords([IntPtr]$hwnd, [int]$cx, [int]$cy) {
    $wr = New-Object RECT
    $cr = New-Object RECT
    [void][NimbusCapture]::GetWindowRect($hwnd, [ref]$wr)
    [void][NimbusCapture]::GetClientRect($hwnd, [ref]$cr)
    $border = [int](($wr.Right - $wr.Left - ($cr.Right - $cr.Left)) / 2)
    $title = [int](($wr.Bottom - $wr.Top - ($cr.Bottom - $cr.Top)) - $border)
    return @{ x = $cx + $border; y = $cy + $title; border = $border; title = $title }
}

while (((Get-Date) - $start).TotalSeconds -lt $TimeoutSec) {
    Start-Sleep -Milliseconds 700
    if ($p.HasExited) { Say "client exited code=$($p.ExitCode)"; break }
    $elapsed = ((Get-Date) - $start).TotalSeconds

    if ($hwnd -eq [IntPtr]::Zero) {
        $hwnd = [NimbusCapture]::FindLargestByPid([uint32]$pid0)
        if ($hwnd -ne [IntPtr]::Zero) {
            Say "t=$([math]::Round($elapsed,1)) window: $([NimbusCapture]::Inventory([uint32]$pid0))"
        }
    }

    if ($hwnd -ne [IntPtr]::Zero) {
        if (($elapsed - $lastCapture) -ge $CaptureEverySec) {
            $lastCapture = $elapsed
            Grab "idle"
        }
        # steps whose time has come
        while ($stepIndex -lt $stepList.Count -and $elapsed -ge $stepList[$stepIndex].t) {
            $s = $stepList[$stepIndex]
            $stepIndex++
            Grab "before-click"
            [NimbusCapture]::Raise($hwnd)
            $keys = $s.keys
            $w = ToWindowCoords $hwnd $s.x $s.y
            $sent = [NimbusCapture]::Input($hwnd, "both", $w.x, $w.y, $keys)
            Say "t=$([math]::Round($elapsed,1)) click client($($s.x),$($s.y)) -> window($($w.x),$($w.y)) [border=$($w.border) title=$($w.title)] -> $sent"
            $lastCapture = -999
            Start-Sleep -Milliseconds 1500
            Grab "after-click"
        }
    }
}

if (-not $p.HasExited) { try { $p.Kill() } catch {} ; $p.WaitForExit() }
Say "done (timeout ${TimeoutSec}s, steps executed=$stepIndex/$($stepList.Count))"
Say "log: $log"
