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
# shot.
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
    [string]$Method = "print",
    [string]$ExtraArg = "",
    [switch]$PinWindow = $false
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

# --- click helper ------------------------------------------------------------
# The port's window is GLFW: its mouse-button callback reads the REAL cursor
# position via glfwGetCursorPos and ignores the lParam of the posted message.
# A posted WM_LBUTTONDOWN therefore clicks wherever the physical pointer
# happens to sit.  The pointer has to be moved to the target first - and the
# conversion must go through ClientToScreen(0,0), because the window rect
# includes the title bar and the border while the PNGs this script writes are
# CLIENT relative.  Getting that conversion wrong shifts every click by the
# title-bar height (~31 px) and the border (~8 px), which silently hits the
# wrong widget (a skin tile instead of the "Next" button, for example).
if (-not ("FlowInput" -as [type])) {
    Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class FlowInput {
    [DllImport("user32.dll")] static extern bool PostMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
    [DllImport("user32.dll")] static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] static extern bool GetCursorPos(out POINT p);
    [DllImport("user32.dll")] static extern void mouse_event(uint f, int dx, int dy, uint d, IntPtr e);
    [DllImport("user32.dll")] static extern bool ClientToScreen(IntPtr h, ref POINT p);
    [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] static extern bool GetClientRect(IntPtr h, out RECT r);
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    const uint WM_KEYDOWN = 0x0100, WM_KEYUP = 0x0101, WM_CHAR = 0x0102,
               WM_MOUSEMOVE = 0x0200, WM_LBUTTONDOWN = 0x0201, WM_LBUTTONUP = 0x0202;
    const uint MOUSEEVENTF_LEFTDOWN = 0x0002, MOUSEEVENTF_LEFTUP = 0x0004;
    const uint MOUSEEVENTF_ABSOLUTE = 0x8000;
    static IntPtr Lp(int x, int y) { return (IntPtr)((y << 16) | (x & 0xFFFF)); }

    // Client-space geometry of the window, for logging and for verifying that
    // the client origin is where it should be.
    public static string Geometry(IntPtr h) {
        RECT w, c; POINT o; o.X = 0; o.Y = 0;
        GetWindowRect(h, out w); GetClientRect(h, out c); ClientToScreen(h, ref o);
        return "win=" + (w.Right - w.Left) + "x" + (w.Bottom - w.Top) +
               " at=" + w.Left + "," + w.Top +
               " client=" + (c.Right - c.Left) + "x" + (c.Bottom - c.Top) +
               " origin=" + o.X + "," + o.Y;
    }

    // Click at CLIENT coordinates (the space of the PNGs).
    public static string Click(IntPtr h, int cx, int cy) {
        POINT o; o.X = 0; o.Y = 0;
        if (!ClientToScreen(h, ref o)) return "ClientToScreen failed";
        POINT saved;
        GetCursorPos(out saved);
        int sx = o.X + cx, sy = o.Y + cy;
        SetCursorPos(sx, sy);
        System.Threading.Thread.Sleep(120);
        mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, IntPtr.Zero);
        System.Threading.Thread.Sleep(60);
        mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, IntPtr.Zero);
        System.Threading.Thread.Sleep(120);
        SetCursorPos(saved.X, saved.Y);
        // Keep the posted messages too: they drive the raw Win32 path some
        // builds use for the cursor position callback.
        PostMessage(h, WM_MOUSEMOVE, IntPtr.Zero, Lp(cx, cy));
        PostMessage(h, WM_LBUTTONDOWN, (IntPtr)1, Lp(cx, cy));
        PostMessage(h, WM_LBUTTONUP, IntPtr.Zero, Lp(cx, cy));
        return "screen(" + sx + "," + sy + ") client(" + cx + "," + cy + ")";
    }

    // Move the pointer without clicking (the guest highlights the hovered
    // widget, which is how a target can be verified before committing).
    public static string Hover(IntPtr h, int cx, int cy) {
        POINT o; o.X = 0; o.Y = 0;
        if (!ClientToScreen(h, ref o)) return "ClientToScreen failed";
        POINT saved;
        GetCursorPos(out saved);
        SetCursorPos(o.X + cx, o.Y + cy);
        System.Threading.Thread.Sleep(120);
        SetCursorPos(saved.X, saved.Y);
        PostMessage(h, WM_MOUSEMOVE, IntPtr.Zero, Lp(cx, cy));
        return "client(" + cx + "," + cy + ")";
    }

    public static void Key(IntPtr h, int vk, int ms) {
        PostMessage(h, WM_KEYDOWN, (IntPtr)vk, IntPtr.Zero);
        PostMessage(h, WM_CHAR, (IntPtr)vk, IntPtr.Zero);
        System.Threading.Thread.Sleep(ms);
        PostMessage(h, WM_KEYUP, (IntPtr)vk, IntPtr.Zero);
    }
}
"@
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
# Low CPU: the port's guest select spin burns several cores unless POLL_REAL is set.
$env:MCPELAUNCHER_POLL_REAL = "3"
$env:MCPELAUNCHER_CRASH_QUIET = "repairable"
$env:MCPELAUNCHER_CRASH_MAX = "100000"

$clientArgs = @("--data-dir", "`"$DataDir`"")
if ($ExtraArg) { $clientArgs += $ExtraArg }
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

while (((Get-Date) - $start).TotalSeconds -lt $TimeoutSec) {
    Start-Sleep -Milliseconds 700
    if ($p.HasExited) { Say "client exited code=$($p.ExitCode)"; break }
    $elapsed = ((Get-Date) - $start).TotalSeconds

    # Re-find the window every iteration: the port creates its real window a
    # few seconds in, and a 0x0 placeholder window of the same pid can be
    # found first (clicking into that one silently does nothing).
    # -PinWindow keeps the first real window instead: the guest's XAL
    # "Microsoft sign-in" browser window is LARGER than the game window, so
    # FindLargestByPid silently retargets every later click/capture at the
    # sign-in dialog (observed 2026-12-04 in the lan-beacon1 run).  With
    # -PinWindow the game window keeps the input even while that dialog is up.
    if (-not $PinWindow -or $hwnd -eq [IntPtr]::Zero) {
        $found = [NimbusCapture]::FindLargestByPid([uint32]$pid0)
        if ($found -ne [IntPtr]::Zero) {
            $geom = [FlowInput]::Geometry($found)
            if ($geom -notmatch "win=0x0 ") {
                if ($found -ne $hwnd) {
                    $hwnd = $found
                    Say "t=$([math]::Round($elapsed,1)) window: $([NimbusCapture]::Inventory([uint32]$pid0))"
                    Say "t=$([math]::Round($elapsed,1)) geometry: $geom"
                }
            }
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
            $sent = [FlowInput]::Click($hwnd, $s.x, $s.y)
            Say "t=$([math]::Round($elapsed,1)) click -> $sent"
            $lastCapture = -999
            Start-Sleep -Milliseconds 1500
            Grab "after-click"
            foreach ($vk in $s.keys) {
                [FlowInput]::Key($hwnd, $vk, 80)
                Say "t=$([math]::Round($elapsed,1)) key vk=$vk"
            }
        }
    }
}

if (-not $p.HasExited) { try { $p.Kill() } catch {} ; $p.WaitForExit() }
Say "done (timeout ${TimeoutSec}s, steps executed=$stepIndex/$($stepList.Count))"
Say "log: $log"
