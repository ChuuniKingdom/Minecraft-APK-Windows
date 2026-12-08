# ARGENT - explore the first run menus of the Windows port.
#
# The main menu (menu A) draws a white "Sign In" button, but the guest only
# draws it after the new player flow has been dismissed.  A data directory
# without a world therefore shows one of the two first run screens:
#
#   welcome - a fresh data directory shows "WELCOME TO MINECRAFT!" with a
#             green "Sign in now" button and a grey "Maybe later" button.
#   splash  - a data directory that was used before shows the panorama with
#             "Get started" and "More options".
#
# Section 60/62 measured that the splash screen has no Sign In button at all.
# This script measures what each screen can reach: it clicks the button of the
# screen and reports whether the host sign in dialog opens from there.
#
# The script never types credentials.  It only reports what the guest offers.
#
# Usage:
#   powershell -File emulator-dev/tools/acceptance/signin-firstrun-explore.ps1 `
#              [-Label firstrun] [-Menu welcome|splash|none] [-Exe <exe>] `
#              [-DataDir <dir>] [-TimeoutSec 90]

param(
    [string]$Label = "firstrun",
    # welcome = the "Sign in now" button of the WELCOME TO MINECRAFT screen,
    # splash  = the "More options" label of the panorama screen,
    # none    = do not click anything (measures what the guest does by itself).
    [string]$Menu = "welcome",
    [string]$Exe = "",
    [string]$WorkDir = "",
    [string]$DataDir = "",
    [int]$TimeoutSec = 90,
    # The first run screen needs a while to appear when the machine is busy.
    [int]$SplashAtSec = 22,
    # Use a new empty data directory instead of an existing one.
    [switch]$Fresh,
    # Click these coordinates instead of the detected button.
    [int]$ClickX = -1,
    [int]$ClickY = -1
)

$ErrorActionPreference = 'Continue'
$here = $PSScriptRoot
$repoRoot = (Resolve-Path (Join-Path $here "..\..\..")).Path
if (-not $Exe)     { $Exe     = Join-Path $repoRoot "emulator-dev\stage5\build-stage5\client\mcpelauncher-client.exe" }
if (-not $WorkDir) { $WorkDir = Join-Path $repoRoot "emulator-dev\android-root\game" }
if (-not $DataDir) { $DataDir = Join-Path $env:TEMP "arg-firstrun-$Label" }
if ($Fresh)        { $DataDir = Join-Path $env:TEMP ("arg-firstrun-{0}-{1}" -f $Label, (Get-Date -Format 'HHmmss')) }

$outFile = Join-Path $here "acc-firstrun-$Label.out.txt"
$errFile = Join-Path $here "acc-firstrun-$Label.err.txt"
$logFile = Join-Path $here "acc-firstrun-$Label.log.txt"
foreach ($f in @($outFile, $errFile, $logFile)) { if (Test-Path $f) { Remove-Item $f -Force } }

Add-Type -AssemblyName System.Drawing
try {
    Add-Type -Path (Join-Path $here "nimbus-capture.cs") -ReferencedAssemblies "System.Drawing" -ErrorAction Stop
} catch {
    Write-Host "FIRSTRUN_FAILED capture helper does not compile: $($_.Exception.Message)"
    exit 3
}

