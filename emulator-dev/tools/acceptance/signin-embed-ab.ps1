# ARGENT - A/B acceptance test for the alpha14 sign-in regression.
#
# What it measures (the user-visible path, on a FRESH profile):
#
#   1. the guest starts on the "WELCOME TO MINECRAFT!" screen with a
#      "Sign in now" button - the sign-in only starts when the user
#      presses that button,
#   2. pressing it opens the embedded sign-in window (class
#      XalWebViewEmbedWindow) - the alpha14 UI,
#   3. the window must show the Microsoft sign-in page, not a block page,
#      and it must reach login.live.com.
#
# The click is a real mouse click and the pointer is NOT moved away
# afterwards: the guest reads the physical cursor position, so a pointer
# that is restored right after the click is never seen by the guest.
#
# Usage:
#   powershell -File emulator-dev/tools/acceptance/signin-embed-ab.ps1 `
#              -Label embedab -Exe <exe> -WorkDir <game tree> `
#              -DataDir <fresh data dir> [-TimeoutSec 90]

param(
    [string]$Label = "embedab",
    [string]$Exe = "",
    [string]$WorkDir = "",
    [string]$DataDir = "",
    [int]$TimeoutSec = 90,
    # When to press "Sign in now" (the guest needs a few seconds to draw it).
    [int]$ClickAtSec = 20,
    # Client-area coordinates of the "Sign in now" button (720x480 client).
    [int]$ClickX = 546,
    [int]$ClickY = 286,
    # How long the embedded window is watched (the page needs a few seconds).
    [int]$WatchSec = 25,
    # Press the green "サインイン" button inside the embedded sign-in window
    # (the sisu splash page).  Without it the page waits for the user.
    [switch]$ClickEmbed,
    # Client-area coordinates of that button in the embedded window.
    # Measured bbox (screen capture, button fill (0,47,24)): client
    # x=352..685, y=631..724 -> the centre is (491,704).  The old default
    # (352,481) sat ~150 px ABOVE the button and never hit it.
    [int]$EmbedClickX = 491,
    [int]$EmbedClickY = 704,
    [switch]$NoProbe
)

$ErrorActionPreference = 'Continue'
$here = $PSScriptRoot
$repoRoot = (Resolve-Path (Join-Path $here "..\..\..")).Path
if (-not $Exe)     { $Exe     = Join-Path $repoRoot "emulator-dev\build-stage5-signin\client\mcpelauncher-client.exe" }
if (-not $WorkDir) { $WorkDir = Join-Path $repoRoot "emulator-dev\android-root\game" }
if (-not $DataDir) { $DataDir = Join-Path $env:TEMP "argent-embedab-$Label" }

if (-not (Test-Path $Exe))     { Write-Host "ACC_FAILED client executable not found: $Exe"; exit 3 }
if (-not (Test-Path $WorkDir)) { Write-Host "ACC_FAILED game directory not found: $WorkDir"; exit 3 }
if (Test-Path $DataDir) { Remove-Item $DataDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $DataDir | Out-Null

$helper = Join-Path $here "nimbus-capture.cs"
if (-not (Test-Path $helper)) { Write-Host "ACC_FAILED missing $helper"; exit 3 }
Add-Type -AssemblyName System.Drawing
try {
    Add-Type -Path $helper -ReferencedAssemblies "System.Drawing" -ErrorAction Stop
} catch {
    Write-Host "ACC_FAILED capture helper does not compile: $($_.Exception.Message)"
    exit 3
}

Add-Type @"
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;

public static class EmbedAbProbe {
    public delegate bool EnumProc(IntPtr h, IntPtr l);

    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr lparam);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, uint data, IntPtr extra);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr h);

    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }

    public static string ClassName(IntPtr h) {
        StringBuilder sb = new StringBuilder(256);
        GetClassNameW(h, sb, sb.Capacity);
        return sb.ToString();
    }
    public static string Title(IntPtr h) {
        StringBuilder sb = new StringBuilder(1024);
        GetWindowTextW(h, sb, sb.Capacity);
        return sb.ToString();
    }
    public static string Describe(IntPtr h) {
        RECT r;
        GetWindowRect(h, out r);
        return ClassName(h) + "|" + Title(h) + "|" + (r.Right - r.Left) + "x" + (r.Bottom - r.Top);
    }
    // The first visible top-level window of the process with the given class.
    public static IntPtr FindByClass(int pid, string wanted) {
        IntPtr hit = IntPtr.Zero;
        EnumWindows(delegate(IntPtr h, IntPtr l) {
            uint owner;
            GetWindowThreadProcessId(h, out owner);
            if ((int)owner == pid && IsWindowVisible(h) && ClassName(h) == wanted) {
                hit = h;
                return false;
            }
            return true;
        }, IntPtr.Zero);
        return hit;
    }
    // A click at CLIENT coordinates.  Both paths are used: the posted
    // messages carry the coordinates in lParam, the physical click moves the
    // real pointer onto the target.  The pointer is NOT moved away
    // afterwards - the guest reads the physical cursor position, so a
    // pointer that is restored right after the click is never seen.
    public static string Click(IntPtr h, int cx, int cy) {
        POINT o; o.X = 0; o.Y = 0;
        if (!ClientToScreen(h, ref o)) return "ClientToScreen failed";
        int sx = o.X + cx, sy = o.Y + cy;
        IntPtr lp = (IntPtr)(((cy & 0xFFFF) << 16) | (cx & 0xFFFF));
        PostMessage(h, 0x0200, IntPtr.Zero, lp);
        PostMessage(h, 0x0201, (IntPtr)1, lp);
        PostMessage(h, 0x0202, IntPtr.Zero, lp);
        SetCursorPos(sx, sy);
        System.Threading.Thread.Sleep(250);
        mouse_event(0x0002, 0, 0, 0, IntPtr.Zero);
        System.Threading.Thread.Sleep(80);
        mouse_event(0x0004, 0, 0, 0, IntPtr.Zero);
        System.Threading.Thread.Sleep(250);
        return "screen(" + sx + "," + sy + ") client(" + cx + "," + cy + ")";
    }
}
"@

