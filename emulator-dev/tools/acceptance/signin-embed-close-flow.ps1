# ARGENT - acceptance test for the alpha14 sign-in dead end.
#
# The embedded WebView2 sign-in window is the primary sign-in UI (alpha14).
# When it ended without a redirect URL - the user closed it, the page failed,
# the engine could not start - the client handed an empty result to the guest:
# the sign-in was over and the user had no way to sign in at all.  alpha13 had
# the system-browser flow as a second way; alpha14 dropped it.
#
# This script drives exactly that case:
#   1. start the client with a FRESH data directory (no saved session, so the
#      run cannot touch the signed-in profile),
#   2. click "Sign in now" on the welcome panel,
#   3. wait for the embedded sign-in window (class XalWebViewEmbedWindow),
#   4. close it without signing in,
#   5. check that the client asks whether to continue in the default browser,
#   6. answer the question and check that the system-browser flow starts with
#      the real sign-in URL (not an empty one).
#
# Usage:
#   powershell -File emulator-dev/tools/acceptance/signin-embed-close-flow.ps1 `
#              [-Label signinembed] [-Exe <exe>] [-TimeoutSec 150] [-Answer no|yes]
#
# -Answer no  stops after the question appeared (the client then reports a
#             cancelled sign-in to the guest).
# -Answer yes continues into the system-browser flow; the default browser
#             opens the Microsoft sign-in page and the client shows its paste
#             dialog.  The script closes both again.

param(
    [string]$Label = "signinembed",
    [string]$Exe = "",
    [string]$WorkDir = "",
    [string]$DataDir = "",
    [int]$TimeoutSec = 150,
    # When to click "Sign in now" on the welcome panel.
    [int]$ClickAtSec = 22,
    # Client-area coordinates of the "Sign in now" button (736x519 window).
    [int]$ClickX = 546,
    [int]$ClickY = 286,
    # no  -> answer the question with "No" (the flow ends, nothing opens)
    # yes -> answer it with "Yes" (the system-browser flow takes over)
    [string]$Answer = "no",
    # How long the embedded window is left open before it is closed.  The page
    # needs a few seconds to load; a larger value is used when the page
    # itself is the thing under test.
    [int]$CloseAfterSec = 3,
    [switch]$NoProbe
)

$ErrorActionPreference = 'Continue'
$here = $PSScriptRoot
$repoRoot = (Resolve-Path (Join-Path $here "..\..\..")).Path
if (-not $Exe)     { $Exe     = Join-Path $repoRoot "emulator-dev\build-stage5-signin\client\mcpelauncher-client.exe" }
if (-not $WorkDir) { $WorkDir = Join-Path $repoRoot "emulator-dev\android-root\game" }
if (-not $DataDir) { $DataDir = Join-Path $env:TEMP "argent-signin-embed-$Label" }

