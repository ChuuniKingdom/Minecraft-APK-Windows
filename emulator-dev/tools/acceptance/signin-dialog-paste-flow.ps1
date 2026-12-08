# ARGENT - drive the Windows XAL sign-in dialog through its "Paste from clipboard" button.
#
# This is the human-faithful variant of signin-dialog-flow.ps1: instead of
# waiting for the dialog's clipboard timer to fill the URL field on its own,
# the script clicks the "Paste from clipboard" button and then reads back what
# the dialog says.  That distinguishes three failures that look identical from
# the outside:
#
#   * the clipboard does not contain any text          -> the dialog cannot read
#     the clipboard at all,
#   * pasted text does not look like the expected URL  -> the clipboard holds
#     something else than the redirect URL,
#   * URL pasted from the clipboard                     -> the clipboard path
#     works and only the automatic poll is broken.
#
# The URL is synthetic, so the guest's token exchange fails afterwards - the
# point of the test is the host chain: browser -> dialog -> guest callback.
#
# Usage:
#   powershell -File emulator-dev/tools/acceptance/signin-dialog-paste-flow.ps1 `
#              [-Label signinpaste] [-Exe <exe>] [-TimeoutSec 90]

param(
    [string]$Label = "signinpaste",
    [string]$Exe = "",
    [string]$WorkDir = "",
    [string]$DataDir = "",
    [int]$TimeoutSec = 90,
    [int]$ClickAtSec = 28,
    [int]$ClickX = 27,
    [int]$ClickY = 375,
    [string]$FakeCode = "ARGTESTCODE"
)

$ErrorActionPreference = 'Continue'
$here = $PSScriptRoot
$repoRoot = (Resolve-Path (Join-Path $here "..\..\..")).Path
if (-not $Exe)     { $Exe     = Join-Path $repoRoot "emulator-dev\stage5\build-stage5\client\mcpelauncher-client.exe" }
if (-not $WorkDir) { $WorkDir = Join-Path $repoRoot "emulator-dev\android-root\game" }
if (-not $DataDir) { $DataDir = Join-Path $repoRoot "emulator-dev\android-root\data-argent-signin" }

$outFile = Join-Path $here "acc-paste-$Label.out.txt"
$errFile = Join-Path $here "acc-paste-$Label.err.txt"
$logFile = Join-Path $here "acc-paste-$Label.log.txt"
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
    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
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
$pasted = $false
$okClicked = $false
$statusText = ""
$editText = ""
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

        if ($prefix -ne "" -and -not $pasted) {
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

            # The dialog polls the clipboard, so putting the URL there is
            # exactly what a Ctrl+C in the browser would do.
            $url = $prefix
            if ($prefix.Contains("?")) { $url += "&" } else { $url += "?" }
            $url += "code=$FakeCode&state=$state"
            try {
                [System.Windows.Forms.Clipboard]::SetText($url)
            } catch {
                Say "clipboard write failed: $($_.Exception.Message)"
            }
            Say "clipboard now holds a synthetic redirect URL ($($url.Length) chars)"

            # Then press the dialog's own "Paste from clipboard" button, which
            # is what a human does after copying the address in the browser.
            # The command is posted to the dialog itself (WM_COMMAND with the
            # button id), because a BM_CLICK on the child button is not
            # picked up by the dialog's own message loop.
            [void][SignInInput]::PostMessage($dialog, 0x0111, [IntPtr]1001, [IntPtr]::Zero)
            Say "posted WM_COMMAND kIdPaste(1001) to the dialog"
            Start-Sleep -Milliseconds 800
            foreach ($line in [SignInInput]::ChildTexts($dialog)) {
                Say "  dialog child: $line"
                if ($line -like "Static*") { $statusText = $line }
            }
            $pasted = $true
        }

        if ($pasted -and -not $okClicked) {
            # GetWindowText does not work across processes for EDIT controls,
            # so the field cannot be read back: the dialog's own status label
            # is the evidence that the paste worked.
            if ($statusText -like "*URL pasted from the clipboard*") {
                Say "the dialog accepted the clipboard URL: $statusText"
                $shot = Join-Path $here "acc-paste-$Label.dialog.png"
                $e = ""
                $m = [NimbusCapture]::Shot($dialog, $shot, "print", [ref]$e)
                Say "dialog capture -> $(Split-Path -Leaf $shot) $m"
                [void][SignInInput]::PostMessage($dialog, 0x0111, [IntPtr]1002, [IntPtr]::Zero)
                Say "posted WM_COMMAND kIdOk(1002) to the dialog"
                Start-Sleep -Milliseconds 800
                $still = [SignInInput]::FindByTitle([uint32]$pid0, "Microsoft sign-in")
                if ($still -eq [IntPtr]::Zero) {
                    Say "the sign-in dialog closed after OK"
                } else {
                    Say "the sign-in dialog is still open after OK; it says:"
                    foreach ($line in [SignInInput]::ChildTexts($still)) {
                        Say "  dialog child: $line"
                    }
                }
                $okClicked = $true
                break
            } elseif ($statusText -like "*does not contain any text*" -or
                      $statusText -like "*does not look like the expected URL*") {
                Say "the dialog rejected the clipboard content: $statusText"
                break
            }
        }
    }
}

# Give the guest some time to consume the redirect and to run its token
# exchange before the client is stopped.
if ($okClicked) { Start-Sleep -Seconds 12 }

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

if (Test-Path $outFile) {
    Say "--- XAL / web view lines of the client log ---"
    Select-String -Path $outFile -Pattern "XalWebView|Xboxtcui|showUrl|urlOperation|oauth20_token" |
        ForEach-Object { Say ("  " + $_.Line) }
}
Say "log: $logFile"
if (-not $okClicked) { exit 4 }
exit 0