$out = Join-Path $here "acc-$Label.out.txt"
$errFile = Join-Path $here "acc-$Label.err.txt"
foreach ($f in @($out, $errFile)) { if (Test-Path $f) { Remove-Item $f -Force } }

$env:PATH = "C:\msys64\clang64\bin;" + $env:PATH
$env:MCPELAUNCHER_POLL_REAL = "3"
$env:MCPELAUNCHER_CRASH_QUIET = "repairable"
$env:MCPELAUNCHER_CRASH_MAX = "100000"

$p = Start-Process -FilePath $Exe `
    -ArgumentList @("--data-dir", "`"$DataDir`"") `
    -WorkingDirectory $WorkDir `
    -RedirectStandardOutput $out `
    -RedirectStandardError $errFile `
    -PassThru
$null = $p.Handle
$pid0 = $p.Id
Write-Host "client started pid=$pid0 exe=$Exe data=$DataDir"

$start = Get-Date
$gameHwnd = [IntPtr]::Zero
$embeddedHwnd = [IntPtr]::Zero
$clicked = $false
$embedClicked = $false
$shotIndex = 0

function Elapsed { return [math]::Round(((Get-Date) - $start).TotalSeconds, 1) }

while (((Get-Date) - $start).TotalSeconds -lt $TimeoutSec) {
    Start-Sleep -Milliseconds 500
    if ($p.HasExited) { Write-Host "client exited early code=$($p.ExitCode)"; break }
    $t = Elapsed

    if ($gameHwnd -eq [IntPtr]::Zero) {
        $gameHwnd = [EmbedAbProbe]::FindByClass($pid0, "GLFW30")
        if ($gameHwnd -ne [IntPtr]::Zero) { Write-Host "t=$t game window: $([EmbedAbProbe]::Describe($gameHwnd))" }
    }

    if (-not $clicked -and $gameHwnd -ne [IntPtr]::Zero -and $t -ge $ClickAtSec) {
        $sent = [EmbedAbProbe]::Click($gameHwnd, $ClickX, $ClickY)
        Write-Host "t=$t clicked the sign-in button -> $sent"
        $clicked = $true
    }

    if ($embeddedHwnd -eq [IntPtr]::Zero) {
        $embeddedHwnd = [EmbedAbProbe]::FindByClass($pid0, "XalWebViewEmbedWindow")
        if ($embeddedHwnd -ne [IntPtr]::Zero) {
            Write-Host "t=$t embedded sign-in window: $([EmbedAbProbe]::Describe($embeddedHwnd))"
        }
    }

    if ($embeddedHwnd -ne [IntPtr]::Zero -and $t -ge ($ClickAtSec + 4)) {
        $shotIndex++
        $path = Join-Path $here ("acc-{0}.embed-{1:d2}.png" -f $Label, $shotIndex)
        $e = ""
        $m = [NimbusCapture]::Shot($embeddedHwnd, $path, "print", [ref]$e)
        if ($e -ne "") { Write-Host "t=$t capture failed: $e" }
        else { Write-Host "t=$t capture embed -> $(Split-Path -Leaf $path) $m" }
        if ($shotIndex -ge 5) { break }
        Start-Sleep -Seconds 5
    }

    # The embedded window shows the sisu splash page; the user has to press
    # its green button to reach the Microsoft sign-in page.
    if ($ClickEmbed -and $embeddedHwnd -ne [IntPtr]::Zero -and -not $embedClicked -and $t -ge ($ClickAtSec + 8)) {
        $sent = [EmbedAbProbe]::Click($embeddedHwnd, $EmbedClickX, $EmbedClickY)
        Write-Host "t=$t clicked the sign-in button inside the embedded window -> $sent"
        $embedClicked = $true
    }
}

if (-not $p.HasExited) {
    Start-Sleep -Seconds 2
    if (-not $p.HasExited) { Stop-Process -Id $pid0 -Force -ErrorAction SilentlyContinue }
}

Write-Host ""
Write-Host "=== client log (sign-in lines) ==="
if (Test-Path $out) {
    Select-String -Path $out -Pattern "XalWebViewEmbed|XalWebViewWin32|XalWebView\]" |
        ForEach-Object { $_.Line }
}
Write-Host ""
Write-Host "=== windows ==="
Write-Host "game=$([EmbedAbProbe]::Describe($gameHwnd))"
Write-Host "embedded=$([EmbedAbProbe]::Describe($embeddedHwnd))"
Write-Host ""
Write-Host "=== client log tail (last 5 lines) ==="
if (Test-Path $out) { Get-Content $out -Tail 5 }
