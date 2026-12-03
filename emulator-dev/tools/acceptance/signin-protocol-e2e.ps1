# ARGENT - drive the Windows sign-in to the point where the browser hands the
# redirect URL back, and prove that the hand-over works.
#
# Why this script exists: the fixed click coordinates that the earlier
# harnesses use do not match every screen the guest shows.  Which screen the
# guest shows depends on the data dir, not on the build:
#
#   * options.txt has `has_dismissed_new_player_flow:1`  -> main menu (A)
#     ("Play / Settings / Marketplace" + "Sign In" in the lower left corner)
#   * options.txt has `has_dismissed_new_player_flow:0`  -> welcome panel (B)
#     ("WELCOME TO MINECRAFT!" + a green "Sign in now" button)
#
# Clicking the (A) coordinate on the (B) screen - or the other way round - hits
# the artwork, the guest stays on /first-time-sign-in and the XAL flow never
# starts (no sisu request, no browser, no dialog).  Three runs failed that way
# before this script existed.
#
# Both screens also contain a *green* button, but they mean different things:
# on (B) it is "Sign in now", on (A) it is "Play" - and clicking "Play" opens
# the world creation screen, where there is no sign-in at all.  So the click
# strategy follows the flag in options.txt, never the colour of a button.
#
# So this script:
#
#   1. prepares the data dir itself: a copy of emulator-dev/android-root/data
#      (the (A) main menu state, `has_dismissed_new_player_flow:1`),
#   2. reads the flag out of the data dir it actually uses and picks the
#      matching strategy: the green "Sign in now" button of the welcome panel
#      is detected by colour, and on the main menu the lower-left candidates
#      are tried one by one until the guest issues the sisu request,
#   3. waits for the "Microsoft sign-in" dialog, reads the redirect prefix
#      from the client log, checks the protocol handler in the registry and
#      triggers the redirect through the shell - the same call the browser
#      makes when the user presses "continue" on the consent page,
#   4. verifies the four stages and the cleanup: handler registered -> shell
#      redirect reaches the client -> the dialog accepts the URL -> the guest
#      posts to login.live.com, and the registry key is gone afterwards.
#
# The code is synthetic, so the token request is expected to fail with
# invalid_grant - that failure is the proof that the whole chain ran.
#
# How the redirect is handed back to the client:
#   "shell"  - Start-Process <ms-xal url>, the same call the shell makes when
#              something hands it a custom scheme url.
#   "chrome" - a headed Chrome navigates to the url from a page.  This is what
#              the user does when they press "continue" on the Microsoft
#              consent page, so it is the only mode that reproduces the real
#              browser hand-over (Chrome has its own external protocol layer).
#
# Usage:
#   powershell -File emulator-dev/tools/acceptance/signin-protocol-e2e.ps1 `
#              [-Label signinproto] [-Exe <exe>] [-TimeoutSec 150] [-KeepData] `
#              [-Trigger shell|chrome] [-Chrome <chrome.exe>]

param(
    [string]$Label = "signinproto",
    [string]$Exe = "",
    [string]$WorkDir = "",
    [string]$DataDir = "",
    [string]$GameDir = "",
    [int]$TimeoutSec = 150,
    [int]$ClickAtSec = 30,
    # How long the client stays alive after the redirect was accepted.  The
    # guest still has to exchange the code, get the user token from sisu and
    # attach the account to the menu; a run that is closed right after the
    # hand-over measures only half of the sign-in.
    [int]$PostAcceptSec = 45,
    [string]$FakeCode = "ARGTESTCODE",
    [ValidateSet("shell", "chrome")]
    [string]$Trigger = "shell",
    [string]$Chrome = "C:\Program Files\Google\Chrome\Application\chrome.exe",
    [switch]$KeepData
)

$ErrorActionPreference = 'Continue'
$here = $PSScriptRoot
$repoRoot = (Resolve-Path (Join-Path $here "..\..\..")).Path
if (-not $Exe)     { $Exe     = Join-Path $repoRoot "emulator-dev\stage5\build-stage5\client\mcpelauncher-client.exe" }
if (-not $WorkDir) { $WorkDir = Join-Path $repoRoot "emulator-dev\android-root\game" }

