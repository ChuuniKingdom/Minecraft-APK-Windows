# ARGENT - why does the click on the green "サインイン" button not work?
#
# The green button of the Xbox splash page is at client (491,704) of the
# embedded window.  A physical click there does not move the page on.  This
# probe finds out who receives the click:
#
#   1. WindowFromPoint at the button: which window is really on top there
#      (the embedded window, its WebView2 child, or the Windows firewall
#      dialog that sits over the sign-in window),
#   2. the same click delivered directly to the WebView2 render window
#      (Chrome_RenderWidgetHostHWND), which is the window that takes the
#      input of the page,
#   3. the page title and the WebView2 history after each attempt.
#
# Usage:
#   powershell -File emulator-dev/tools/acceptance/signin-embed-clickpath.ps1 `
#              -Label clickpath -Exe <exe> -WorkDir <game tree> -DataDir <fresh dir>

param(
    [string]$Label = "clickpath",
    [string]$Exe = "",
    [string]$WorkDir = "",
    [string]$DataDir = "",
    [int]$TimeoutSec = 90,
    [int]$ClickAtSec = 20,
    [int]$ClickX = 546,
    [int]$ClickY = 286,
    [int]$EmbedClickX = 491,
    [int]$EmbedClickY = 704,
    [int]$WatchSec = 30,
    [int]$Watch2Sec = 20
)

$ErrorActionPreference = 'Continue'
$here = $PSScriptRoot
$repoRoot = (Resolve-Path (Join-Path $here "..\..\..")).Path
if (-not $Exe)     { $Exe     = Join-Path $repoRoot "emulator-dev\build-stage5-signin\client\mcpelauncher-client.exe" }
if (-not $WorkDir) { $WorkDir = Join-Path $repoRoot "emulator-dev\android-root\game" }
if (-not $DataDir) { $DataDir = Join-Path $env:TEMP "argent-embedclick-$Label" }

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