if (-not (Test-Path $Exe))     { Write-Host "ACC_FAILED client executable not found: $Exe"; exit 3 }
if (-not (Test-Path $WorkDir)) { Write-Host "ACC_FAILED game directory not found: $WorkDir"; exit 3 }
if (Test-Path $DataDir) { Remove-Item $DataDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $DataDir | Out-Null

Add-Type @"
using System;
using System.Collections.Generic;
using System.Runtime.InteropServices;
using System.Text;

public static class EmbedProbe {
    public delegate bool EnumProc(IntPtr h, IntPtr l);

    [DllImport("user32.dll")] public static extern bool EnumWindows(EnumProc cb, IntPtr lparam);
    [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr parent, EnumProc cb, IntPtr lparam);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassNameW(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowTextW(IntPtr h, StringBuilder s, int n);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr h);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
    [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags, int dx, int dy, uint data, IntPtr extra);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h, out RECT r);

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
    // Every top-level window of the process, as "class|title".
    public static List<string> TopLevelWindows(int pid) {
        List<string> found = new List<string>();
        EnumWindows(delegate(IntPtr h, IntPtr l) {
            uint owner;
            GetWindowThreadProcessId(h, out owner);
            if ((int)owner == pid && IsWindowVisible(h)) {
                found.Add(ClassName(h) + "|" + Title(h));
            }
            return true;
        }, IntPtr.Zero);
        return found;
    }
    // Every visible top-level window of the desktop, as "class|title".
    public static List<string> AllVisibleWindows() {
        List<string> found = new List<string>();
        EnumWindows(delegate(IntPtr h, IntPtr l) {
            if (IsWindowVisible(h)) {
                found.Add(ClassName(h) + "|" + Title(h));
            }
            return true;
        }, IntPtr.Zero);
        return found;
    }
    // The first top-level window of the process with the given class.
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
    // The texts of the static labels of a dialog (the message of a MessageBox).
    public static List<string> ChildTexts(IntPtr parent) {
        List<string> texts = new List<string>();
        EnumChildWindows(parent, delegate(IntPtr h, IntPtr l) {
            if (ClassName(h) == "Static") {
                string t = Title(h);
                if (t != "") texts.Add(t);
            }
            return true;
        }, IntPtr.Zero);
        return texts;
    }
    public static string Describe(IntPtr h) {
        RECT r;
        GetWindowRect(h, out r);
        return ClassName(h) + "|" + Title(h) + "|" + (r.Right - r.Left) + "x" + (r.Bottom - r.Top);
    }
    // A click at CLIENT coordinates of the window.
    public static void Click(IntPtr h, int cx, int cy) {
        POINT p; p.X = cx; p.Y = cy;
        ClientToScreen(h, ref p);
        PostMessage(h, 0x0200, IntPtr.Zero, (IntPtr)((cy << 16) | (cx & 0xFFFF)));
        PostMessage(h, 0x0201, (IntPtr)1, (IntPtr)((cy << 16) | (cx & 0xFFFF)));
        PostMessage(h, 0x0202, IntPtr.Zero, (IntPtr)((cy << 16) | (cx & 0xFFFF)));
        SetCursorPos(p.X, p.Y);
        mouse_event(0x0002, 0, 0, 0, IntPtr.Zero);
        mouse_event(0x0004, 0, 0, 0, IntPtr.Zero);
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
Write-Host "client started pid=$pid0 data=$DataDir"

$start = Get-Date
$gameHwnd = [IntPtr]::Zero
$embeddedHwnd = [IntPtr]::Zero
$questionHwnd = [IntPtr]::Zero
$pasteHwnd = [IntPtr]::Zero
$clicked = $false
$questionText = ""
$answeredAt = 0
$windowsBefore = @()

function Elapsed { return [math]::Round(((Get-Date) - $start).TotalSeconds, 1) }

while (((Get-Date) - $start).TotalSeconds -lt $TimeoutSec) {
    Start-Sleep -Milliseconds 500
    if ($p.HasExited) { Write-Host "client exited early code=$($p.ExitCode)"; break }

    $t = Elapsed

    if ($gameHwnd -eq [IntPtr]::Zero) {
        $gameHwnd = [EmbedProbe]::FindByClass($pid0, "GLFW30")
        if ($gameHwnd -ne [IntPtr]::Zero) { Write-Host "t=$t game window: $([EmbedProbe]::Describe($gameHwnd))" }
    }

    if (-not $clicked -and $gameHwnd -ne [IntPtr]::Zero -and $t -ge $ClickAtSec) {
        $windowsBefore = @([EmbedProbe]::AllVisibleWindows())
        [EmbedProbe]::Click($gameHwnd, $ClickX, $ClickY)
        Write-Host "t=$t clicked the sign-in button at client ($ClickX,$ClickY)"
        $clicked = $true
    }

    if ($embeddedHwnd -eq [IntPtr]::Zero) {
        $embeddedHwnd = [EmbedProbe]::FindByClass($pid0, "XalWebViewEmbedWindow")
        if ($embeddedHwnd -ne [IntPtr]::Zero) {
            Write-Host "t=$t embedded sign-in window: $([EmbedProbe]::Describe($embeddedHwnd))"
            # Give the page a moment, then close it without signing in.
            Start-Sleep -Seconds $CloseAfterSec
            [EmbedProbe]::PostMessage($embeddedHwnd, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
            Write-Host "t=$(Elapsed) closed the embedded sign-in window"
        }
    }

    if ($questionHwnd -eq [IntPtr]::Zero) {
        $questionHwnd = [EmbedProbe]::FindByClass($pid0, "#32770")
        if ($questionHwnd -ne [IntPtr]::Zero) {
            $questionText = ([EmbedProbe]::ChildTexts($questionHwnd) -join " | ")
            Write-Host "t=$(Elapsed) question: $([EmbedProbe]::Describe($questionHwnd))"
            Write-Host "t=$(Elapsed) question text: $questionText"
            $id = 6   # IDYES
            if ($Answer -ne "yes") { $id = 2 }   # IDCANCEL
            [EmbedProbe]::PostMessage($questionHwnd, 0x0111, [IntPtr]$id, [IntPtr]::Zero)
            Write-Host "t=$(Elapsed) answered the question with id=$id"
            $answeredAt = Elapsed
        }
    }

    if ($pasteHwnd -eq [IntPtr]::Zero) {
        $pasteHwnd = [EmbedProbe]::FindByClass($pid0, "XalWebViewWindowsDialog")
        if ($pasteHwnd -ne [IntPtr]::Zero) {
            Write-Host "t=$(Elapsed) system-browser paste dialog: $([EmbedProbe]::Describe($pasteHwnd))"
            Write-Host "t=$(Elapsed) paste dialog text: $(([EmbedProbe]::ChildTexts($pasteHwnd)) -join ' | ')"
            # The fallback is proven by the log; end the run.
            Start-Sleep -Seconds 2
            [EmbedProbe]::PostMessage($pasteHwnd, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
            Write-Host "t=$(Elapsed) closed the paste dialog"
        }
    }

    if ($questionHwnd -ne [IntPtr]::Zero -and $pasteHwnd -ne [IntPtr]::Zero) { break }
    # The question was answered with "No": the sign-in ends there, so give the
    # client a moment to write its log and stop.
    if ($answeredAt -gt 0 -and $Answer -ne "yes" -and (Elapsed) - $answeredAt -gt 6) { break }
}

if (-not $p.HasExited) {
    Start-Sleep -Seconds 2
    if (-not $p.HasExited) { Stop-Process -Id $pid0 -Force -ErrorAction SilentlyContinue }
}

Write-Host ""
Write-Host "=== client log (sign-in lines) ==="
if (Test-Path $out) {
    Select-String -Path $out -Pattern "XalWebViewEmbed|XalWebViewWin32|\[XalWebView\]" -SimpleMatch:$false |
        ForEach-Object { $_.Line }
}
Write-Host ""
Write-Host "=== windows seen ==="
Write-Host "game=$([EmbedProbe]::Describe($gameHwnd))"
Write-Host "embedded=$([EmbedProbe]::Describe($embeddedHwnd))"
Write-Host "question=$([EmbedProbe]::Describe($questionHwnd)) text=$questionText"
Write-Host "paste=$([EmbedProbe]::Describe($pasteHwnd))"

Write-Host ""
Write-Host "=== desktop windows that appeared during the run ==="
if ($windowsBefore.Count -gt 0) {
    $windowsAfter = @([EmbedProbe]::AllVisibleWindows())
    $windowsAfter | Where-Object { $windowsBefore -notcontains $_ } | ForEach-Object { Write-Host "  new: $_" }
}