if (-not ("FirstRunInput" -as [type])) {
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Drawing;
using System.Runtime.InteropServices;
using System.Text;

public static class FirstRunInput {
    public delegate bool EnumProc(IntPtr h, IntPtr l);

    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    public static extern bool EnumWindows(EnumProc cb, IntPtr lparam);
    [DllImport("user32.dll", SetLastError = true)]
    public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool GetWindowRect(IntPtr hwnd, out RECT rect);
    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool GetClientRect(IntPtr hwnd, out RECT rect);
    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    public static extern int GetWindowTextW(IntPtr h, StringBuilder s, int max);
    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool PostMessage(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool GetCursorPos(out POINT p);
    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool ClientToScreen(IntPtr h, ref POINT p);
    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll", SetLastError = true)]
    public static extern void mouse_event(uint flags, int dx, int dy, uint data, IntPtr extra);

    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }

    const uint MOUSEEVENTF_LEFTDOWN = 0x0002, MOUSEEVENTF_LEFTUP = 0x0004;
    const uint WM_KEYDOWN = 0x0100, WM_KEYUP = 0x0101, WM_MOUSEMOVE = 0x0200;
    const uint WM_LBUTTONDOWN = 0x0201, WM_LBUTTONUP = 0x0202;

    public static string Text(IntPtr h) {
        StringBuilder sb = new StringBuilder(2048);
        GetWindowTextW(h, sb, 2048);
        return sb.ToString();
    }

    // Top level window of `targetPid` whose title equals `title`.
    public static IntPtr FindByTitle(uint targetPid, string title) {
        IntPtr found = IntPtr.Zero;
        EnumWindows(delegate(IntPtr h, IntPtr l) {
            uint pid; GetWindowThreadProcessId(h, out pid);
            if (pid == targetPid && Text(h) == title) { found = h; return false; }
            return true;
        }, IntPtr.Zero);
        return found;
    }

    // Titles of every top level window of `targetPid`.
    public static string[] Titles(uint targetPid) {
        System.Collections.Generic.List<string> outp = new System.Collections.Generic.List<string>();
        EnumWindows(delegate(IntPtr h, IntPtr l) {
            uint pid; GetWindowThreadProcessId(h, out pid);
            if (pid == targetPid) {
                string t = Text(h);
                if (t != null && t.Length > 0) { outp.Add(t); }
            }
            return true;
        }, IntPtr.Zero);
        return outp.ToArray();
    }

    // The frame of the window around the client area.  The guest draws its
    // user interface in the client area, so a click has to be given in client
    // coordinates; the frame is only reported as evidence.
    public static string FrameInfo(IntPtr hwnd) {
        RECT wr, cr;
        GetWindowRect(hwnd, out wr);
        GetClientRect(hwnd, out cr);
        POINT origin; origin.X = 0; origin.Y = 0;
        ClientToScreen(hwnd, ref origin);
        int ww = wr.Right - wr.Left, wh = wr.Bottom - wr.Top;
        int cw = cr.Right - cr.Left, ch = cr.Bottom - cr.Top;
        return "window " + ww + "x" + wh + " client " + cw + "x" + ch +
               " frameOffset(" + (origin.X - wr.Left) + "," + (origin.Y - wr.Top) + ")";
    }

    // Clicks a client coordinate of `hwnd` with the mouse (PostMessage plus a
    // real mouse_event at the matching screen position).
    public static string Click(IntPtr hwnd, int cx, int cy) {
        SetForegroundWindow(hwnd);
        System.Threading.Thread.Sleep(150);
        POINT o; o.X = 0; o.Y = 0;
        if (!ClientToScreen(hwnd, ref o)) return "ClientToScreen failed";
        POINT saved; GetCursorPos(out saved);
        int sx = o.X + cx, sy = o.Y + cy;
        IntPtr lp = (IntPtr)((cy << 16) | (cx & 0xFFFF));
        PostMessage(hwnd, WM_MOUSEMOVE, IntPtr.Zero, lp);
        System.Threading.Thread.Sleep(60);
        PostMessage(hwnd, WM_LBUTTONDOWN, (IntPtr)1, lp);
        System.Threading.Thread.Sleep(60);
        PostMessage(hwnd, WM_LBUTTONUP, IntPtr.Zero, lp);
        SetCursorPos(sx, sy);
        System.Threading.Thread.Sleep(120);
        mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, IntPtr.Zero);
        System.Threading.Thread.Sleep(60);
        mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, IntPtr.Zero);
        System.Threading.Thread.Sleep(120);
        SetCursorPos(saved.X, saved.Y);
        return "screen(" + sx + "," + sy + ") client(" + cx + "," + cy + ")";
    }

    // The green "Sign in now" button of the WELCOME TO MINECRAFT screen.  Its
    // fill is a dark green (60,133,39); the panorama has green leaves as well,
    // so the button is the row with many green pixels on the right half.
    // Returns "x0,y0,x1,y1" of the button.
    public static string FindGreenButton(string path) {
        Bitmap bmp = new Bitmap(path);
        int xFrom = Math.Min(380, bmp.Width - 1);
        int xTo = Math.Min(700, bmp.Width - 1);
        int top = -1, bottom = -1, left = -1, right = -1;
        for (int y = 0; y < bmp.Height; y++) {
            int count = 0, first = -1, last = -1;
            for (int x = xFrom; x <= xTo; x++) {
                Color c = bmp.GetPixel(x, y);
                if (c.G > 110 && c.G < 160 && c.R < 90 && c.B < 70) {
                    count++;
                    if (first < 0) { first = x; }
                    last = x;
                }
            }
            if (count >= 100) {
                if (top < 0) { top = y; left = first; right = last; }
                bottom = y;
            }
        }
        bmp.Dispose();
        if (top < 0) { return null; }
        return left + "," + top + "," + right + "," + bottom;
    }

    // The light "Get started" button of the panorama screen and the white
    // "More options" label below it.  Returns the click target of the label.
    public static string FindSplashLabel(string path) {
        Bitmap bmp = new Bitmap(path);
        int xFrom = Math.Min(150, bmp.Width - 1);
        int xTo = Math.Min(560, bmp.Width - 1);
        int buttonTop = -1, buttonBottom = -1, buttonLeft = -1, buttonRight = -1;
        for (int y = 200; y < Math.Min(360, bmp.Height); y++) {
            int run = 0, runStart = 0, best = 0, bestStart = 0, bestEnd = 0;
            for (int x = xFrom; x <= xTo; x++) {
                Color c = bmp.GetPixel(x, y);
                bool light = c.R > 185 && c.G > 185 && c.B > 185;
                if (light) {
                    if (run == 0) { runStart = x; }
                    run++;
                    if (run > best) { best = run; bestStart = runStart; bestEnd = x; }
                } else {
                    run = 0;
                }
            }
            if (best >= 100) {
                if (buttonTop < 0) { buttonTop = y; buttonLeft = bestStart; buttonRight = bestEnd; }
                buttonBottom = y;
            }
        }
        if (buttonTop < 0) { bmp.Dispose(); return null; }
        // The label is the densest white band under the button.
        int bandTop = -1, bandBottom = -1, bandCount = 0;
        int bestCount = 0, bestTop = -1, bestBottom = -1;
        for (int y = buttonBottom + 4; y < Math.Min(buttonBottom + 70, bmp.Height); y++) {
            int count = 0, first = -1, last = -1;
            for (int x = buttonLeft - 40; x <= buttonRight + 40 && x < bmp.Width; x++) {
                if (x < 0) { continue; }
                Color c = bmp.GetPixel(x, y);
                if (c.R > 185 && c.G > 185 && c.B > 185) {
                    count++;
                    if (first < 0) { first = x; }
                    last = x;
                }
            }
            if (count >= 6 && count <= 120) {
                if (bandTop < 0) { bandTop = y; bandCount = 0; }
                bandBottom = y;
                bandCount += count;
                if (bandCount > bestCount) { bestCount = bandCount; bestTop = bandTop; bestBottom = bandBottom; }
            } else {
                bandTop = -1; bandBottom = -1; bandCount = 0;
            }
        }
        if (bestTop < 0) { bmp.Dispose(); return null; }
        int sumX = 0, n = 0;
        for (int y = bestTop; y <= bestBottom; y++) {
            int first = -1, last = -1;
            for (int x = buttonLeft - 40; x <= buttonRight + 40 && x < bmp.Width; x++) {
                if (x < 0) { continue; }
                Color c = bmp.GetPixel(x, y);
                if (c.R > 185 && c.G > 185 && c.B > 185) {
                    if (first < 0) { first = x; }
                    last = x;
                }
            }
            if (first >= 0) { sumX += (first + last) / 2; n++; }
        }
        bmp.Dispose();
        if (n == 0) { return null; }
        return (sumX / n) + "," + ((bestTop + bestBottom) / 2);
    }
}
'@
}

