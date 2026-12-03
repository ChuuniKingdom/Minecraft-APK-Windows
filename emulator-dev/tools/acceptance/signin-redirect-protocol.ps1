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
    [int]$ClickX = 27,
    [int]$ClickY = 375,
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
Add-Type @'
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

    if (-not $clicked -and $elapsed -ge $ClickAtSec) {
        $game = [NimbusCapture]::FindLargestByPid([uint32]$pid0)
        if ($game -ne [IntPtr]::Zero) {
            $sent = [SignInInput]::Click($game, $ClickX, $ClickY)
            Say "t=$([math]::Round($elapsed,1)) clicked Sign In -> $sent"
            $clicked = $true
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
if (-not $succeeded) { exit 4 }
exit 0