$outFile = Join-Path $here "acc-p2-$Label.out.txt"
$errFile = Join-Path $here "acc-p2-$Label.err.txt"
$logFile = Join-Path $here "acc-p2-$Label.log.txt"
$shotDir = Join-Path $here "acc-p2-$Label-shots"
foreach ($f in @($outFile, $errFile, $logFile)) { if (Test-Path $f) { Remove-Item $f -Force } }
if (Test-Path $shotDir) { Remove-Item $shotDir -Recurse -Force }
New-Item -ItemType Directory -Force $shotDir | Out-Null

Add-Type -AssemblyName System.Drawing
try {
    Add-Type -Path (Join-Path $here "nimbus-capture.cs") -ReferencedAssemblies "System.Drawing" -ErrorAction Stop
} catch {
    Write-Host "SIGNIN_FAILED the capture helper does not compile: $($_.Exception.Message)"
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

    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X; public int Y; }

    const uint MOUSEEVENTF_LEFTDOWN = 0x0002, MOUSEEVENTF_LEFTUP = 0x0004;
    const uint WM_KEYDOWN = 0x0100, WM_KEYUP = 0x0101, WM_MOUSEMOVE = 0x0200;
    const uint WM_LBUTTONDOWN = 0x0201, WM_LBUTTONUP = 0x0202;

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

    public static IntPtr FindByTitle(uint targetPid, string title) {
        IntPtr found = IntPtr.Zero;
        EnumWindows(delegate(IntPtr h, IntPtr l) {
            uint pid; GetWindowThreadProcessId(h, out pid);
            if (pid == targetPid && Text(h) == title) { found = h; return false; }
            return true;
        }, IntPtr.Zero);
        return found;
    }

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

# Finds the wide green button of the welcome panel in a capture and returns
# "x,y" of its centre, or $null when there is none.
function Find-GreenButton([string]$path) {
    try { $bmp = [System.Drawing.Bitmap]::FromFile($path) } catch { return $null }
    try {
        $bestY = -1; $bestRun = 0
        for ($y = 0; $y -lt $bmp.Height; $y++) {
            $run = 0; $best = 0; $bestStart = 0; $curStart = 0
            for ($x = 0; $x -lt $bmp.Width; $x++) {
                $c = $bmp.GetPixel($x, $y)
                if ($c.G -gt 100 -and $c.G -gt ($c.R + 40) -and $c.G -gt ($c.B + 40)) {
                    if ($run -eq 0) { $curStart = $x }
                    $run++
                    if ($run -gt $best) { $best = $run; $bestStart = $curStart }
                } else { $run = 0 }
            }
            if ($best -ge 100 -and $best -gt $bestRun) { $bestRun = $best; $bestY = $y }
        }
        if ($bestY -lt 0) { return $null }
        $top = $bestY; $bottom = $bestY
        for ($y = $bestY; $y -ge 0 -and $bestY - $y -lt 60; $y--) {
            $run = 0
            for ($x = 0; $x -lt $bmp.Width; $x++) {
                $c = $bmp.GetPixel($x, $y)
                if ($c.G -gt 100 -and $c.G -gt ($c.R + 40) -and $c.G -gt ($c.B + 40)) { $run++ } else { $run = 0 }
            }
            if ($run -lt 100) { break }
            $top = $y
        }
        for ($y = $bestY; $y -lt $bmp.Height -and $y - $bestY -lt 60; $y++) {
            $run = 0
            for ($x = 0; $x -lt $bmp.Width; $x++) {
                $c = $bmp.GetPixel($x, $y)
                if ($c.G -gt 100 -and $c.G -gt ($c.R + 40) -and $c.G -gt ($c.B + 40)) { $run++ } else { $run = 0 }
            }
            if ($run -lt 100) { break }
            $bottom = $y
        }
        $midY = [int](($top + $bottom) / 2)
        $run = 0; $best = 0; $bestStart = 0; $curStart = 0
        for ($x = 0; $x -lt $bmp.Width; $x++) {
            $c = $bmp.GetPixel($x, $midY)
            if ($c.G -gt 100 -and $c.G -gt ($c.R + 40) -and $c.G -gt ($c.B + 40)) {
                if ($run -eq 0) { $curStart = $x }
                $run++
                if ($run -gt $best) { $best = $run; $bestStart = $curStart }
            } else { $run = 0 }
        }
        return ([int]($bestStart + $best / 2)), $midY
    } finally { $bmp.Dispose() }
}

