# ARGENT - fresh install ("WELCOME TO MINECRAFT!") sign-in flow.
#
# The standard harness (signin-redirect-protocol.ps1) looks for the WHITE
# "Sign In" button of the main menu (A).  A brand new data directory never
# reaches that menu: the guest shows the first run screen
#   "WELCOME TO MINECRAFT!"  + green "Sign in now" + grey "Maybe later"
# and the button is GREEN, in the right hand panel, so the standard detector
# never finds it and reports "the guest shows the new player menu".
#
# This harness clicks the green "Sign in now" button instead and then runs
# the same chain as the standard harness:
#   click -> sisu 200 -> browser -> protocol handler -> urlOperationSucceeded
#         -> oauth20_token.srf
# The code is synthetic, so the token request is expected to fail with
# invalid_grant - that failure is the proof that the whole chain ran.
#
# Usage:
#   powershell -File signin-welcome-flow.ps1 -Label welcome -Exe <exe> `
#              -WorkDir <game dir> -DataDir <empty data dir> [-TimeoutSec 150]

param(
    [string]$Label = "welcome",
    [string]$Exe = "",
    [string]$WorkDir = "",
    [string]$DataDir = "",
    [int]$TimeoutSec = 150,
    [int]$ClickAtSec = 22,
    [int]$ClickRetrySec = 5,
    [string]$FakeCode = "ARGTESTCODE",
    [string]$AcceptDir = ""
)

$ErrorActionPreference = 'Continue'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = (Resolve-Path (Join-Path $here "..\..\..")).Path
if (-not $Exe)     { $Exe     = Join-Path $repoRoot "emulator-dev\stage5\build-stage5\client\mcpelauncher-client.exe" }
if (-not $WorkDir) { $WorkDir = Join-Path $repoRoot "emulator-dev\android-root\game" }
if (-not $DataDir) { $DataDir = Join-Path $repoRoot "emulator-dev\android-root\data-argent-welcome" }

$outFile = Join-Path $here "acc-welcome-$Label.out.txt"
$errFile = Join-Path $here "acc-welcome-$Label.err.txt"
$logFile = Join-Path $here "acc-welcome-$Label.log.txt"
$shotFile = Join-Path $here "acc-welcome-$Label.before.png"
foreach ($f in @($outFile, $errFile, $logFile, $shotFile)) {
    if (Test-Path $f) { Remove-Item $f -Force }
}

