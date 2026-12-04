# ARGENT - what is actually on screen during the alpha14 sign-in.
#
# The "Microsoft Sign In" window (class XalWebViewEmbedWindow) is the alpha14
# embedded WebView2 sign-in UI.  This probe answers three questions that the
# capture of that window alone cannot answer:
#
#   1. which top-level windows exist and where are they,
#   2. what does the whole desktop look like while the sign-in is open
#      (the user sees the desktop, not one window),
#   3. which child windows the embedded window has (the WebView2 child).
#
# Usage:
#   powershell -File emulator-dev/tools/acceptance/signin-embed-layout.ps1 `
#              -Label layout -Exe <exe> -WorkDir <game tree> -DataDir <fresh dir>

param(
    [string]$Label = "layout",
    [string]$Exe = "",
    [string]$WorkDir = "",
    [string]$DataDir = "",
    [int]$TimeoutSec = 90,
    [int]$ClickAtSec = 20,
    [int]$ClickX = 546,
    [int]$ClickY = 286,
    [int]$SettleSec = 8
)

$ErrorActionPreference = 'Continue'
$here = $PSScriptRoot
$repoRoot = (Resolve-Path (Join-Path $here "..\..\..")).Path
if (-not $Exe)     { $Exe     = Join-Path $repoRoot "emulator-dev\build-stage5-signin\client\mcpelauncher-client.exe" }
if (-not $WorkDir) { $WorkDir = Join-Path $repoRoot "emulator-dev\android-root\game" }
if (-not $DataDir) { $DataDir = Join-Path $env:TEMP "argent-embedlayout-$Label" }

if (-not (Test-Path $Exe))     { Write-Host "ACC_FAILED client executable not found: $Exe"; exit 3 }
if (-not (Test-Path $WorkDir)) { Write-Host "ACC_FAILED game directory not found: $WorkDir"; exit 3 }
if (Test-Path $DataDir) { Remove-Item $DataDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $DataDir | Out-Null

$helper = Join-Path $here "nimbus-capture.cs"
Add-Type -AssemblyName System.Drawing
Add-Type -Path $helper -ReferencedAssemblies "System.Drawing" -ErrorAction Stop

Add-Type @"
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;

public static class LayoutProbe {
    public delegate bool EnumProc(IntPtr h, IntPtr l);

    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr lparam);
    [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr parent, EnumProc cb, IntPtr lparam);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet=CharSet.Unicode, ExactSpelling=true)] public static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet=CharSet.Unicode, ExactSpelling=true)] public static extern int GetWindowTextW(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, uint data, IntPtr extra);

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
        return ClassName(h) + "|" + Title(h) + "|" + (r.Right - r.Left) + "x" + (r.Bottom - r.Top) +
               "@" + r.Left + "," + r.Top;
    }
    public static string Inventory(int pid) {
        StringBuilder sb = new StringBuilder();
        EnumWindows(delegate(IntPtr h, IntPtr l) {
            uint owner;
            GetWindowThreadProcessId(h, out owner);
            if ((int)owner == pid && IsWindowVisible(h)) {
                sb.Append("  ").Append(Describe(h)).Append("\n");
            }
            return true;
        }, IntPtr.Zero);
        return sb.ToString();
    }
    public static string Children(IntPtr parent) {
        StringBuilder sb = new StringBuilder();
        EnumChildWindows(parent, delegate(IntPtr h, IntPtr l) {
            sb.Append("  ").Append(Describe(h)).Append("\n");
            return true;
        }, IntPtr.Zero);
        return sb.ToString();
    }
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

Add-Type -Path (Join-Path $here "screen-grab.cs") -ReferencedAssemblies "System.Drawing" -ErrorAction Stop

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
$done = $false

function Elapsed { return [math]::Round(((Get-Date) - $start).TotalSeconds, 1) }

while (((Get-Date) - $start).TotalSeconds -lt $TimeoutSec) {
    Start-Sleep -Milliseconds 500
    if ($p.HasExited) { Write-Host "client exited early code=$($p.ExitCode)"; break }
    $t = Elapsed

    if ($gameHwnd -eq [IntPtr]::Zero) {
        $gameHwnd = [LayoutProbe]::FindByClass($pid0, "GLFW30")
        if ($gameHwnd -ne [IntPtr]::Zero) { Write-Host "t=$t game window: $([LayoutProbe]::Describe($gameHwnd))" }
    }

    if (-not $clicked -and $gameHwnd -ne [IntPtr]::Zero -and $t -ge $ClickAtSec) {
        $sent = [LayoutProbe]::Click($gameHwnd, $ClickX, $ClickY)
        Write-Host "t=$t clicked -> $sent"
        $clicked = $true
    }

    if ($embeddedHwnd -eq [IntPtr]::Zero) {
        $embeddedHwnd = [LayoutProbe]::FindByClass($pid0, "XalWebViewEmbedWindow")
        if ($embeddedHwnd -ne [IntPtr]::Zero) {
            Write-Host "t=$t embedded sign-in window: $([LayoutProbe]::Describe($embeddedHwnd))"
        }
    }

    if ($embeddedHwnd -ne [IntPtr]::Zero) {
        # The window title is the title of the page that is on screen, so it
        # shows the progress of the sign-in without a capture.
        Write-Host "t=$t embed title: $([LayoutProbe]::Title($embeddedHwnd))"
    }

    if ($embeddedHwnd -ne [IntPtr]::Zero -and $t -ge ($ClickAtSec + 4 + $SettleSec)) {
        Write-Host "t=$t --- windows of the process ---"
        Write-Host ([LayoutProbe]::Inventory($pid0))
        Write-Host "t=$t --- children of the embedded window ---"
        Write-Host ([LayoutProbe]::Children($embeddedHwnd))
        $desktop = Join-Path $here "acc-$Label.desktop.png"
        Write-Host "t=$t desktop capture: $([ScreenGrab]::Shot($desktop))"
        $e = ""
        $m = [NimbusCapture]::Shot($embeddedHwnd, (Join-Path $here "acc-$Label.embed-screen.png"), "screen", [ref]$e)
        Write-Host "t=$t embed screen capture: $m $e"
        $e2 = ""
        $m2 = [NimbusCapture]::Shot($gameHwnd, (Join-Path $here "acc-$Label.game-print.png"), "print", [ref]$e2)
        Write-Host "t=$t game print capture: $m2 $e2"
        $done = $true
        break
    }
}

if (-not $p.HasExited) {
    Start-Sleep -Seconds 2
    if (-not $p.HasExited) { Stop-Process -Id $pid0 -Force -ErrorAction SilentlyContinue }
}

Write-Host ""
Write-Host "=== client log (sign-in lines) ==="
if (Test-Path $out) {
    Select-String -Path $out -Pattern "XalWebViewEmbed|XalWebViewWin32|\[XalWebView\]" |
        ForEach-Object { $_.Line }
}