# The grey "Maybe later" button sits right below the green one.
function Find-GreyButton([string]$path, [int]$greenY) {
    try { $bmp = [System.Drawing.Bitmap]::FromFile($path) } catch { return $null }
    try {
        $bestY = -1; $bestRun = 0
        for ($y = $greenY + 2; $y -lt [Math]::Min($bmp.Height, $greenY + 60); $y++) {
            $run = 0; $best = 0
            for ($x = 0; $x -lt $bmp.Width; $x++) {
                $c = $bmp.GetPixel($x, $y)
                if ($c.R -gt 150 -and $c.G -gt 150 -and $c.B -gt 150) { $run++ } else { $run = 0 }
            }
            if ($best -ge 100 -and $best -gt $bestRun) { $bestRun = $best; $bestY = $y }
        }
        if ($bestY -lt 0) { return $null }
        $midY = $bestY
        $run = 0; $best = 0; $bestStart = 0; $curStart = 0
        for ($x = 0; $x -lt $bmp.Width; $x++) {
            $c = $bmp.GetPixel($x, $midY)
            if ($c.R -gt 150 -and $c.G -gt 150 -and $c.B -gt 150) {
                if ($run -eq 0) { $curStart = $x }
                $run++
                if ($run -gt $best) { $best = $run; $bestStart = $curStart }
            } else { $run = 0 }
        }
        return ([int]($bestStart + $best / 2)), $midY
    } finally { $bmp.Dispose() }
}

function Read-RegistryValue([string]$keyPath, [string]$valueName) {
    try { $key = Get-Item -Path "Registry::HKEY_CURRENT_USER\Software\Classes\$keyPath" -ErrorAction Stop } catch { return $null }
    try {
        if ($null -eq $valueName) { return $key.GetValue("") }
        return $key.GetValue($valueName)
    } catch { return $null }
}

function Test-SisuRequest {
    if (-not (Test-Path $outFile)) { return $false }
    return [bool](Select-String -Path $outFile -Pattern "sisu\.xboxlive\.com/authenticate" -Quiet)
}

if (-not (Test-Path $Exe)) { Say "SIGNIN_FAILED the client executable does not exist: $Exe"; exit 3 }

# --- the data dir decides which screen the guest shows ------------------------
# The flag in options.txt is the only reliable source: the (A) main menu and the
# (B) welcome panel both contain a *green* button, but only (B) has a green
# "Sign in now" button.  On (A) the green button is "Play", and clicking it
# opens the world creation screen - the sign-in then never starts.  So the
# click strategy has to follow the flag, not the origin of the data dir.
$welcomePanel = $false
if (-not $DataDir) {
    $source = Join-Path $repoRoot "emulator-dev\android-root\data"
    $DataDir = Join-Path $env:TEMP "argent-signin-data"
    if (Test-Path $DataDir) { Remove-Item $DataDir -Recurse -Force }
    Say "preparing the data dir: a copy of $source -> $DataDir"
    Copy-Item -Path $source -Destination $DataDir -Recurse -Force
    $options = Join-Path $DataDir "games\com.mojang\minecraftpe\options.txt"
    if (-not (Test-Path $options)) {
        New-Item -ItemType Directory -Force (Split-Path $options) | Out-Null
        "has_dismissed_new_player_flow:1" | Out-File -FilePath $options -Encoding utf8
        Say "wrote a fresh options.txt (has_dismissed_new_player_flow:1)"
    }
} elseif (-not (Test-Path $DataDir)) {
    New-Item -ItemType Directory -Force $DataDir | Out-Null
}

$options = Join-Path $DataDir "games\com.mojang\minecraftpe\options.txt"
$flag = $null
if (Test-Path $options) {
    $flag = Select-String -Path $options -Pattern "has_dismissed_new_player_flow:(\d)" | Select-Object -First 1
}
if ($flag -and $flag.Matches[0].Groups[1].Value -eq "0") {
    $welcomePanel = $true
    Say "the guest will show the welcome panel (B): $($flag.Line)"
} else {
    Say "the guest will show the main menu (A): $(if ($flag) { $flag.Line } else { '(no flag, assuming the main menu)' })"
}

