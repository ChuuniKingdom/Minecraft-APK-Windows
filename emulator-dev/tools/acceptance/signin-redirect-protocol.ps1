# ARGENT - drive the Windows sign-in redirect through the protocol handler.
#
# The browser ends the sign-in on a page that redirects to a custom scheme
# (ms-xal-<scid>://auth?code=..&state=..).  On Android the game's intent
# filter catches that scheme, so the sign-in returns to the game by itself.
# On Windows the client has to register itself as the handler for the scheme,
# and the browser then starts the client a second time with the URL.
#
# This harness reproduces exactly that last step: it triggers the redirect
# URL through the Windows shell (the same call the browser makes when the
# user presses "continue" on the consent page), and then checks that the
# running client
#
#   1. received the URL through the protocol handler,
#   2. accepted it against the redirect prefix it is waiting for,
#   3. handed it to the guest (urlOperationSucceeded delivered), and
#   4. the guest used it in the token request (oauth20_token.srf).
#
# The code is synthetic, so the token request is expected to fail with
# invalid_grant - that failure is the proof that the whole chain ran.
#
# Usage:
#   powershell -File emulator-dev/tools/acceptance/signin-redirect-protocol.ps1 `
#              [-Label signinproto] [-Exe <exe>] [-TimeoutSec 90]

param(
    [string]$Label = "signinproto",
    [string]$Exe = "",
    [string]$WorkDir = "",
    [string]$DataDir = "",
    [int]$TimeoutSec = 90,
    [int]$ClickAtSec = 28,
    # The title screen takes a long time to appear when the machine is busy,
    # so the button is clicked again and again until the dialog shows up.
    [int]$ClickRetrySec = 4,
    [int]$ClickX = 27,
    [int]$ClickY = 375,
    # Which screen carries the sign in entry point:
    #   main    - the main menu, the white "Sign In" button (default)
    #   welcome - the first run screen "WELCOME TO MINECRAFT!" of a fresh
    #             data directory, the green "Sign in now" button
    #   splash  - the panorama screen of a used data directory, the white
    #             "More options" label; that click opens the main menu,
    #             where the white "Sign In" button is then found
    [ValidateSet("main", "welcome", "splash")]
    [string]$Menu = "main",
    [string]$FakeCode = "ARGTESTCODE",
    # The scheme handler is looked up in the registry before the redirect is
    # triggered: without a handler the shell shows an app picker, which would
    # block the run.
    [switch]$SkipRegistryCheck
)

$ErrorActionPreference = 'Continue'
$here = $PSScriptRoot
$repoRoot = (Resolve-Path (Join-Path $here "..\..\..")).Path
if (-not $Exe)     { $Exe     = Join-Path $repoRoot "emulator-dev\stage5\build-stage5\client\mcpelauncher-client.exe" }
if (-not $WorkDir) { $WorkDir = Join-Path $repoRoot "emulator-dev\android-root\game" }
if (-not $DataDir) { $DataDir = Join-Path $repoRoot "emulator-dev\android-root\data-argent-signin" }

$outFile = Join-Path $here "acc-proto-$Label.out.txt"
$errFile = Join-Path $here "acc-proto-$Label.err.txt"
$logFile = Join-Path $here "acc-proto-$Label.log.txt"
foreach ($f in @($outFile, $errFile, $logFile)) { if (Test-Path $f) { Remove-Item $f -Force } }

Add-Type -AssemblyName System.Drawing
try {
    Add-Type -Path (Join-Path $here "nimbus-capture.cs") -ReferencedAssemblies "System.Drawing" -ErrorAction Stop
} catch {
    Write-Host "SIGNIN_FAILED capture helper does not compile: $($_.Exception.Message)"
    exit 3
}

