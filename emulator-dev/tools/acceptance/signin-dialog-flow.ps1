# ARGENT - drive the Windows XAL sign-in dialog (host side of the sign-in chain).
#
# The guest's "Sign In" button opens the XAL web view through
# BrowserLaunchActivity.showUrl; the Windows implementation opens the system
# browser and shows a paste dialog.  This script reproduces what a human does
# in that dialog:
#
#   1. click "Sign In" on the main menu,
#   2. wait for the "Microsoft sign-in" dialog of the client,
#   3. read the expected redirect prefix out of the client log,
#   4. put a synthetic redirect URL on the clipboard (the dialog polls it),
#   5. press OK,
#   6. check that the client handed the URL back to the guest.
#
# The URL is synthetic, so the guest's token exchange fails afterwards - the
# point of the test is the host chain: browser -> dialog -> guest callback.
#
# Usage:
#   powershell -File emulator-dev/tools/acceptance/signin-dialog-flow.ps1 `
#              [-Label signindialog] [-Exe <exe>] [-TimeoutSec 90]

param(
    [string]$Label = "signindialog",
    [string]$Exe = "",
    [string]$WorkDir = "",
    [string]$DataDir = "",
    [int]$TimeoutSec = 90,
    [int]$ClickAtSec = 28,
    # Client-area coordinates of the "Sign in now" button on the welcome
    # splash.  They depend on the window size; use signin-button-probe.ps1
    # to measure them again when the resolution changes.
    [int]$ClickX = 546,
    [int]$ClickY = 286,
    [string]$FakeCode = "ARGTESTCODE",
    # Skip the green-button probe and click the given coordinates directly.
    # The probe can lock onto a different green element (e.g. "Play") when the
    # profile already starts on the main menu, where Sign In sits bottom-left.
    [switch]$NoProbe
)

$ErrorActionPreference = 'Continue'
$here = $PSScriptRoot
$repoRoot = (Resolve-Path (Join-Path $here "..\..\..")).Path
if (-not $Exe)     { $Exe     = Join-Path $repoRoot "emulator-dev\stage5\build-stage5\client\mcpelauncher-client.exe" }
if (-not $WorkDir) { $WorkDir = Join-Path $repoRoot "emulator-dev\android-root\game" }
if (-not $DataDir) { $DataDir = Join-Path $repoRoot "emulator-dev\android-root\data-argent-signin" }

$outFile = Join-Path $here "acc-signin-$Label.out.txt"
$errFile = Join-Path $here "acc-signin-$Label.err.txt"
$logFile = Join-Path $here "acc-signin-$Label.log.txt"
foreach ($f in @($outFile, $errFile, $logFile)) { if (Test-Path $f) { Remove-Item $f -Force } }

Add-Type -AssemblyName System.Drawing
try {
    Add-Type -Path (Join-Path $here "nimbus-capture.cs") -ReferencedAssemblies "System.Drawing" -ErrorAction Stop
} catch {
    Write-Host "SIGNIN_FAILED capture helper does not compile: $($_.Exception.Message)"
    exit 3
}
Add-Type -AssemblyName System.Windows.Forms