function Say([string]$m) {
    $line = "{0:HH:mm:ss} {1}" -f (Get-Date), $m
    Write-Host $line
    Add-Content -Path $logFile -Value $line -Encoding utf8
}

# Reads a string value from HKCU\Software\Classes.
function Read-RegistryValue([string]$keyPath, [string]$valueName) {
    try {
        $key = Get-Item -Path "Registry::HKEY_CURRENT_USER\Software\Classes\$keyPath" -ErrorAction Stop
    } catch {
        return $null
    }
    try {
        if ($null -eq $valueName) { return $key.GetValue("") }
        return $key.GetValue($valueName)
    } catch {
        return $null
    }
}

if (-not (Test-Path $Exe)) { Say "FIRSTRUN_FAILED client executable not found: $Exe"; exit 3 }
if (-not (Test-Path $WorkDir)) { Say "FIRSTRUN_FAILED game directory not found: $WorkDir"; exit 3 }
if (-not (Test-Path $DataDir)) { New-Item -ItemType Directory -Path $DataDir -Force | Out-Null }

$worldsDir = Join-Path $DataDir "games\com.mojang\minecraftWorlds"
$worldCount = 0
if (Test-Path $worldsDir) {
    $worldCount = @(Get-ChildItem -Path $worldsDir -Directory -ErrorAction SilentlyContinue).Count
}
$optionsFile = Join-Path $DataDir "games\com.mojang\minecraftpe\options.txt"
$flag = "(no options.txt)"
if (Test-Path $optionsFile) {
    $hit = Select-String -Path $optionsFile -Pattern "has_dismissed_new_player_flow:(\d+)" | Select-Object -First 1
    if ($hit) { $flag = $hit.Matches[0].Value }
}
Say "data dir: $DataDir (worlds=$worldCount, $flag)"