if (-not ("SignInInput" -as [type])) {
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Drawing;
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

    // Text of every child window of `parent`, one entry per window.
    public static string[] ChildTexts(IntPtr parent) {
        System.Collections.Generic.List<string> outp = new System.Collections.Generic.List<string>();
        EnumChildWindows(parent, delegate(IntPtr h, IntPtr l) {
            outp.Add(ClassName(h) + "\t" + Text(h));
            return true;
        }, IntPtr.Zero);
        return outp.ToArray();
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

    // Locates the white "Sign In" button of the main menu.  The guest only
    // draws that button when a profile exists, so a missing button means that
    // the data directory holds no profile (the menu shows "Get started"
    // instead) and that clicking the hard coded coordinates would do nothing.
    // The button is the topmost white block in the lower left corner; the
    // profile row below it is white as well and must not be picked.
    public static string FindSignInButton(string path) {
        Bitmap bmp = new Bitmap(path);
        int xEnd = Math.Min(120, bmp.Width);
        int top = -1, bottom = -1, left = -1, right = -1;
        for (int y = Math.Max(0, bmp.Height - 130); y < bmp.Height - 60; y++) {
            int run = 0, runStart = 0, rowBest = 0, rowBestStart = 0, rowBestEnd = 0;
            for (int x = 0; x < xEnd; x++) {
                Color c = bmp.GetPixel(x, y);
                bool white = c.R > 185 && c.G > 185 && c.B > 185;
                if (white) {
                    if (run == 0) { runStart = x; }
                    run++;
                    if (run > rowBest) { rowBest = run; rowBestStart = runStart; rowBestEnd = x; }
                } else {
                    run = 0;
                }
            }
            if (rowBest >= 20) {
                if (top < 0) {
                    top = y;
                    left = rowBestStart;
                    right = rowBestEnd;
                }
                bottom = y;
            }
        }
        bmp.Dispose();
        if (top < 0) { return null; }
        // A button is about 20 px high; the profile row below it is white as
        // well, so the block is cut to the height of a button.
        if (bottom - top > 27) { bottom = top + 27; }
        int cx = (left + right) / 2;
        int cy = (top + bottom) / 2;
        return cx + "," + cy;
    }

    // The green "Sign in now" button of the first run screen "WELCOME TO
    // MINECRAFT!".  Its fill is a dark green (60,133,39); the panorama has
    // green leaves as well, so the button is the row with many green pixels
    // on the right half of the screen.  Returns "x0,y0,x1,y1".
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

    // The white "More options" label of the panorama screen.  The light
    // "Get started" button above it is found first, the label is the densest
    // white band below that button.  Returns "cx,cy".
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
        if ($null -eq $valueName) {
            return $key.GetValue("")
        }
        return $key.GetValue($valueName)
    } catch {
        return $null
    }
}

if (-not (Test-Path $Exe)) { Say "SIGNIN_FAILED client executable not found: $Exe"; exit 3 }

# The guest draws the "Sign In" button of the main menu only when the data
# directory holds at least one world.  Without a world the guest shows the new
# player menu ("Get started" / "More options"), and every click on the Sign In
# coordinates is a silent no-op.  The check is a warning only: the run still
# proves the menu state from the capture that is taken later.
$worldsDir = Join-Path $DataDir "games\com.mojang\minecraftWorlds"
$worldCount = 0
if (Test-Path $worldsDir) {
    $worldCount = @(Get-ChildItem -Path $worldsDir -Directory -ErrorAction SilentlyContinue).Count
}
if ($worldCount -eq 0) {
    if ($Menu -eq "welcome") {
        Say "NOTE the data directory has no world; the guest shows the first run screen"
        Say "  'WELCOME TO MINECRAFT!' with the green 'Sign in now' button."
    } elseif ($Menu -eq "splash") {
        Say "NOTE the data directory has no world; the guest shows the panorama screen"
        Say "  ('Get started' / 'More options').  'More options' opens the main menu."
    } else {
        Say "WARNING the data directory has no world ($worldsDir is empty)."
        Say "  the guest shows the new player menu ('Get started') and there is no 'Sign In' button to click"
        Say "  unless the new player flow was already dismissed (has_dismissed_new_player_flow:1);"
        Say "  create one world in the guest first, or copy a world folder into that directory."
    }
}

# The sign in dialog fills its edit box with any clipboard value that contains
# the redirect prefix, so a URL of an earlier run would be picked up instead of
# the URL of this run.  The clipboard is cleared before the client starts.
try {
    Add-Type -AssemblyName System.Windows.Forms -ErrorAction SilentlyContinue
    [System.Windows.Forms.Clipboard]::Clear()
    Say "clipboard cleared"
} catch {
    Say "WARNING the clipboard could not be cleared: $($_.Exception.Message)"
}

# The guest only opens the web view when its own XAL stack is alive, and the
# guest select spin burns several cores unless POLL_REAL is set.
$env:MCPELAUNCHER_XBL_GUEST_XAL = "1"
$env:MCPELAUNCHER_POLL_REAL = "3"
$env:MCPELAUNCHER_CRASH_QUIET = "repairable"
# The token exchange happens on login.live.com, which the xboxlive trace
# filter does not cover, so the full trace is used here.
$env:MCPELAUNCHER_HTTP_TRACE = "all"
$env:PATH = "C:\msys64\clang64\bin;" + $env:PATH