if (-not ("SignInInput" -as [type])) {
# A single quoted here-string is used on purpose: the C# comments contain
# backticks, which a double quoted here-string would read as escape
# sequences.
# The button finder below uses System.Drawing.Bitmap/Color, and assemblies
# that are only loaded (Add-Type -AssemblyName) are not referenced by a later
# Add-Type, so the drawing assembly has to be named here as well.
Add-Type -ReferencedAssemblies "System.Drawing","System.Windows.Forms" @'
using System;
using System.Runtime.InteropServices;
using System.Text;

public static class SignInInput {
    public delegate bool EnumProc(IntPtr h, IntPtr l);

    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    public static extern bool EnumWindows(EnumProc cb, IntPtr lparam);
    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool EnumChildWindows(IntPtr parent, EnumProc cb, IntPtr lparam);
    [DllImport("user32.dll", SetLastError = true)]
    public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    public static extern int GetWindowTextW(IntPtr h, StringBuilder s, int max);
    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    public static extern int GetClassNameW(IntPtr h, StringBuilder s, int max);
    [DllImport("user32.dll", SetLastError = true)]
    public static extern IntPtr SendMessageW(IntPtr h, uint msg, IntPtr wp, IntPtr lp);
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

    const uint MOUSEEVENTF_LEFTDOWN = 0x0002, MOUSEEVENTF_LEFTUP = 0x0004;
    const uint BM_CLICK = 0x00F5;
    const uint WM_KEYDOWN = 0x0100, WM_KEYUP = 0x0101;
    const uint WM_MOUSEMOVE = 0x0200, WM_LBUTTONDOWN = 0x0201, WM_LBUTTONUP = 0x0202;

    public static string Text(IntPtr h) {
        StringBuilder sb = new StringBuilder(2048);
        GetWindowTextW(h, sb, 2048);
        return sb.ToString();
    }

    public static string ClassName(IntPtr h) {
        StringBuilder sb = new StringBuilder(256);
        GetClassNameW(h, sb, 256);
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

    // First child of `parent` whose window class is `cls` and whose text
    // contains `needle` (an empty needle matches any text).
    public static IntPtr FindChild(IntPtr parent, string cls, string needle) {
        IntPtr found = IntPtr.Zero;
        EnumChildWindows(parent, delegate(IntPtr h, IntPtr l) {
            if (ClassName(h) != cls) return true;
            string t = Text(h);
            if (needle == null || needle.Length == 0 || t.Contains(needle)) { found = h; return false; }
            return true;
        }, IntPtr.Zero);
        return found;
    }

    public static string ClickButton(IntPtr button) {
        SendMessageW(button, BM_CLICK, IntPtr.Zero, IntPtr.Zero);
        return "BM_CLICK sent";
    }

    // Text of the first child window whose class is `cls`.
    public static string FirstChildText(IntPtr parent, string cls) {
        string found = null;
        EnumChildWindows(parent, delegate(IntPtr h, IntPtr l) {
            if(ClassName(h) != cls) return true;
            found = Text(h);
            return false;
        }, IntPtr.Zero);
        return found;
    }

    // Text of the LAST child window whose class is `cls`.  The dialog has
    // several Static controls (the info text on top, the status line below);
    // the status line is the last one and the only one that changes after a
    // paste, so judging by the first Static never sees the paste result.
    public static string LastChildText(IntPtr parent, string cls) {
        string found = null;
        EnumChildWindows(parent, delegate(IntPtr h, IntPtr l) {
            if(ClassName(h) == cls) found = Text(h);
            return true;
        }, IntPtr.Zero);
        return found;
    }

    // Put text on the clipboard with the Win32 API.  .NET's Clipboard class
    // uses OLE delayed rendering, which never renders while this script is
    // sleeping, so the client would read an empty clipboard.
    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool OpenClipboard(IntPtr hwndNewOwner);
    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool CloseClipboard();
    [DllImport("user32.dll", SetLastError = true)]
    public static extern bool EmptyClipboard();
    [DllImport("user32.dll", SetLastError = true)]
    public static extern IntPtr SetClipboardData(uint format, IntPtr data);
    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern IntPtr GlobalAlloc(uint flags, UIntPtr bytes);
    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern IntPtr GlobalLock(IntPtr hmem);
    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern bool GlobalUnlock(IntPtr hmem);
    [DllImport("kernel32.dll", SetLastError = true)]
    public static extern IntPtr GlobalFree(IntPtr hmem);

    const uint CF_UNICODETEXT = 13, GMEM_MOVEABLE = 0x0002;

    public static string SetClipboardUnicodeText(string text) {
        for(int attempt = 0; attempt < 10; attempt++) {
            if(!OpenClipboard(IntPtr.Zero)) { System.Threading.Thread.Sleep(30); continue; }
            try {
                if(!EmptyClipboard()) return "EmptyClipboard failed: " + Marshal.GetLastWin32Error();
                int bytes = (text.Length + 1) * 2;
                IntPtr mem = GlobalAlloc(GMEM_MOVEABLE, (UIntPtr) bytes);
                if(mem == IntPtr.Zero) return "GlobalAlloc failed";
                IntPtr ptr = GlobalLock(mem);
                if(ptr == IntPtr.Zero) return "GlobalLock failed";
                char[] buffer = new char[text.Length + 1];
                text.CopyTo(0, buffer, 0, text.Length);
                buffer[text.Length] = '\0';
                Marshal.Copy(buffer, 0, ptr, buffer.Length);
                GlobalUnlock(mem);
                if(SetClipboardData(CF_UNICODETEXT, mem) == IntPtr.Zero) {
                    GlobalFree(mem);
                    return "SetClipboardData failed: " + Marshal.GetLastWin32Error();
                }
                return "ok";
            } finally {
                CloseClipboard();
            }
        }
        return "OpenClipboard timed out";
    }

    // Locate the green "Sign in now" button in a capture.  The welcome panel
    // is drawn by the game, so its position depends on the window size; the
    // button is the only wide run of the button green in the image.
    public static string FindGreenButton(string path) {
        System.Drawing.Bitmap bitmap;
        try {
            bitmap = new System.Drawing.Bitmap(path);
        } catch {
            return null;
        }
        try {
            int bestY = -1, bestRun = 0;
            for(int y = 0; y < bitmap.Height; y++) {
                int run = 0, best = 0, bestStart = 0, curStart = 0;
                for(int x = 0; x < bitmap.Width; x++) {
                    System.Drawing.Color c = bitmap.GetPixel(x, y);
                    bool green = c.G > 100 && c.G > c.R + 40 && c.G > c.B + 40;
                    if(green) {
                        if(run == 0) curStart = x;
                        run++;
                        if(run > best) { best = run; bestStart = curStart; }
                    } else {
                        run = 0;
                    }
                }
                // A solid row of the button is at least 100 px wide; the
                // rows with the white label break the run into two parts, so
                // the best solid row is used as the anchor.
                if(best >= 100 && best > bestRun) { bestRun = best; bestY = y; }
            }
            if(bestY < 0) return null;

            // Take the vertical middle of the block of green rows.
            int top = bestY, bottom = bestY;
            for(int y = bestY; y >= 0 && bestY - y < 60; y--) {
                int run = 0, best = 0;
                for(int x = 0; x < bitmap.Width; x++) {
                    System.Drawing.Color c = bitmap.GetPixel(x, y);
                    bool green = c.G > 100 && c.G > c.R + 40 && c.G > c.B + 40;
                    if(green) { run++; if(run > best) best = run; } else { run = 0; }
                }
                if(best < 100) break;
                top = y;
            }
            for(int y = bestY; y < bitmap.Height && y - bestY < 60; y++) {
                int run = 0, best = 0;
                for(int x = 0; x < bitmap.Width; x++) {
                    System.Drawing.Color c = bitmap.GetPixel(x, y);
                    bool green = c.G > 100 && c.G > c.R + 40 && c.G > c.B + 40;
                    if(green) { run++; if(run > best) best = run; } else { run = 0; }
                }
                if(best < 100) break;
                bottom = y;
            }

            // The horizontal centre of the widest green row.
            int run2 = 0, best2 = 0, best2Start = 0, cur2 = 0;
            for(int x = 0; x < bitmap.Width; x++) {
                System.Drawing.Color c = bitmap.GetPixel(x, bestY);
                bool green = c.G > 100 && c.G > c.R + 40 && c.G > c.B + 40;
                if(green) {
                    if(run2 == 0) cur2 = x;
                    run2++;
                    if(run2 > best2) { best2 = run2; best2Start = cur2; }
                } else { run2 = 0; }
            }
            int cx = best2Start + best2 / 2;
            int cy = (top + bottom) / 2;
            return cx + "," + cy;
        } finally {
            bitmap.Dispose();
        }
    }

    // Text of every child window of `parent`, one entry per window.
    public static string[] ChildTexts(IntPtr parent) {
        System.Collections.Generic.List<string> outp = new System.Collections.Generic.List<string>();
        EnumChildWindows(parent, delegate(IntPtr h, IntPtr l) {
            outp.Add(ClassName(h) + "\t" + Text(h));
            return true;
        }, IntPtr.Zero);
        return outp.ToArray();
    }

    // Click at CLIENT coordinates of `hwnd` (the space of the PNG captures).
    // The guest is a GLFW window, so a click only reaches it when the window
    // has the input focus; the click is therefore delivered twice: once as a
    // posted message (works even when the window is not foreground) and once
    // as a real mouse event at the matching screen position.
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
}
'@
}

function Say([string]$m) {
    $line = "{0:HH:mm:ss} {1}" -f (Get-Date), $m
    Write-Host $line
    Add-Content -Path $logFile -Value $line -Encoding utf8
}

if (-not (Test-Path $Exe)) { Say "SIGNIN_FAILED client executable not found: $Exe"; exit 3 }

# The guest only opens the web view when its own XAL stack is alive, and the
# guest select spin burns several cores unless POLL_REAL is set.
$env:MCPELAUNCHER_XBL_GUEST_XAL = "1"
$env:MCPELAUNCHER_POLL_REAL = "3"
$env:MCPELAUNCHER_CRASH_QUIET = "repairable"
# The token exchange happens on login.live.com, which the xboxlive trace
# filter does not cover, and the sisu response body (with the real state)
# is only traced with the full filter - the state extraction below reads it
# from this log.
$env:MCPELAUNCHER_HTTP_TRACE = "all"
$env:PATH = "C:\msys64\clang64\bin;" + $env:PATH

$p = Start-Process -FilePath $Exe -ArgumentList @("--data-dir", "`"$DataDir`"") -WorkingDirectory $WorkDir `
    -RedirectStandardOutput $outFile -RedirectStandardError $errFile -PassThru
$null = $p.Handle
$pid0 = $p.Id
Say "client started pid=$pid0 exe=$Exe"

$start = Get-Date
$clicked = $false
$dialog = [IntPtr]::Zero
$prefix = ""
$filled = $false
$okClicked = $false
$pasteClicked = $false
$lastStatus = ""
$shotTaken = $false
$exitCode = 0
$lastShot = -100.0
$preShot = $false
# A second click is sent when the dialog has not appeared yet.
$reclickAt = 0.0

while (((Get-Date) - $start).TotalSeconds -lt $TimeoutSec) {
    Start-Sleep -Milliseconds 500
    if ($p.HasExited) { $exitCode = $p.ExitCode; Say "client exited code=$exitCode"; break }
    $elapsed = ((Get-Date) - $start).TotalSeconds

    if (-not $clicked -and $elapsed -ge $ClickAtSec) {
        $game = [NimbusCapture]::FindLargestByPid([uint32]$pid0)
        if ($game -ne [IntPtr]::Zero) {
            # Capture the screen *before* the click: the guest only shows the
            # "WELCOME TO MINECRAFT!" panel (with the "Sign in now" button) on
            # a fresh profile, and a re-used profile starts on the main menu.
            if (-not $preShot) {
                $preShot = $true
                $e = ""
                $path = Join-Path $here "acc-signin-$Label.before.png"
                $null = [NimbusCapture]::Shot($game, $path, "print", [ref]$e)
                Say "pre-click capture -> $(Split-Path -Leaf $path)"
                # The button is drawn by the game, so its position follows the
                # window size.  It is located by its colour instead of being
                # hard coded.
                $found = $null
                if (-not $NoProbe) { $found = [SignInInput]::FindGreenButton($path) }
                if ($found) {
                    $parts = $found.Split(",")
                    $ClickX = [int]$parts[0]
                    $ClickY = [int]$parts[1]
                    Say "the green 'Sign in now' button is at client($ClickX,$ClickY)"
                } else {
                    Say "the green button was not found in the capture; using the given coordinates"
                }
            }
            $sent = [SignInInput]::Click($game, $ClickX, $ClickY)
            Say "t=$([math]::Round($elapsed,1)) clicked Sign In -> $sent"
            $clicked = $true
            $lastShot = 0.0
            $reclickAt = $elapsed + 8.0
        }
    }

    # After the click the guest shows its own sign-in screen; capture it every
    # 5 s so that the state after the click can be inspected afterwards.
    if ($clicked -and ($elapsed - $lastShot) -ge 5) {
        $lastShot = $elapsed
        $game = [NimbusCapture]::FindLargestByPid([uint32]$pid0)
        if ($game -ne [IntPtr]::Zero) {
            $e = ""
            $path = Join-Path $here ("acc-signin-{0}.after{1:d2}.png" -f $Label, [int](($elapsed - $ClickAtSec) / 5))
            $null = [NimbusCapture]::Shot($game, $path, "print", [ref]$e)
        }
    }

    if ($clicked -and $dialog -eq [IntPtr]::Zero) {
        $dialog = [SignInInput]::FindByTitle([uint32]$pid0, "Microsoft sign-in")
        if ($dialog -ne [IntPtr]::Zero) {
            Say "t=$([math]::Round($elapsed,1)) the sign-in dialog appeared hwnd=0x$($dialog.ToString('X'))"
        } elseif ($reclickAt -gt 0 -and $elapsed -ge $reclickAt) {
            # The click can be lost when the guest window does not own the
            # input focus, so it is repeated once.
            $reclickAt = 0
            $game = [NimbusCapture]::FindLargestByPid([uint32]$pid0)
            if ($game -ne [IntPtr]::Zero) {
                $sent = [SignInInput]::Click($game, $ClickX, $ClickY)
                Say "t=$([math]::Round($elapsed,1)) clicked Sign In again -> $sent"
            }
        }
    }

    if ($dialog -ne [IntPtr]::Zero) {
        if (-not $shotTaken) {
            $shotTaken = $true
            $shot = Join-Path $here "acc-signin-$Label.dialog.png"
            $e = ""
            $m = [NimbusCapture]::Shot($dialog, $shot, "print", [ref]$e)
            Say "dialog capture -> $(Split-Path -Leaf $shot) $m"
        }

        if ($prefix -eq "") {
            # The expected redirect prefix is printed by the web view.
            if (Test-Path $outFile) {
                $hit = Select-String -Path $outFile -Pattern "waiting for a redirect URL that starts with: (.*)$" |
                       Select-Object -Last 1
                if ($hit) {
                    $prefix = $hit.Matches[0].Groups[1].Value.Trim()
                    Say "redirect prefix: $prefix"
                }
            }
        }

        if ($prefix -eq "") {
            # Fall back to the instruction label of the dialog itself: it holds
            # the redirect prefix between "starts with:" and the next line.
            # (The client log line is only present in some builds.)
            foreach ($line in [SignInInput]::ChildTexts($dialog)) {
                $idx = $line.IndexOf("starts with:")
                if ($idx -lt 0) { continue }
                $rest = $line.Substring($idx + "starts with:".Length)
                $rest = $rest -replace "^\s*\r?\n", ""
                $nl = $rest.IndexOf("`r")
                if ($nl -lt 0) { $nl = $rest.IndexOf("`n") }
                if ($nl -ge 0) { $rest = $rest.Substring(0, $nl) }
                $rest = $rest.Trim()
                if ($rest.Length -gt 0) { $prefix = $rest; Say "redirect prefix (from the dialog): $prefix" }
                if ($prefix -ne "") { break }
            }
        }

        if ($prefix -ne "" -and -not $filled) {
            # The guest validates the state of the redirect against the state it
            # sent to the authorize endpoint, so the state has to come from the
            # sisu response (percent encoded inside the MsaOauthRedirect URL of
            # the HttpTrace body).  A mismatched state makes the guest skip the
            # token exchange entirely (2026-12-03 section 51 finding).
            $state = "ARGENTTESTSTATE"
            if (Test-Path $outFile) {
                # The HttpTrace body line can still be half-written when the
                # dialog appears (same second as the sisu response), so the
                # longest match is the complete state, not the last one.
                $stateHit = Select-String -Path $outFile -Pattern "state%3D([A-Za-z0-9_\-]+)" |
                    Sort-Object { $_.Matches[0].Groups[1].Value.Length } | Select-Object -Last 1
                if ($stateHit) { $state = $stateHit.Matches[0].Groups[1].Value }
            }
            Say "using the state from the sisu response ($($state.Length) chars)"
            # The dialog polls the clipboard, so putting the URL there is
            # exactly what a Ctrl+C in the browser would do.
            $url = $prefix
            if ($prefix.Contains("?")) { $url += "&" } else { $url += "?" }
            $url += "code=$FakeCode&state=$state"
            $r = [SignInInput]::SetClipboardUnicodeText($url)
            Say "clipboard now holds a synthetic redirect URL ($($url.Length) chars, set=$r)"
            $filled = $true
        }

        if ($filled -and -not $okClicked) {
            # GetWindowTextW does not work across processes for EDIT controls,
            # so the URL field cannot be read back from here; the dialog's own
            # status label is the evidence that the paste landed (2026-12-03
            # section 51 finding).  The buttons are driven by posting WM_COMMAND
            # with their ids to the dialog itself, because a BM_CLICK on the
            # child button is not picked up by the dialog's own message loop.
            if (-not $pasteClicked) {
                [void][SignInInput]::PostMessage($dialog, 0x0111, [IntPtr]1001, [IntPtr]::Zero)
                $pasteClicked = $true
                Say "posted WM_COMMAND kIdPaste(1001) to the dialog"
                Start-Sleep -Milliseconds 800
            }
            $status = [SignInInput]::LastChildText($dialog, "Static")
            if ($status -and $status -ne $lastStatus) {
                $lastStatus = $status
                Say "dialog status: $status"
            }
            if ($status -like "*URL pasted from the clipboard*") {
                Say "the dialog accepted the clipboard URL"
                [void][SignInInput]::PostMessage($dialog, 0x0111, [IntPtr]1002, [IntPtr]::Zero)
                Say "posted WM_COMMAND kIdOk(1002) to the dialog"
                $okClicked = $true
            } elseif ($status -like "*does not contain any text*" -or
                      $status -like "*does not look like the expected URL*") {
                Say "the dialog rejected the clipboard content: $status"
            }
        }
    }
}

# Give the guest time to consume the redirect and run its token exchange
# before the client is stopped.
if ($okClicked) { Start-Sleep -Seconds 12 }

# Close the client window instead of killing it: stdout is block buffered, so
# a killed process loses the last log lines (the redirect handover and the
# token exchange are exactly those lines).
$game = [NimbusCapture]::FindLargestByPid([uint32]$pid0)
if ($game -ne [IntPtr]::Zero) {
    [void][SignInInput]::PostMessage($game, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
    Say "sent WM_CLOSE to the client window"
}
$closeWait = (Get-Date).AddSeconds(15)
while (-not $p.HasExited -and (Get-Date) -lt $closeWait) { Start-Sleep -Milliseconds 500 }
if ($p.HasExited) { $exitCode = $p.ExitCode; Say "the client exited on its own (code=$exitCode)" }
if (-not $p.HasExited) { try { $p.Kill() } catch {} ; $p.WaitForExit() }
Say "done (timeout ${TimeoutSec}s, exit=$exitCode)"

if (Test-Path $outFile) {
    Say "--- XAL / web view lines of the client log ---"
    Select-String -Path $outFile -Pattern "XalWebView|Xboxtcui|showUrl|urlOperation|oauth20_token" |
        ForEach-Object { Say ("  " + $_.Line) }
}
Say "log: $logFile"
if (-not $okClicked) { exit 4 }
exit 0