# The XAL arm is deliberately left at the *default* of the build: the user
# runs the release without any environment variable, and the default has to
# start the guest's own XAL stack (core_patches.cpp: the guest XalInitialize
# is only stubbed when MCPELAUNCHER_XBL_STUB_XAL=1 or MCPELAUNCHER_XBL_GUEST_XAL=0).
# Clearing both variables here makes the run measure what the user gets.
Remove-Item Env:MCPELAUNCHER_XBL_STUB_XAL -ErrorAction SilentlyContinue
Remove-Item Env:MCPELAUNCHER_XBL_GUEST_XAL -ErrorAction SilentlyContinue
$env:MCPELAUNCHER_POLL_REAL = "3"
$env:MCPELAUNCHER_CRASH_QUIET = "repairable"
$env:MCPELAUNCHER_HTTP_TRACE = "all"
$env:PATH = "C:\msys64\clang64\bin;" + $env:PATH
Say "the XAL arm is the default of the build (no MCPELAUNCHER_XBL_STUB_XAL / _GUEST_XAL in the environment)"

$clientArgs = @("--data-dir", "`"$DataDir`"")
if ($GameDir -ne "") { $clientArgs = @("--game-dir", "`"$GameDir`"") + $clientArgs }
$p = Start-Process -FilePath $Exe -ArgumentList $clientArgs -WorkingDirectory $WorkDir `
    -RedirectStandardOutput $outFile -RedirectStandardError $errFile -PassThru
$null = $p.Handle
$pid0 = $p.Id
Say "client started pid=$pid0 exe=$Exe"

$start = Get-Date
$prefix = ""
$inboxPath = ""
$inboxSeen = ""
$triggered = $false
$accepted = $false
$registered = $false
$script:chromeBefore = @()
$clickLog = @()
$shotIndex = 0
$dialogSeen = $false
$menuCandidates = @(@(28, 360), @(28, 375), @(27, 381))
$nextCandidate = 0

while (((Get-Date) - $start).TotalSeconds -lt $TimeoutSec) {
    Start-Sleep -Milliseconds 500
    if ($p.HasExited) { Say "the client exited code=$($p.ExitCode)"; break }
    $elapsed = ((Get-Date) - $start).TotalSeconds

    # The dialog appearing is not the end of the run: the prefix has to be read
    # out of the client log, the handler has to be checked and the redirect has
    # to be triggered - all of which happen further down in this loop.  Leaving
    # the loop here would close the dialog before the hand-over was tested.
    $dialog = [SignInInput]::FindByTitle([uint32]$pid0, "Microsoft sign-in")
    if ($dialog -ne [IntPtr]::Zero) {
        if (-not $dialogSeen) {
            $dialogSeen = $true
            Say "t=$([math]::Round($elapsed,1)) the sign-in dialog appeared hwnd=0x$($dialog.ToString('X'))"
        }
    }

    # The XAL flow has to start before the dialog can appear.  Once the dialog
    # is up the sign-in is running, so no more clicks may be sent - a stray
    # click would land on the dialog and cancel it.
    if (-not $triggered -and -not $dialogSeen -and $elapsed -ge $ClickAtSec) {
        if (-not (Test-SisuRequest)) {
            $game = [NimbusCapture]::FindLargestByPid([uint32]$pid0)
            if ($game -ne [IntPtr]::Zero) {
                $shot = Join-Path $shotDir ("shot-{0:d2}.png" -f $shotIndex)
                $shotIndex++
                $captureErr = ""
                $metrics = [NimbusCapture]::Shot($game, $shot, "screen", [ref]$captureErr)
                Say "t=$([math]::Round($elapsed,1)) capture: $metrics err=$captureErr"
                $green = Find-GreenButton $shot
                if ($null -ne $green -and $welcomePanel) {
                    $gx = $green[0]; $gy = $green[1]
                    $sent = [SignInInput]::Click($game, $gx, $gy)
                    $clickLog += "green($gx,$gy)"
                    Say "t=$([math]::Round($elapsed,1)) clicked the green 'Sign in now' button -> $sent"
                    Start-Sleep -Seconds 3
                    if (-not (Test-SisuRequest)) {
                        $grey = Find-GreyButton $shot $gy
                        if ($null -ne $grey) {
                            $sent2 = [SignInInput]::Click($game, $grey[0], $grey[1])
                            $clickLog += "grey($($grey[0]),$($grey[1]))"
                            Say "t=$([math]::Round($elapsed,1)) clicked 'Maybe later' -> $sent2"
                        }
                    }
                } elseif ($nextCandidate -lt $menuCandidates.Count) {
                    $cx = $menuCandidates[$nextCandidate][0]
                    $cy = $menuCandidates[$nextCandidate][1]
                    $nextCandidate++
                    $sent = [SignInInput]::Click($game, $cx, $cy)
                    $clickLog += "menu($cx,$cy)"
                    Say "t=$([math]::Round($elapsed,1)) clicked the main menu sign-in button -> $sent"
                }
            }
            Start-Sleep -Seconds 6
            continue
        }
    }

    if ($prefix -eq "" -and (Test-Path $outFile)) {
        $hit = Select-String -Path $outFile -Pattern "waiting for a redirect URL that starts with: (.*)$" | Select-Object -Last 1
        if ($hit) { $prefix = $hit.Matches[0].Groups[1].Value.Trim(); Say "redirect prefix: $prefix" }
    }
    if ($inboxPath -eq "" -and (Test-Path $outFile)) {
        $hit = Select-String -Path $outFile -Pattern "redirect inbox: (.*)$" | Select-Object -Last 1
        if ($hit) { $inboxPath = $hit.Matches[0].Groups[1].Value.Trim(); Say "redirect inbox: $inboxPath" }
    }
    # The program that Windows started for the scheme writes the url it was
    # given into the inbox file.  Catching that here is the proof that the
    # hand-over really happened - and it shows *which* url was handed over.
    if ($inboxSeen -eq "" -and $inboxPath -ne "" -and (Test-Path $inboxPath)) {
        try { $inboxSeen = ((Get-Content $inboxPath -Raw) -replace "`r?`n", " ") } catch { }
        if ($inboxSeen -ne "") { Say "the dispatched program wrote the redirect url into the inbox: $inboxSeen" }
    }

    if ($prefix -ne "" -and -not $triggered) {
        $scheme = $prefix.Split("://")[0]
        Say "scheme: $scheme"
        $command = Read-RegistryValue "$scheme\shell\open\command" ""
        if ($null -eq $command) {
            Say "SIGNIN_FAILED no protocol handler is registered for ${scheme}://"
            Say "  HKCU\Software\Classes\${scheme}\shell\open\command is missing"
            break
        }
        $registered = $true
        Say "registered handler for ${scheme}:// -> $command"
        if ($null -eq (Read-RegistryValue "$scheme" "URL Protocol")) {
            Say "  (warning: the URL Protocol value is missing)"
        }

        $state = "ARGENTTESTSTATE"
        if (Test-Path $outFile) {
            $stateHit = Select-String -Path $outFile -Pattern "state%3D([A-Za-z0-9_\-]+)" | Select-Object -Last 1
            if ($stateHit) { $state = $stateHit.Matches[0].Groups[1].Value }
        }
        Say "using the state from the sisu response ($($state.Length) chars)"

        $url = $prefix
        if ($prefix.Contains("?")) { $url += "&" } else { $url += "?" }
        $url += "code=$FakeCode&state=$state"

        # The dialog has a clipboard fallback: it accepts any clipboard text
        # that starts with the redirect prefix.  A url left in the clipboard by
        # an *earlier* run would be accepted instead of the one that is being
        # handed over now, and the run would prove nothing.  The clipboard is
        # therefore cleared right before the hand-over, so the only url that
        # can be accepted is the one the trigger produces.
        # (Set-Clipboard -Value "" throws on Windows PowerShell 5.1, so the
        #  clipboard is emptied through clip.exe.)
        try {
            cmd.exe /c "echo.| clip" | Out-Null
            $left = ""
            try { $left = (Get-Clipboard -Raw) } catch { }
            Say "the clipboard was cleared (left: '$left') - the dialog accepts a stale clipboard url as well"
        } catch {
            Say "could not clear the clipboard: $($_.Exception.Message)"
        }

        if ($Trigger -eq "chrome") {
            # The real hand-over: a headed Chrome navigates to the custom
            # scheme from a page.  Chrome runs its own external protocol layer
            # here, so this is the only mode that covers what the browser does
            # after the user presses "continue" on the consent page.
            Say "triggering the redirect through headed Chrome: $url"
            if (-not (Test-Path $Chrome)) {
                Say "SIGNIN_FAILED chrome does not exist: $Chrome"
                break
            }
            # Snapshot the chrome pids *before* the launch: only the new ones
            # belong to this probe, the user's own browser stays untouched.
            $script:chromeBefore = @(Get-Process -Name "chrome" -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Id)
            $navDir = Join-Path $env:TEMP "argent-signin-chrome-$Label"
            if (Test-Path $navDir) { Remove-Item $navDir -Recurse -Force }
            New-Item -ItemType Directory -Force $navDir | Out-Null
            $navPage = Join-Path $navDir "nav.html"
            $href = $url.Replace("&", "&")
            $html = "<html><body><a id=""go"" href=""$href"">continue</a>" +
                    "<script>document.getElementById('go').click();</script></body></html>"
            Set-Content -Path $navPage -Value $html -Encoding utf8
            $navArgs = @("--user-data-dir=$navDir", "--no-first-run", "--no-default-browser-check",
                         ("file:///" + $navPage.Replace('\', '/')))
            try {
                Start-Process -FilePath $Chrome -ArgumentList $navArgs -ErrorAction Stop | Out-Null
                Say "chrome was launched with the redirect page"
            } catch {
                Say "could not launch chrome: $($_.Exception.Message)"
                break
            }
        } else {
            Say "triggering the redirect through the shell: $url"
            try {
                Start-Process -FilePath $url -ErrorAction Stop
                Say "the shell accepted the redirect URL"
            } catch {
                Say "the shell refused the redirect URL: $($_.Exception.Message)"
                break
            }
        }
        $triggered = $true
    }

    if ($triggered -and -not $accepted) {
        $still = [SignInInput]::FindByTitle([uint32]$pid0, "Microsoft sign-in")
        if ($still -eq [IntPtr]::Zero) {
            Say "the sign-in dialog closed on its own"
            $accepted = $true
        } else {
            $statusText = ""
            foreach ($line in [SignInInput]::ChildTexts($still)) {
                if ($line -like "Static*") { $statusText = $line }
            }
            if ($statusText -like "*clipboard*" -or $statusText -like "*browser*" -or
                $statusText -like "*received*" -or $statusText -like "*detected*") {
                Say "the dialog reports: $statusText"
                [void][SignInInput]::PostMessage($still, 0x0111, [IntPtr]1002, [IntPtr]::Zero)
                Say "posted WM_COMMAND kIdOk(1002) to the dialog"
                Start-Sleep -Milliseconds 800
                if ([SignInInput]::FindByTitle([uint32]$pid0, "Microsoft sign-in") -eq [IntPtr]::Zero) {
                    Say "the sign-in dialog closed after OK"
                    $accepted = $true
                }
            }
        }
    }

    # The hand-over is done: the dialog accepted the URL, so the guest can
    # finish the token exchange.  Waiting for the timeout would only keep the
    # client running for no reason.
    if ($accepted) { break }
}

if ($accepted) {
    # The hand-over is done.  The guest now exchanges the code, asks sisu for
    # the user token and attaches the account to the menu.  That takes a few
    # seconds, so the client stays alive and the screen is captured again:
    # the picture of the profile widget is the proof that the account is
    # really signed in and not only "authenticated somewhere in the log".
    Say "the redirect was accepted - the client stays alive for $PostAcceptSec s to finish the sign-in"
    $postEnd = (Get-Date).AddSeconds($PostAcceptSec)
    $postStep = 0
    while ((Get-Date) -lt $postEnd -and -not $p.HasExited) {
        Start-Sleep -Seconds 5
        $postStep++
        $game = [NimbusCapture]::FindLargestByPid([uint32]$pid0)
        if ($game -ne [IntPtr]::Zero) {
            $shot = Join-Path $shotDir ("shot-post{0:d2}.png" -f $postStep)
            $captureErr = ""
            $metrics = [NimbusCapture]::Shot($game, $shot, "screen", [ref]$captureErr)
            Say "post-accept capture ${postStep}: $metrics err=$captureErr -> $shot"
        }
    }
}

# Close only the chrome processes this run started.  The user's own browser
# windows are identified by the snapshot taken before the launch.
if ($Trigger -eq "chrome" -and $script:chromeBefore.Count -gt 0) {
    $chromeAfter = @(Get-Process -Name "chrome" -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Id)
    $probeChrome = $chromeAfter | Where-Object { $script:chromeBefore -notcontains $_ }
    foreach ($pid_ in $probeChrome) { try { Stop-Process -Id $pid_ -Force -ErrorAction Stop } catch { } }
    Say "closed the probe's chrome processes: $($probeChrome -join ',')"
}

$game = [NimbusCapture]::FindLargestByPid([uint32]$pid0)
if ($game -ne [IntPtr]::Zero) {
    [void][SignInInput]::PostMessage($game, 0x0010, [IntPtr]::Zero, [IntPtr]::Zero)
    Say "sent WM_CLOSE to the client window"
}
$closeWait = (Get-Date).AddSeconds(15)
while (-not $p.HasExited -and (Get-Date) -lt $closeWait) { Start-Sleep -Milliseconds 500 }
if ($p.HasExited) { Say "the client exited on its own (code=$($p.ExitCode))" }
if (-not $p.HasExited) { try { $p.Kill() } catch {} ; $p.WaitForExit() }
Say "done (timeout ${TimeoutSec}s, clicks: $($clickLog -join ', '))"

$succeeded = $false
if (Test-Path $outFile) {
    Say "--- is this build able to sign in at all? ---"
    # 1. the guest's own XAL stack has to be live (core_patches.cpp stubs
    #    XalInitialize only when the environment asks for it)
    $stubbed = Select-String -Path $outFile -Pattern "Stubbed guest XalInitialize" | Select-Object -First 1
    $live = Select-String -Path $outFile -Pattern "Guest XalInitialize is NOT stubbed" | Select-Object -First 1
    if ($stubbed) {
        Say "  the guest XAL stack was STUBBED - this build cannot sign in: $($stubbed.Line)"
    } elseif ($live) {
        Say "  the guest XAL stack is live: $($live.Line)"
    } else {
        Say "  (no XalInitialize line in the log - the guest never reached the XAL stack)"
    }
    # 2. the protocol handler has to be registered while the sign-in runs
    if ($registered) {
        $schemeName = if ($prefix -ne "") { $prefix.Split("://")[0] } else { "<unknown>" }
        Say "  the protocol handler was registered for ${schemeName}:// while the sign-in was running"
    } else {
        Say "  the protocol handler was never registered - this build cannot receive the redirect"
    }
    # 3. the url that was actually handed over
    if ($inboxSeen -ne "") {
        Say "  the url that the browser handed over: $inboxSeen"
    } else {
        Say "  no url was caught in the inbox file of the client"
    }
    # 4. what the guest did with the account.  The user token (sisu/authorize)
    #    carries the xuid of the account; the gamertag (the "displaynames"
    #    call) and the persona cache are what make the menu show the account
    #    instead of a "Sign in" button.
    Say "--- the account after the hand-over ---"
    $accountCalls = Select-String -Path $outFile -Pattern "perform start: (https://sisu\.xboxlive\.com/authorize|https://user\.auth\.xboxlive\.com[^ ]*|https://[^ ]*displaynames[^ ]*)" |
        ForEach-Object { $_.Matches[0].Groups[1].Value }
    if ($accountCalls) {
        foreach ($c in $accountCalls) { Say "  the guest asked for: $c" }
    } else {
        Say "  the guest did not ask for a user token (no sisu/authorize in the log)"
    }
    $personaDir = Join-Path $DataDir "minecraftpe\persona"
    if (Test-Path $personaDir) {
        $personas = @(Get-ChildItem $personaDir -File -ErrorAction SilentlyContinue)
        Say "  the persona cache of the guest holds $($personas.Count) file(s)"
    }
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
    $token = Select-String -Path $outFile -Pattern "code=400 method=POST url=https://login\.live\.com/oauth20_token\.srf" | Select-Object -Last 1
    if ($token) { Say "the guest posted the code to login.live.com (a synthetic code is rejected with 400)" }
}

# The handler key has to be gone once the sign-in ended (RegDeleteTreeW).
if ($prefix -ne "") {
    $scheme = $prefix.Split("://")[0]
    $left = Read-RegistryValue "$scheme\shell\open\command" ""
    if ($null -eq $left) {
        Say "the protocol handler key was removed after the sign-in (HKCU\Software\Classes\$scheme is gone)"
    } else {
        Say "WARNING: the protocol handler key is still registered -> $left"
    }
}

Say "log: $logFile"
Say "shots: $shotDir"
if (-not $KeepData -and $DataDir -eq (Join-Path $env:TEMP "argent-signin-data")) {
    Remove-Item $DataDir -Recurse -Force -ErrorAction SilentlyContinue
    Say "removed the temporary data dir"
}
if (-not $succeeded) { exit 4 }
exit 0