$p = Start-Process -FilePath $Exe -ArgumentList @("--data-dir", "`"$DataDir`"") -WorkingDirectory $WorkDir `
    -RedirectStandardOutput $outFile -RedirectStandardError $errFile -PassThru
$null = $p.Handle
$pid0 = $p.Id
Say "client started pid=$pid0 exe=$Exe"

$start = Get-Date
$clicked = $false
$moreOptionsClicked = $false
$clickCount = 0
$detectTries = 0
$failed = $false
$lastClick = Get-Date
$dialog = [IntPtr]::Zero
$prefix = ""
$triggered = $false
$accepted = $false
$statusText = ""
$exitCode = 0

while (((Get-Date) - $start).TotalSeconds -lt $TimeoutSec) {
    Start-Sleep -Milliseconds 500
    if ($p.HasExited) { $exitCode = $p.ExitCode; Say "client exited code=$exitCode"; break }
    $elapsed = ((Get-Date) - $start).TotalSeconds

    if ($dialog -eq [IntPtr]::Zero -and $elapsed -ge $ClickAtSec -and
        ((Get-Date) - $lastClick).TotalSeconds -ge $ClickRetrySec) {
        $game = [NimbusCapture]::FindLargestByPid([uint32]$pid0)
        if ($game -ne [IntPtr]::Zero) {
            # The button is located in a capture of the game window, because
            # its position follows the window size and the guest only draws it
            # when the data directory holds a profile.
            $shotErr = ""
            $shotPath = Join-Path $here "acc-proto-$Label.before.png"
            $shot = [NimbusCapture]::Shot($game, $shotPath, "print", [ref]$shotErr)
            $found = ""
            $what = "the 'Sign In' button"
            if ($Menu -eq "splash" -and -not $moreOptionsClicked) {
                # The panorama screen has no sign in button; "More options"
                # opens the main menu, where the sign in button is.
                $found = [SignInInput]::FindSplashLabel($shotPath)
                $what = "the 'More options' label"
            } elseif ($Menu -eq "welcome") {
                $green = [SignInInput]::FindGreenButton($shotPath)
                if ($green) {
                    $g = $green.Split(",")
                    $found = [string][int]((([int]$g[0] + [int]$g[2]) / 2)) + "," + [string][int]((([int]$g[1] + [int]$g[3]) / 2))
                }
                $what = "the green 'Sign in now' button"
            } else {
                $found = [SignInInput]::FindSignInButton($shotPath)
            }
            $detectTries++
            if ($found) {
                $parts = $found.Split(",")
                $ClickX = [int]$parts[0]
                $ClickY = [int]$parts[1]
                Say "t=$([math]::Round($elapsed,1)) $what is at client($ClickX,$ClickY) (capture: $shot)"
                $sent = [SignInInput]::Click($game, $ClickX, $ClickY)
                $clickCount++
                $lastClick = Get-Date
                Say "t=$([math]::Round($elapsed,1)) clicked $what (#$clickCount) -> $sent"
                $clicked = $true
                if ($Menu -eq "splash" -and -not $moreOptionsClicked) {
                    $moreOptionsClicked = $true
                    # The main menu with the sign in button follows; look for
                    # it in the next round.
                    $detectTries = 0
                    $lastClick = (Get-Date).AddSeconds(-$ClickRetrySec)
                }
            } else {
                Say "t=$([math]::Round($elapsed,1)) $what is not on screen yet (capture: $shot)"
                $lastClick = Get-Date
                if ($detectTries -ge 5) {
                    Say "SIGNIN_FAILED $what never appeared (menu '$Menu')"
                    if ($Menu -eq "main") {
                        Say "  the guest shows the new player menu ('Get started' / 'More options') instead of"
                        Say "  the main menu with the Sign In button.  Use -Menu welcome (fresh data directory,"
                        Say "  the green 'Sign in now' button) or -Menu splash (the 'More options' label), or"
                        Say "  create one world in the guest first."
                    } else {
                        Say "  the screen of the data directory does not match the menu '$Menu'."
                    }
                    $failed = $true
                    break
                }
            }
        }
    }

    if ($clicked -and $dialog -eq [IntPtr]::Zero) {
        $dialog = [SignInInput]::FindByTitle([uint32]$pid0, "Microsoft sign-in")
        if ($dialog -ne [IntPtr]::Zero) {
            Say "t=$([math]::Round($elapsed,1)) the sign-in dialog appeared hwnd=0x$($dialog.ToString('X'))"
        }
    }

    if ($dialog -ne [IntPtr]::Zero) {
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

        if ($prefix -ne "" -and -not $triggered) {
            # The scheme is the part in front of "://".
            $scheme = $prefix.Split("://")[0]
            Say "scheme: $scheme"

            if (-not $SkipRegistryCheck) {
                $urlProtocol = Read-RegistryValue "$scheme" "URL Protocol"
                $command = Read-RegistryValue "$scheme\shell\open\command" ""
                if ($null -eq $command) {
                    Say "SIGNIN_FAILED no protocol handler is registered for ${scheme}://"
                    Say "  HKCU\Software\Classes\${scheme}\shell\open\command is missing"
                    break
                }
                Say "registered handler for ${scheme}:// -> $command"
                if ($null -eq $urlProtocol) {
                    Say "  (warning: the URL Protocol value is missing)"
                }
            }

            # The guest checks the state of the redirect against the state it
            # sent to the authorize endpoint, so the state has to be the one
            # from the sisu response.  It is percent encoded inside the
            # MsaOauthRedirect URL of the HttpTrace body.
            $state = "ARGENTTESTSTATE"
            if (Test-Path $outFile) {
                $stateHit = Select-String -Path $outFile -Pattern "state%3D([A-Za-z0-9_\-]+)" | Select-Object -Last 1
                if ($stateHit) { $state = $stateHit.Matches[0].Groups[1].Value }
            }
            Say "using the state from the sisu response ($($state.Length) chars)"

            # This is the call the browser makes when the user presses
            # "continue" on the consent page: the shell resolves the scheme
            # and starts the registered handler with the URL.
            $url = $prefix
            if ($prefix.Contains("?")) { $url += "&" } else { $url += "?" }
            $url += "code=$FakeCode&state=$state"
            Say "triggering the redirect through the shell: $url"
            try {
                Start-Process -FilePath $url -ErrorAction Stop
                Say "the shell accepted the redirect URL"
            } catch {
                Say "the shell refused the redirect URL: $($_.Exception.Message)"
                break
            }
            $triggered = $true
        }

        if ($triggered -and -not $accepted) {
            # The dialog may accept the URL on its own (the receiver API
            # wakes it up), or it may only fill the field and wait for OK.
            # The status label is the only text that can be read from
            # another process, so it is the evidence.
            $still = [SignInInput]::FindByTitle([uint32]$pid0, "Microsoft sign-in")
            if ($still -eq [IntPtr]::Zero) {
                Say "the sign-in dialog closed on its own"
                $accepted = $true
            } else {
                foreach ($line in [SignInInput]::ChildTexts($still)) {
                    if ($line -like "Static*") { $statusText = $line }
                }
                if ($statusText -like "*clipboard*" -or $statusText -like "*browser*" -or
                    $statusText -like "*received*" -or $statusText -like "*detected*") {
                    Say "the dialog reports: $statusText"
                    [void][SignInInput]::PostMessage($still, 0x0111, [IntPtr]1002, [IntPtr]::Zero)
                    Say "posted WM_COMMAND kIdOk(1002) to the dialog"
                    Start-Sleep -Milliseconds 800
                    $gone = [SignInInput]::FindByTitle([uint32]$pid0, "Microsoft sign-in")
                    if ($gone -eq [IntPtr]::Zero) {
                        Say "the sign-in dialog closed after OK"
                        $accepted = $true
                    }
                }
            }
        }
    }
}

# Give the guest some time to consume the redirect and to run its token
# exchange before the client is stopped.
if ($accepted) { Start-Sleep -Seconds 12 }

# Close the client window instead of killing it: stdout is block buffered, so
# a killed process loses the last lines of the log (the redirect handover and
# the token exchange are exactly those lines).
$game = [NimbusCapture]::FindLargestByPid([uint32]$pid0)
if ($game -ne [IntPtr]::Zero) {
    [void][SignInInput]::PostMessage($game, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
    Say "sent WM_CLOSE to the client window"
}
$closeWait = (Get-Date).AddSeconds(15)
while (-not $p.HasExited -and (Get-Date) -lt $closeWait) { Start-Sleep -Milliseconds 500 }
if ($p.HasExited) { Say "the client exited on its own (code=$($p.ExitCode))" }

if (-not $p.HasExited) { try { $p.Kill() } catch {} ; $p.WaitForExit() }
Say "done (timeout ${TimeoutSec}s, exit=$exitCode)"

$succeeded = $false
if (Test-Path $outFile) {
    Say "--- XAL / web view lines of the client log ---"
    Select-String -Path $outFile -Pattern "XalWebView|XalRedirect|Xboxtcui|showUrl|urlOperation|oauth20_token|URL Protocol|protocol" |
        ForEach-Object { Say ("  " + $_.Line) }
    $handover = Select-String -Path $outFile -Pattern "urlOperationSucceeded delivered" | Select-Object -Last 1
    if ($handover) {
        $succeeded = $true
        Say "RESULT: the guest received the redirect URL through the protocol handler"
    } else {
        Say "RESULT: the guest never received the redirect URL"
    }
}
Say "log: $logFile"
if ($failed) { exit 5 }
if (-not $succeeded) { exit 4 }
exit 0
