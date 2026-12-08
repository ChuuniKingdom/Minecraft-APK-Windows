# ARGENT - what the user actually sees during the embedded sign-in.
#
# The alpha14 embedded sign-in window (class XalWebViewEmbedWindow) is created
# with WS_EX_TOPMOST, but the guest's own window may be painted over it.  A
# screen capture of the embedded window's rectangle then shows the GUEST's
# panel, not the WebView2 page - which is what the earlier captures of this
# flow showed.  This probe answers three questions that cannot be answered
# from the client's own log:
#
#   1. which top-level window is on top (z-order, top to bottom),
#   2. is the embedded window really on top (WS_EX_TOPMOST set?), and is it
#      the foreground window,
#   3. what is on screen in the embedded window's rectangle - before and after
#      the embedded window is raised.
#
# Usage:
#   powershell -File emulator-dev/tools/acceptance/signin-embed-zorder.ps1 `
#              -Label zorder -Exe <exe> -WorkDir <game tree> -DataDir <fresh dir>

param(
    [string]$Label = "zorder",
    [string]$Exe = "",
    [string]$WorkDir = "",
    [string]$DataDir = "",
    [int]$TimeoutSec = 90,
    [int]$ClickAtSec = 20,
    [int]$ClickX = 546,
    [int]$ClickY = 286,
    # Where the green button of the sign-in page is, in the embedded window's
    # client area (measured from a screen capture).
    [int]$EmbedClickX = 491,
    [int]$EmbedClickY = 706,
    # Raise the embedded window before clicking it.
    [switch]$Raise
)

$ErrorActionPreference = 'Continue'
$here = $PSScriptRoot
$repoRoot = (Resolve-Path (Join-Path $here "..\..\..")).Path
if (-not $Exe)     { $Exe     = Join-Path $repoRoot "emulator-dev\build-stage5-signin\client\mcpelauncher-client.exe" }
if (-not $WorkDir) { $WorkDir = Join-Path $repoRoot "emulator-dev\android-root\game" }
if (-not $DataDir) { $DataDir = Join-Path $env:TEMP "argent-embedz-$Label" }

