# ARGENT - measure how the sign-in dialog reacts to messages sent from another
# process.
#
# The browser ends the sign-in on a page that redirects to a custom scheme
# (ms-xal-<scid>://auth?code=..&state=..).  Windows has no handler for that
# scheme, so the sign-in never returns to the client.  The fix is a protocol
# handler: the browser starts a second copy of the client with the redirect
# URL, and that copy has to get the URL into the copy that runs the game.
#
# This probe answers three questions about that hand-over, all of them from a
# process that is NOT the client:
#
#   1. is a WM_COMMAND posted to the dialog window dispatched by the dialog's
#      own message loop?  (The loop fetches with GetMessageW(&msg, hwnd=dialog,
#      0, 0), so only messages whose target window IS the dialog are picked up.)
#   2. is a BM_CLICK posted to the child "OK" button dispatched as well?
#   3. can the URL be carried by a message at all - does the dialog react to
#      WM_COPYDATA?
#
# The evidence is the dialog's status label: it is a STATIC control and its
# text can be read from another process.  The EDIT control cannot be read
# across a process boundary (GetWindowTextW returns an empty string for it),
# so it is never used as evidence here.
#
# Usage:
#   powershell -File emulator-dev/tools/acceptance/signin-dialog-ipc-probe.ps1 `
#              [-Label ipcprobe] [-Exe <exe>] [-TimeoutSec 90]

param(
    [string]$Label = "ipcprobe",
    [string]$Exe = "",
    [string]$WorkDir = "",
    [string]$DataDir = "",
    [int]$TimeoutSec = 90,
    [int]$ClickAtSec = 28,
    [int]$ClickX = 27,
    [int]$ClickY = 375,
    [string]$FakeUrl = ""
)

$ErrorActionPreference = 'Continue'
$here = $PSScriptRoot
$repoRoot = (Resolve-Path (Join-Path $here "..\..\..")).Path
if (-not $Exe)     { $Exe     = Join-Path $repoRoot "emulator-dev\build-stage5\client\mcpelauncher-client.exe" }
if (-not $WorkDir) { $WorkDir = Join-Path $repoRoot "emulator-dev\android-root\game" }
if (-not $DataDir) { $DataDir = Join-Path $repoRoot "emulator-dev\android-root\data-argent-ipcprobe" }

$outFile = Join-Path $here "acc-ipc-$Label.out.txt"
$errFile = Join-Path $here "acc-ipc-$Label.err.txt"
$logFile = Join-Path $here "acc-ipc-$Label.log.txt"
foreach ($f in @($outFile, $errFile, $logFile)) { if (Test-Path $f) { Remove-Item $f -Force } }

Add-Type -AssemblyName System.Drawing
try {
    Add-Type -Path (Join-Path $here "nimbus-capture.cs") -ReferencedAssemblies "System.Drawing" -ErrorAction Stop
} catch {
    Write-Host "IPCPROBE_FAILED capture helper does not compile: $($_.Exception.Message)"
    exit 3
}