# A stale URL on the clipboard is picked up by the sign in dialog (it fills the
# edit box with any clipboard value that contains the redirect prefix), so the
# clipboard is cleared before the run.  Without this the run can report the
# URL of an earlier run instead of the one of this run.
try {
    [System.Windows.Forms.Clipboard]::Clear()
    Say "clipboard cleared"
} catch {
    Add-Type -AssemblyName System.Windows.Forms -ErrorAction SilentlyContinue
    try {
        [System.Windows.Forms.Clipboard]::Clear()
        Say "clipboard cleared"
    } catch {
        Say "WARNING the clipboard could not be cleared: $($_.Exception.Message)"
    }
}

# Same environment as the other acceptance runs: the guest select spin burns
# several cores unless POLL_REAL is set.
$env:MCPELAUNCHER_XBL_GUEST_XAL = "1"
$env:MCPELAUNCHER_POLL_REAL = "3"
$env:MCPELAUNCHER_CRASH_QUIET = "repairable"
$env:PATH = "C:\msys64\clang64\bin;" + $env:PATH

$p = Start-Process -FilePath $Exe -ArgumentList @("--data-dir", "`"$DataDir`"") -WorkingDirectory $WorkDir `
    -RedirectStandardOutput $outFile -RedirectStandardError $errFile -PassThru
$null = $p.Handle
$pid0 = $p.Id
Say "client started pid=$pid0 exe=$Exe"

$start = Get-Date
$clicked = $false
$dialog = [IntPtr]::Zero
$shots = @()
$step = 0

while (((Get-Date) - $start).TotalSeconds -lt $TimeoutSec) {
    Start-Sleep -Milliseconds 500
    if ($p.HasExited) { Say "client exited code=$($p.ExitCode)"; break }
    $elapsed = ((Get-Date) - $start).TotalSeconds

    $game = [NimbusCapture]::FindLargestByPid([uint32]$pid0)
    if ($game -eq [IntPtr]::Zero) { continue }

    if (-not $clicked -and $elapsed -ge $SplashAtSec) {
        $shotErr = ""
        $shotPath = Join-Path $here "acc-firstrun-$Label.splash.png"
        $shot = [NimbusCapture]::Shot($game, $shotPath, "print", [ref]$shotErr)
        $shots += $shotPath
        Say "t=$([math]::Round($elapsed,1)) first run screen: $shot"
        Say "  frame: $([FirstRunInput]::FrameInfo($game))"

        $tx = $ClickX
        $ty = $ClickY
        if ($tx -lt 0 -or $ty -lt 0) {
            if ($Menu -eq "welcome") {
                $green = [FirstRunInput]::FindGreenButton($shotPath)
                if (-not $green) {
                    Say "FIRSTRUN_FAILED no green 'Sign in now' button in the capture"
                    break
                }
                $g = $green.Split(",")
                Say "  the green button is at ($($g[0]),$($g[1]))-($($g[2]),$($g[3]))"
                $tx = ([int]$g[0] + [int]$g[2]) / 2
                $ty = ([int]$g[1] + [int]$g[3]) / 2
            } elseif ($Menu -eq "splash") {
                $label = [FirstRunInput]::FindSplashLabel($shotPath)
                if (-not $label) {
                    Say "FIRSTRUN_FAILED no 'More options' label under the 'Get started' button"
                    break
                }
                $l = $label.Split(",")
                Say "  the 'More options' label is at ($($l[0]),$($l[1]))"
                $tx = [int]$l[0]
                $ty = [int]$l[1]
            } else {
                Say "  menu '$Menu' does not click anything"
            }
        }
        if ($tx -ge 0 -and $ty -ge 0) {
            $sent = [FirstRunInput]::Click($game, [int]$tx, [int]$ty)
            Say "t=$([math]::Round($elapsed,1)) clicked client($tx,$ty) -> $sent"
        }
        $clicked = $true
        continue
    }

    if ($clicked) {
        # The sign in dialog of the host is a top level window of the client.
        $dlg = [FirstRunInput]::FindByTitle([uint32]$pid0, "Microsoft sign-in")
        if ($dlg -ne [IntPtr]::Zero -and $dialog -eq [IntPtr]::Zero) {
            $dialog = $dlg
            Say "t=$([math]::Round($elapsed,1)) THE HOST SIGN IN DIALOG OPENED (hwnd=0x$($dlg.ToString('X')))"
            $scheme = "ms-xal-0000000048183522"
            $command = Read-RegistryValue "$scheme\shell\open\command" ""
            if ($null -eq $command) {
                Say "  WARNING no protocol handler is registered for ${scheme}://"
            } else {
                Say "  registered handler for ${scheme}:// -> $command"
            }
        }
        # One frame every 5 seconds shows what the guest opened.
        if ($elapsed -ge ($SplashAtSec + 4 + 5 * $step)) {
            $step++
            $shotErr = ""
            $shotPath = Join-Path $here "acc-firstrun-$Label.after$step.png"
            $shot = [NimbusCapture]::Shot($game, $shotPath, "print", [ref]$shotErr)
            $shots += $shotPath
            $titles = [FirstRunInput]::Titles([uint32]$pid0)
            Say "t=$([math]::Round($elapsed,1)) frame ${step}: $shot / windows: $($titles -join ' | ')"
        }
    }
}

$game = [NimbusCapture]::FindLargestByPid([uint32]$pid0)
if ($game -ne [IntPtr]::Zero) {
    [void][FirstRunInput]::PostMessage($game, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
    Say "sent WM_CLOSE to the client window"
}
$closeWait = (Get-Date).AddSeconds(15)
while (-not $p.HasExited -and (Get-Date) -lt $closeWait) { Start-Sleep -Milliseconds 500 }
if (-not $p.HasExited) { try { $p.Kill() } catch {} ; $p.WaitForExit() }
Say "done (timeout ${TimeoutSec}s)"
Say "captures: $($shots -join ', ')"

if (Test-Path $outFile) {
    Say "--- XAL / web view lines of the client log ---"
    Select-String -Path $outFile -Pattern "XalWebView|XalRedirect|Xboxtcui|showUrl|urlOperation|oauth20_token|URL Protocol|protocol|XalInitialize|sisu|device.auth" |
        ForEach-Object { Say ("  " + $_.Line) }
}

if ($dialog -ne [IntPtr]::Zero) {
    Say "RESULT: the first run menu reaches the host sign in dialog"
    exit 0
}
Say "RESULT: the first run menu does not open the host sign in dialog"
exit 6