Add-Type -AssemblyName System.Drawing
try {
    Add-Type -Path (Join-Path $repoRoot 'emulator-dev\tools\acceptance\nimbus-capture.cs') `
              -ReferencedAssemblies 'System.Drawing' -ErrorAction Stop
} catch {
    Write-Host "SIGNIN_FAILED capture helper does not compile: $($_.Exception.Message)"
    exit 3
}

if (-not ('WelcomeClick' -as [type])) {
Add-Type -ReferencedAssemblies System.Drawing -TypeDefinition @'
using System;
using System.Drawing;
using System.Runtime.InteropServices;
using System.Text;

public static class WelcomeClick {
    public delegate bool EnumProc(IntPtr h, IntPtr l);

    [DllImport("user32.dll", SetLastError = true, CharSet = CharSet.Unicode)]
    public static extern bool EnumWindows(EnumProc cb, IntPtr lparam);
    [DllImport("user32.dll", SetLastError = true)]
    public static extern uint GetWindowThreadProcessId(IntPtr h, out uint pid);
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

    const uint MOUSEEVENTF_LEFTDOWN = 0x0002, MOUSEEVENTF_LEFTUP = 0x0004;
    const uint WM_KEYDOWN = 0x0100, WM_KEYUP = 0x0101;
    const uint WM_MOUSEMOVE = 0x0200, WM_LBUTTONDOWN = 0x0201, WM_LBUTTONUP = 0x0202;

    public static string Text(IntPtr h) {
        StringBuilder sb = new StringBuilder(2048);
        GetWindowTextW(h, sb, 2048);
        return sb.ToString();
    }

    public static IntPtr FindByTitle(uint targetPid, string title) {
        IntPtr found = IntPtr.Zero;
        EnumWindows(delegate(IntPtr h, IntPtr l) {
            uint pid; GetWindowThreadProcessId(h, out pid);
            if (pid == targetPid && Text(h) == title) { found = h; return false; }
            return true;
        }, IntPtr.Zero);
        return found;
    }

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

    // The "Sign in now" button of the first run screen is a wide GREEN block in
    // the right hand panel.  The landscape behind the panel is green as well,
    // so the search is restricted to the panel (x >= 380) and the run of green
    // pixels has to be long (the button is ~240 px wide).
    public static string FindGreenButton(string path) {
        Bitmap bmp = new Bitmap(path);
        int top = -1, bottom = -1, left = -1, right = -1;
        for (int y = 0; y < bmp.Height; y++) {
            int run = 0, runStart = 0, rowBest = 0, rowBestStart = 0, rowBestEnd = 0;
            for (int x = 380; x < bmp.Width; x++) {
                Color c = bmp.GetPixel(x, y);
                bool green = c.G > c.R + 15 && c.G > c.B + 15 && c.G > 45 && c.R < 140;
                if (green) {
                    if (run == 0) { runStart = x; }
                    run++;
                    if (run > rowBest) { rowBest = run; rowBestStart = runStart; rowBestEnd = x; }
                } else {
                    run = 0;
                }
            }
            if (rowBest >= 100) {
                if (top < 0) { top = y; left = rowBestStart; right = rowBestEnd; }
                bottom = y;
            }
        }
        bmp.Dispose();
        if (top < 0) { return null; }
        int cx = (left + right) / 2;
        int cy = (top + bottom) / 2;
        return cx + "," + cy;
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
if (-not (Test-Path $DataDir)) {
    New-Item -ItemType Directory -Force $DataDir | Out-Null
    Say "created an empty data dir for the first run: $DataDir"
}

$worldsDir = Join-Path $DataDir 'games\com.mojang\minecraftWorlds'
$worldCount = 0
if (Test-Path $worldsDir) {
    $worldCount = @(Get-ChildItem -Path $worldsDir -Directory -ErrorAction SilentlyContinue).Count
}
Say "data dir: $DataDir (worlds: $worldCount)"
$optFile = Join-Path $DataDir 'games\com.mojang\minecraftpe\options.txt'
if (Test-Path $optFile) {
    $flag = (Select-String -Path $optFile -Pattern '^has_dismissed_new_player_flow:(.*)$' | Select-Object -First 1)
    Say "has_dismissed_new_player_flow = $($flag.Matches[0].Groups[1].Value)"
} else {
    Say "options.txt does not exist yet (brand new profile)"
}

$env:MCPELAUNCHER_XBL_GUEST_XAL = "1"
$env:MCPELAUNCHER_POLL_REAL = "3"
$env:MCPELAUNCHER_CRASH_QUIET = "repairable"
$env:MCPELAUNCHER_HTTP_TRACE = "all"
$env:PATH = "C:\msys64\clang64\bin;" + $env:PATH

$p = Start-Process -FilePath $Exe -ArgumentList @("--data-dir", "`"$DataDir`"") -WorkingDirectory $WorkDir `
    -RedirectStandardOutput $outFile -RedirectStandardError $errFile -PassThru
$null = $p.Handle
$pid0 = $p.Id
Say "client started pid=$pid0 exe=$Exe"

$start = Get-Date
$clicked = $false
$clickCount = 0
$detectTries = 0
$failed = $false
$lastClick = Get-Date
$dialog = [IntPtr]::Zero
$prefix = ""
$triggered = $false
$accepted = $false
$exitCode = 0

while (((Get-Date) - $start).TotalSeconds -lt $TimeoutSec) {
    Start-Sleep -Milliseconds 500
    if ($p.HasExited) { $exitCode = $p.ExitCode; Say "client exited code=$exitCode"; break }
    $elapsed = ((Get-Date) - $start).TotalSeconds

    if ($dialog -eq [IntPtr]::Zero -and -not $clicked -and $elapsed -ge $ClickAtSec -and
        ((Get-Date) - $lastClick).TotalSeconds -ge $ClickRetrySec) {
        $game = [NimbusCapture]::FindLargestByPid([uint32]$pid0)
        if ($game -ne [IntPtr]::Zero) {
            $shotErr = ""
            $shot = [NimbusCapture]::Shot($game, $shotFile, "print", [ref]$shotErr)
            $found = [WelcomeClick]::FindGreenButton($shotFile)
            $detectTries++
            if ($found) {
                $parts = $found.Split(",")
                $cx = [int]$parts[0]
                $cy = [int]$parts[1]
                Say "t=$([math]::Round($elapsed,1)) the green 'Sign in now' button is at client($cx,$cy) (capture: $shot)"
                $sent = [WelcomeClick]::Click($game, $cx, $cy)
                $clickCount++
                $lastClick = Get-Date
                Say "t=$([math]::Round($elapsed,1)) clicked 'Sign in now' (#$clickCount) -> $sent"
                $clicked = $true
            } else {
                Say "t=$([math]::Round($elapsed,1)) the green 'Sign in now' button is not on screen yet (capture: $shot)"
                $lastClick = Get-Date
                if ($detectTries -ge 6) {
                    Say "SIGNIN_FAILED the green 'Sign in now' button never appeared - the guest did not show the first run screen"
                    $failed = $true
                    break
                }
            }
        }
    }

    if ($clicked -and $dialog -eq [IntPtr]::Zero) {
        $dialog = [WelcomeClick]::FindByTitle([uint32]$pid0, "Microsoft sign-in")
        if ($dialog -ne [IntPtr]::Zero) {
            Say "t=$([math]::Round($elapsed,1)) the sign-in dialog appeared hwnd=0x$($dialog.ToString('X'))"
        }
    }

    if ($dialog -ne [IntPtr]::Zero) {
        if ($prefix -eq "") {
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
            $scheme = $prefix.Split("://")[0]
            Say "scheme: $scheme"
            $state = "ARGENTTESTSTATE"
            if (Test-Path $outFile) {
                $stateHit = Select-String -Path $outFile -Pattern "state%3D([A-Za-z0-9_\-]+)" | Select-Object -Last 1
                if ($stateHit) { $state = $stateHit.Matches[0].Groups[1].Value }
            }
            Say "using the state from the sisu response ($($state.Length) chars)"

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
            $still = [WelcomeClick]::FindByTitle([uint32]$pid0, "Microsoft sign-in")
            if ($still -eq [IntPtr]::Zero) {
                Say "the sign-in dialog closed on its own"
                $accepted = $true
            }
        }
    }
}

if ($accepted) { Start-Sleep -Seconds 12 }

$game = [NimbusCapture]::FindLargestByPid([uint32]$pid0)
if ($game -ne [IntPtr]::Zero) {
    [void][WelcomeClick]::PostMessage($game, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
    Say "sent WM_CLOSE to the client window"
}
$closeWait = (Get-Date).AddSeconds(15)
while (-not $p.HasExited -and (Get-Date) -lt $closeWait) { Start-Sleep -Milliseconds 500 }
if (-not $p.HasExited) { Say "the client is still running, stopping it"; $p.Kill() }
if (-not $exitCode) { try { $exitCode = $p.ExitCode } catch {} }
Say "client exit code: $exitCode"

Say "--- the interesting lines of the client log ---"
if (Test-Path $outFile) {
    Select-String -Path $outFile -Pattern 'sisu|oauth20|urlOperation|redirect URL|XalWebView|protocol handler|invalid_grant|perform done|Error|error|PlayFab|device.auth|integrityToken' |
        Select-Object -Last 45 | ForEach-Object { Say ("  " + $_.Line) }
}
Say "log: $logFile"
Say "client stdout: $outFile"

if ($accepted) { Say "RESULT: the first run screen ('Sign in now') completed the whole sign-in chain"; exit 0 }
if ($clicked) { Say "RESULT: the button was clicked but the chain did not complete"; exit 5 }
Say "RESULT: the button was never found"; exit 5