if (-not ("IpcProbe" -as [type])) {
Add-Type @'
using System;
using System.Runtime.InteropServices;
using System.Text;

public static class IpcProbe {
    public delegate bool EnumProc(IntPtr h, IntPtr l);

    [StructLayout(LayoutKind.Sequential)]
    public struct COPYDATASTRUCT {
        public IntPtr dwData;
        public IntPtr dwDataSize;
        public IntPtr lpData;
    }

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
    public static extern bool PostMessage(IntPtr h, uint msg, IntPtr wp, ref COPYDATASTRUCT cds);
    [DllImport("user32.dll", SetLastError = true)]
    public static extern IntPtr SendMessageTimeoutW(IntPtr h, uint msg, IntPtr wp, ref COPYDATASTRUCT cds,
                                                   uint flags, uint timeout, out IntPtr result);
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

    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X; public int Y; }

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

    // Handle of the child window of `parent` whose class and text match.
    public static IntPtr FindChild(IntPtr parent, string cls, string text) {
        IntPtr found = IntPtr.Zero;
        EnumChildWindows(parent, delegate(IntPtr h, IntPtr l) {
            if (ClassName(h) == cls && Text(h) == text) { found = h; return false; }
            return true;
        }, IntPtr.Zero);
        return found;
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

# The status label is the only text of the dialog that can be read from
# another process.  The dialog has two STATIC controls: the instructions
# (created first) and the status (created third).  The status is picked by
# position, because the instructions text is a long multi line string that
# would otherwise be mistaken for the status.
function Get-Status([IntPtr]$dialog) {
    if ($dialog -eq [IntPtr]::Zero) { return "<no dialog>" }
    $statics = @()
    foreach ($line in [IpcProbe]::ChildTexts($dialog)) {
        if ($line -like "Static*") {
            $parts = $line -split "`t", 2
            if ($parts.Count -eq 2) { $statics += ,$parts[1] }
        }
    }
    if ($statics.Count -ge 2) { return $statics[1] }
    if ($statics.Count -eq 1) { return $statics[0] }
    return "<no status control>"
}

# True when the dialog window is still on screen.
function Test-DialogAlive([uint32]$targetPid) {
    return ([IpcProbe]::FindByTitle($targetPid, "Microsoft sign-in") -ne [IntPtr]::Zero)
}

if (-not (Test-Path $Exe)) { Say "IPCPROBE_FAILED client executable not found: $Exe"; exit 3 }

# The guest only opens the web view when its own XAL stack is alive, and the
# guest select spin burns several cores unless POLL_REAL is set.
$env:MCPELAUNCHER_XBL_GUEST_XAL = "1"
$env:MCPELAUNCHER_POLL_REAL = "3"
$env:MCPELAUNCHER_CRASH_QUIET = "repairable"
$env:MCPELAUNCHER_HTTP_TRACE = ""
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
$url = $FakeUrl

while (((Get-Date) - $start).TotalSeconds -lt $TimeoutSec) {
    Start-Sleep -Milliseconds 500
    if ($p.HasExited) { Say "client exited code=$($p.ExitCode)"; break }
    $elapsed = ((Get-Date) - $start).TotalSeconds

    if (-not $clicked -and $elapsed -ge $ClickAtSec) {
        $game = [NimbusCapture]::FindLargestByPid([uint32]$pid0)
        if ($game -ne [IntPtr]::Zero) {
            $sent = [IpcProbe]::Click($game, $ClickX, $ClickY)
            Say "t=$([math]::Round($elapsed,1)) clicked Sign In -> $sent"
            $clicked = $true
        }
    }

    if ($clicked -and $dialog -eq [IntPtr]::Zero) {
        $dialog = [IpcProbe]::FindByTitle([uint32]$pid0, "Microsoft sign-in")
        if ($dialog -ne [IntPtr]::Zero) {
            Say "t=$([math]::Round($elapsed,1)) the sign-in dialog appeared hwnd=0x$($dialog.ToString('X'))"
            Say "  class: $([IpcProbe]::ClassName($dialog))"
            foreach ($line in [IpcProbe]::ChildTexts($dialog)) { Say "  child: $line" }
        }
    }

    if ($dialog -ne [IntPtr]::Zero -and $prefix -eq "" -and (Test-Path $outFile)) {
        $hit = Select-String -Path $outFile -Pattern "waiting for a redirect URL that starts with: (.*)$" |
               Select-Object -Last 1
        if ($hit) { $prefix = $hit.Matches[0].Groups[1].Value.Trim() }
    }

    if ($dialog -ne [IntPtr]::Zero -and $prefix -ne "" -and $url -eq "") {
        # The redirect prefix is printed by the web view.
        $url = "$prefix`?code=ARGTESTCODE&state=ARGENTTESTSTATE"
        Say "using the synthetic redirect URL: $url"
    }

    if ($dialog -ne [IntPtr]::Zero -and $url -ne "") { break }
}

if ($dialog -eq [IntPtr]::Zero) {
    Say "IPCPROBE_FAILED the sign-in dialog never appeared"
    try { $p.Kill() } catch {}
    exit 4
}
if ($prefix -eq "") {
    Say "IPCPROBE_FAILED the redirect prefix was not printed (the web view never started)"
    try { $p.Kill() } catch {}
    exit 4
}

$results = @{}

# The clipboard is emptied first: the dialog polls it every 500 ms and would
# otherwise fill the field in the middle of a measurement and change what the
# next phase means.  Set-Clipboard rejects an empty string, so a single space
# is used - it is trimmed away by the dialog and matches no prefix.
Set-Clipboard -Value " "
Start-Sleep -Milliseconds 700

# ---------------------------------------------------------------------------
# Phase A - WM_COPYDATA with the URL: can a message carry the URL at all?
# The EDIT is empty and the clipboard holds no URL, so the only way the
# status can change is that the message was dispatched and handled.
# ---------------------------------------------------------------------------
Say "--- phase A: WM_COPYDATA with the URL to the dialog ---"
$before = Get-Status $dialog
Say "status before: $before"
if ($url -ne "") {
    $bytes = [System.Text.Encoding]::Unicode.GetBytes($url + "`0")
    $mem = [System.Runtime.InteropServices.Marshal]::AllocHGlobal($bytes.Length)
    try {
        [System.Runtime.InteropServices.Marshal]::Copy($bytes, 0, $mem, $bytes.Length)
        $cds = New-Object IpcProbe+COPYDATASTRUCT
        $cds.dwData = [IntPtr]1
        $cds.dwDataSize = [IntPtr]$bytes.Length
        $cds.lpData = $mem
        # SendMessageTimeoutW is used instead of PostMessage: the system
        # marshals WM_COPYDATA into the target process for both, but only the
        # synchronous call tells us whether the message was delivered at all.
        $cdsResult = [IntPtr]::Zero
        $ret = [IpcProbe]::SendMessageTimeoutW($dialog, 0x004A, [IntPtr]::Zero, [ref]$cds,
                                               0x0002, 3000, [ref]$cdsResult)  # SMTO_ABORTIFHUNG
        Say "sent WM_COPYDATA (0x004A) to the dialog: returned $ret"
    } finally {
        [System.Runtime.InteropServices.Marshal]::FreeHGlobal($mem)
    }
    Start-Sleep -Milliseconds 1200
    if (Test-DialogAlive([uint32]$pid0)) {
        $after = Get-Status $dialog
        Say "status after:  $after"
        $results["A WM_COPYDATA"] = if ($after -eq $before) { "no reaction" } else { "status changed: $after" }
        if ($after -eq $before) {
            Say "=> the dialog did NOT react to WM_COPYDATA (the URL is not carried by it)"
        } else {
            Say "=> the dialog reacted to WM_COPYDATA"
        }
    } else {
        Say "=> the dialog closed after WM_COPYDATA"
        $results["A WM_COPYDATA"] = "dialog closed"
    }
}

# ---------------------------------------------------------------------------
# Phase B - BM_CLICK to the child "OK" button.  The EDIT is empty, so if the
# button is dispatched the dialog answers with "Please paste the final URL
# first." - a status change proves the dispatch, no change means the message
# was dropped by the dialog's GetMessageW(hwnd=dialog) filter.
# ---------------------------------------------------------------------------
Say "--- phase B: BM_CLICK to the child OK button ---"
$before = Get-Status $dialog
$okButton = [IpcProbe]::FindChild($dialog, "Button", "OK")
Say "the child OK button is 0x$($okButton.ToString('X'))"
if ($okButton -ne [IntPtr]::Zero) {
    [void][IpcProbe]::PostMessage($okButton, 0x00F5, [IntPtr]::Zero, [IntPtr]::Zero)  # BM_CLICK
    Say "posted BM_CLICK (0x00F5) to the child OK button"
    Start-Sleep -Milliseconds 1200
    if (Test-DialogAlive([uint32]$pid0)) {
        $after = Get-Status $dialog
        Say "status after BM_CLICK: $after"
        $results["B BM_CLICK"] = if ($after -eq $before) { "no reaction" } else { "status changed: $after" }
        if ($after -eq $before) {
            Say "=> BM_CLICK to the child button was NOT dispatched"
        } else {
            Say "=> BM_CLICK to the child button WAS dispatched"
        }
    } else {
        Say "=> the dialog closed after BM_CLICK"
        $results["B BM_CLICK"] = "dialog closed"
    }
}

# ---------------------------------------------------------------------------
# Phase C - WM_COMMAND kIdPaste to the dialog.  The clipboard holds the
# expected URL, so the handler answers with its own message if (and only if)
# the command was dispatched - and the field ends up holding the URL, which
# is what the OK button needs.
# ---------------------------------------------------------------------------
Say "--- phase C: WM_COMMAND kIdPaste (1001) to the dialog ---"
Set-Clipboard -Value $url
Start-Sleep -Milliseconds 700
$before = Get-Status $dialog
[void][IpcProbe]::PostMessage($dialog, 0x0111, [IntPtr]1001, [IntPtr]::Zero)  # WM_COMMAND kIdPaste
Say "posted WM_COMMAND kIdPaste (1001) to the dialog"
Start-Sleep -Milliseconds 1200
if (Test-DialogAlive([uint32]$pid0)) {
    $after = Get-Status $dialog
    Say "status after kIdPaste: $after"
    $results["C WM_COMMAND kIdPaste"] = if ($after -eq $before) { "no reaction" } else { "status changed: $after" }
    if ($after -eq $before) {
        Say "=> WM_COMMAND to the dialog was NOT dispatched"
    } else {
        Say "=> WM_COMMAND to the dialog WAS dispatched"
    }
} else {
    Say "=> the dialog closed after kIdPaste"
    $results["C WM_COMMAND kIdPaste"] = "dialog closed"
}

# ---------------------------------------------------------------------------
# Phase D - the clipboard poll of the dialog.  The field already holds the
# URL from phase C, and the poll only fills an EMPTY field, so nothing may
# change here.
# ---------------------------------------------------------------------------
Say "--- phase D: the clipboard poll of the dialog ---"
Start-Sleep -Milliseconds 1500
if (Test-DialogAlive([uint32]$pid0)) {
    $after = Get-Status $dialog
    Say "status after the clipboard poll: $after"
    $results["D clipboard poll"] = $after
} else {
    Say "=> the dialog closed on its own after the clipboard poll"
    $results["D clipboard poll"] = "dialog closed"
}

# ---------------------------------------------------------------------------
# Phase E - WM_COMMAND kIdOk to the dialog: does the dialog close?
# ---------------------------------------------------------------------------
Say "--- phase E: WM_COMMAND kIdOk (1002) to the dialog ---"
[void][IpcProbe]::PostMessage($dialog, 0x0111, [IntPtr]1002, [IntPtr]::Zero)
Say "posted WM_COMMAND kIdOk (1002) to the dialog"
Start-Sleep -Milliseconds 1500
$gone = [IpcProbe]::FindByTitle([uint32]$pid0, "Microsoft sign-in")
if ($gone -eq [IntPtr]::Zero) {
    Say "=> the dialog closed after kIdOk"
    $results["E WM_COMMAND kIdOk"] = "closed"
} else {
    Say "=> the dialog is still open, status: $(Get-Status $gone)"
    $results["E WM_COMMAND kIdOk"] = "open"
}

# Close the client window instead of killing it: stdout is block buffered, so
# a killed process loses the last lines of the log.
$game = [NimbusCapture]::FindLargestByPid([uint32]$pid0)
if ($game -ne [IntPtr]::Zero) {
    [void][IpcProbe]::PostMessage($game, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
    Say "sent WM_CLOSE to the client window"
}
$closeWait = (Get-Date).AddSeconds(15)
while (-not $p.HasExited -and (Get-Date) -lt $closeWait) { Start-Sleep -Milliseconds 500 }
if (-not $p.HasExited) { try { $p.Kill() } catch {} ; $p.WaitForExit() }
Say "done"

Say "--- results ---"
foreach ($k in @("A WM_COPYDATA", "B BM_CLICK", "C WM_COMMAND kIdPaste", "D clipboard poll", "E WM_COMMAND kIdOk")) {
    Say ("  {0,-24} {1}" -f $k, $results[$k])
}
Say "log: $logFile"
exit 0