if (-not (Test-Path $Exe))     { Write-Host "ACC_FAILED client executable not found: $Exe"; exit 3 }
if (-not (Test-Path $WorkDir)) { Write-Host "ACC_FAILED game directory not found: $WorkDir"; exit 3 }
if (Test-Path $DataDir) { Remove-Item $DataDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $DataDir | Out-Null

Add-Type -AssemblyName System.Drawing
Add-Type -Path (Join-Path $here "nimbus-capture.cs") -ReferencedAssemblies "System.Drawing" -ErrorAction Stop
Add-Type -Path (Join-Path $here "screen-grab.cs") -ReferencedAssemblies "System.Drawing" -ErrorAction Stop

Add-Type @"
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;

public static class ZOrderProbe {
    public delegate bool EnumProc(IntPtr h, IntPtr l);

    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr lparam);
    [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr parent, EnumProc cb, IntPtr lparam);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet=CharSet.Unicode, ExactSpelling=true)] public static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet=CharSet.Unicode, ExactSpelling=true)] public static extern int GetWindowTextW(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, uint data, IntPtr extra);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr h);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern IntPtr GetWindow(IntPtr h, uint cmd);
    [DllImport("user32.dll", EntryPoint="GetWindowLongPtrW")] public static extern IntPtr GetWindowLongPtr(IntPtr h, int index);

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
    public static bool TopMost(IntPtr h) {
        long ex = (long) GetWindowLongPtr(h, -20);
        return (ex & 0x00000008) != 0;   // WS_EX_TOPMOST
    }
    public static string Describe(IntPtr h) {
        RECT r;
        GetWindowRect(h, out r);
        return ClassName(h) + "|" + Title(h) + "|" + (r.Right - r.Left) + "x" + (r.Bottom - r.Top) +
               "@" + r.Left + "," + r.Top + "|topmost=" + TopMost(h) +
               "|fg=" + (GetForegroundWindow() == h);
    }
    // The top-level windows of the process, in z-order (top first).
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
    // The class names of every visible top-level window of the process.
    public static string ClassList(int pid) {
        StringBuilder sb = new StringBuilder();
        EnumWindows(delegate(IntPtr h, IntPtr l) {
            uint owner;
            GetWindowThreadProcessId(h, out owner);
            if ((int)owner == pid && IsWindowVisible(h)) {
                sb.Append(ClassName(h)).Append(";");
            }
            return true;
        }, IntPtr.Zero);
        return sb.ToString();
    }
    public static string Raise(IntPtr h) {
        SetForegroundWindow(h);
        BringWindowToTop(h);
        SetForegroundWindow(h);
        return Describe(h);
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

function Elapsed { return [math]::Round(((Get-Date) - $start).TotalSeconds, 1) }

while (((Get-Date) - $start).TotalSeconds -lt $TimeoutSec) {
    Start-Sleep -Milliseconds 500
    if ($p.HasExited) { Write-Host "client exited early code=$($p.ExitCode)"; break }
    $t = Elapsed

    if ($gameHwnd -eq [IntPtr]::Zero) {
        $gameHwnd = [ZOrderProbe]::FindByClass($pid0, "GLFW30")
        if ($gameHwnd -ne [IntPtr]::Zero) { Write-Host "t=$t game window: $([ZOrderProbe]::Describe($gameHwnd))" }
    }

    if (-not $clicked -and $gameHwnd -ne [IntPtr]::Zero -and $t -ge $ClickAtSec) {
        $sent = [ZOrderProbe]::Click($gameHwnd, $ClickX, $ClickY)
        Write-Host "t=$t clicked the sign-in button -> $sent"
        $clicked = $true
    }

    if ($embeddedHwnd -eq [IntPtr]::Zero) {
        $embeddedHwnd = [ZOrderProbe]::FindByClass($pid0, "XalWebViewEmbedWindow")
        if ($embeddedHwnd -ne [IntPtr]::Zero) {
            Write-Host "t=$t embedded sign-in window: $([ZOrderProbe]::Describe($embeddedHwnd))"
        }
    }

    if ($embeddedHwnd -ne [IntPtr]::Zero) {
        Write-Host "t=$t windows: $([ZOrderProbe]::ClassList($pid0))"
        Write-Host "t=$t embed title: $([ZOrderProbe]::Title($embeddedHwnd))"
    }

    if ($embeddedHwnd -ne [IntPtr]::Zero -and $t -ge ($ClickAtSec + 10)) {
        Write-Host "t=$t --- windows of the process, in z-order (top first) ---"
        Write-Host ([ZOrderProbe]::Inventory($pid0))
        Write-Host "t=$t --- children of the embedded window ---"
        Write-Host ([ZOrderProbe]::Children($embeddedHwnd))

        $before = Join-Path $here "acc-$Label.embed-before.png"
        $e = ""
        $m = [NimbusCapture]::Shot($embeddedHwnd, $before, "screen", [ref]$e)
        Write-Host "t=$t embed screen capture (before raise): $m $e"

        if ($Raise) {
            Write-Host "t=$t raised the embedded window -> $([ZOrderProbe]::Raise($embeddedHwnd))"
            Start-Sleep -Milliseconds 800
            $after = Join-Path $here "acc-$Label.embed-after.png"
            $e2 = ""
            $m2 = [NimbusCapture]::Shot($embeddedHwnd, $after, "screen", [ref]$e2)
            Write-Host "t=$t embed screen capture (after raise): $m2 $e2"
            $sent = [ZOrderProbe]::Click($embeddedHwnd, $EmbedClickX, $EmbedClickY)
            Write-Host "t=$t clicked inside the embedded window -> $sent"
            $embedClicked = $true
            Start-Sleep -Seconds 12
            Write-Host "t=$t windows after the click: $([ZOrderProbe]::ClassList($pid0))"
            Write-Host "t=$t embed title after the click: $([ZOrderProbe]::Title($embeddedHwnd))"
            $after2 = Join-Path $here "acc-$Label.embed-after-click.png"
            $e3 = ""
            $m3 = [NimbusCapture]::Shot($embeddedHwnd, $after2, "screen", [ref]$e3)
            Write-Host "t=$t embed screen capture (after click): $m3 $e3"
        }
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