public static class ClickPathProbe {
    public delegate bool EnumProc(IntPtr h, IntPtr l);

    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr lparam);
    [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr parent, EnumProc cb, IntPtr lparam);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet=CharSet.Unicode, ExactSpelling=true)] public static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet=CharSet.Unicode, ExactSpelling=true)] public static extern int GetWindowTextW(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
    [DllImport("user32.dll")] public static extern bool ScreenToClient(IntPtr h, ref POINT p);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll")] public static extern bool SendMessage(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, uint data, IntPtr extra);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool BringWindowToTop(IntPtr h);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern IntPtr WindowFromPoint(POINT p);
    [DllImport("user32.dll")] public static extern IntPtr GetAncestor(IntPtr h, uint flags);

    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }

    public static string ClassName(IntPtr h) {
        if (h == IntPtr.Zero) return "<none>";
        StringBuilder sb = new StringBuilder(256);
        GetClassNameW(h, sb, sb.Capacity);
        return sb.ToString();
    }
    public static string Title(IntPtr h) {
        if (h == IntPtr.Zero) return "<none>";
        StringBuilder sb = new StringBuilder(1024);
        GetWindowTextW(h, sb, sb.Capacity);
        return sb.ToString();
    }
    public static string Describe(IntPtr h) {
        if (h == IntPtr.Zero) return "<none>";
        RECT r;
        GetWindowRect(h, out r);
        uint owner;
        GetWindowThreadProcessId(h, out owner);
        return ClassName(h) + "|" + Title(h) + "|" + (r.Right - r.Left) + "x" + (r.Bottom - r.Top) +
               "@" + r.Left + "," + r.Top + "|pid=" + owner;
    }
    // The window that is really under the given screen point, with its
    // top-level ancestor.
    public static string HitTest(int x, int y) {
        POINT p; p.X = x; p.Y = y;
        IntPtr under = WindowFromPoint(p);
        IntPtr root = GetAncestor(under, 2 /*GA_ROOT*/);
        return "screen(" + x + "," + y + ") under=" + Describe(under) + " root=" + Describe(root);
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
    // The first child window with the given class.
    public static IntPtr FindChildByClass(IntPtr parent, string wanted) {
        IntPtr hit = IntPtr.Zero;
        EnumChildWindows(parent, delegate(IntPtr h, IntPtr l) {
            if (ClassName(h) == wanted) { hit = h; return false; }
            return true;
        }, IntPtr.Zero);
        return hit;
    }
    public static string Children(IntPtr parent) {
        StringBuilder sb = new StringBuilder();
        EnumChildWindows(parent, delegate(IntPtr h, IntPtr l) {
            sb.Append("  ").Append(Describe(h)).Append("\n");
            return true;
        }, IntPtr.Zero);
        return sb.ToString();
    }
    // The top-level windows of every process that are on screen, so the
    // Windows firewall dialog (a window of another process) is visible too.
    public static string DesktopInventory() {
        StringBuilder sb = new StringBuilder();
        EnumWindows(delegate(IntPtr h, IntPtr l) {
            if (IsWindowVisible(h)) {
                RECT r;
                GetWindowRect(h, out r);
                if (r.Right - r.Left > 200 && r.Bottom - r.Top > 150) {
                    sb.Append("  ").Append(Describe(h)).Append("\n");
                }
            }
            return true;
        }, IntPtr.Zero);
        return sb.ToString();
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
    // A click at CLIENT coordinates of the given window.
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
    // The same click, but delivered straight to the window that takes the
    // input of the page (the WebView2 render window), with the coordinates
    // converted into that window's own client area.
    public static string ClickChild(IntPtr child, int cx, int cy) {
        POINT o; o.X = 0; o.Y = 0;
        if (!ClientToScreen(child, ref o)) return "ClientToScreen failed";
        int sx = o.X + cx, sy = o.Y + cy;
        // The point is in the parent's client area; convert the SCREEN point
        // into the child's own client area.
        POINT c; c.X = sx; c.Y = sy;
        ScreenToClient(child, ref c);
        IntPtr lp = (IntPtr)(((c.Y & 0xFFFF) << 16) | (c.X & 0xFFFF));
        PostMessage(child, 0x0200, IntPtr.Zero, lp);
        PostMessage(child, 0x0201, (IntPtr)1, lp);
        PostMessage(child, 0x0202, IntPtr.Zero, lp);
        SetCursorPos(sx, sy);
        System.Threading.Thread.Sleep(250);
        mouse_event(0x0002, 0, 0, 0, IntPtr.Zero);
        System.Threading.Thread.Sleep(80);
        mouse_event(0x0004, 0, 0, 0, IntPtr.Zero);
        System.Threading.Thread.Sleep(250);
        return "screen(" + sx + "," + sy + ") childClient(" + c.X + "," + c.Y + ")";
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

function Elapsed { return [math]::Round(((Get-Date) - $start).TotalSeconds, 1) }

while (((Get-Date) - $start).TotalSeconds -lt $TimeoutSec) {
    Start-Sleep -Milliseconds 500
    if ($p.HasExited) { Write-Host "client exited early code=$($p.ExitCode)"; break }
    $t = Elapsed

    if ($gameHwnd -eq [IntPtr]::Zero) {
        $gameHwnd = [ClickPathProbe]::FindByClass($pid0, "GLFW30")
        if ($gameHwnd -ne [IntPtr]::Zero) { Write-Host "t=$t game window: $([ClickPathProbe]::Describe($gameHwnd))" }
    }

    if (-not $clicked -and $gameHwnd -ne [IntPtr]::Zero -and $t -ge $ClickAtSec) {
        $sent = [ClickPathProbe]::Click($gameHwnd, $ClickX, $ClickY)
        Write-Host "t=$t clicked the sign-in button -> $sent"
        $clicked = $true
    }

    if ($embeddedHwnd -eq [IntPtr]::Zero) {
        $embeddedHwnd = [ClickPathProbe]::FindByClass($pid0, "XalWebViewEmbedWindow")
        if ($embeddedHwnd -ne [IntPtr]::Zero) {
            Write-Host "t=$t embedded sign-in window: $([ClickPathProbe]::Describe($embeddedHwnd))"
        }
    }

    if ($embeddedHwnd -ne [IntPtr]::Zero -and $t -ge ($ClickAtSec + 12)) {
        Write-Host "t=$t --- big windows on the desktop (all processes) ---"
        Write-Host ([ClickPathProbe]::DesktopInventory())
        Write-Host "t=$t --- children of the embedded window ---"
        Write-Host ([ClickPathProbe]::Children($embeddedHwnd))

        $render = [ClickPathProbe]::FindChildByClass($embeddedHwnd, "Chrome_RenderWidgetHostHWND")
        Write-Host "t=$t render window: $([ClickPathProbe]::Describe($render))"

        # Screen point of the green button.
        $sx = 0; $sy = 0
        Write-Host "t=$t hit test at the green button -> $([ClickPathProbe]::HitTest(1719, 1001))"
        Write-Host "t=$t hit test at the button of the desktop -> $([ClickPathProbe]::HitTest(1719, 1003))"

        Write-Host "t=$t raised the embedded window -> $([ClickPathProbe]::Raise($embeddedHwnd))"
        Start-Sleep -Milliseconds 500

        $before = Join-Path $here "acc-$Label.before.png"
        $e = ""
        $m = [NimbusCapture]::Shot($embeddedHwnd, $before, "screen", [ref]$e)
        Write-Host "t=$t capture before the click: $m $e"

        Write-Host "t=$t physical click on the embedded window -> $([ClickPathProbe]::Click($embeddedHwnd, $EmbedClickX, $EmbedClickY))"
        $after = Join-Path $here "acc-$Label.after-physical.png"
        $e2 = ""
        $m2 = [NimbusCapture]::Shot($embeddedHwnd, $after, "screen", [ref]$e2)
        Write-Host "t=$t capture after the physical click: $m2 $e2"

        # Watch the page for 30 s: the title of the page is the progress
        # indicator, and a pop-up window shows up as a new top-level window.
        $lastTitle = ""
        $lastClasses = ""
        for ($i = 0; $i -lt ($WatchSec * 2); $i++) {
            Start-Sleep -Milliseconds 500
            if ($p.HasExited) { Write-Host "t=$t client exited code=$($p.ExitCode)"; break }
            $title = [ClickPathProbe]::Title($embeddedHwnd)
            $classes = [ClickPathProbe]::ClassList($pid0)
            if ($title -ne $lastTitle) {
                Write-Host "t=$t TITLE -> $title"
                $lastTitle = $title
            }
            if ($classes -ne $lastClasses) {
                Write-Host "t=$t WINDOWS -> $classes"
                $lastClasses = $classes
            }
        }
        Write-Host "t=$t title after the physical click: $([ClickPathProbe]::Title($embeddedHwnd))"

        Write-Host "t=$t click delivered to the render window -> $([ClickPathProbe]::ClickChild($render, $EmbedClickX, $EmbedClickY))"
        $after2 = Join-Path $here "acc-$Label.after-direct.png"
        $e3 = ""
        $m3 = [NimbusCapture]::Shot($embeddedHwnd, $after2, "screen", [ref]$e3)
        Write-Host "t=$t capture after the direct click: $m3 $e3"

        $lastTitle = ""
        $lastClasses = ""
        for ($i = 0; $i -lt ($Watch2Sec * 2); $i++) {
            Start-Sleep -Milliseconds 500
            if ($p.HasExited) { break }
            $title = [ClickPathProbe]::Title($embeddedHwnd)
            $classes = [ClickPathProbe]::ClassList($pid0)
            if ($title -ne $lastTitle) { Write-Host "t=$t TITLE -> $title"; $lastTitle = $title }
            if ($classes -ne $lastClasses) { Write-Host "t=$t WINDOWS -> $classes"; $lastClasses = $classes }
        }
        Write-Host "t=$t title after the direct click: $([ClickPathProbe]::Title($embeddedHwnd))"

        Write-Host "t=$t pop-up windows: $([ClickPathProbe]::FindByClass($pid0, 'XalWebViewEmbedPopup'))"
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

Write-Host ""
Write-Host "=== WebView2 history (pages the browser visited) ==="
$hist = Join-Path $DataDir "xal\webview2\EBWebView\Default\History"
if (Test-Path $hist) {
    Copy-Item $hist (Join-Path $here "acc-$Label.history.db") -Force
    Write-Host "copied the history database to acc-$Label.history.db"
} else {
    Write-Host "no history database at $hist"
    Get-ChildItem (Join-Path $DataDir "xal") -Recurse -Filter "History" -ErrorAction SilentlyContinue |
        ForEach-Object { Write-Host "found: $($_.FullName)" }
}
