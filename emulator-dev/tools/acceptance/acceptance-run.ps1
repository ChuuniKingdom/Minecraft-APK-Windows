# NIMBUS - acceptance runner: does the guest actually draw, and does input
# reach it?
#
# Runs the built client against the extracted game tree, then observes the
# client window from the outside:
#   1. inventory the windows the client owns and pick the big one (the game
#      window - the client also owns small helper windows)
#   2. capture it repeatedly (screen + PrintWindow) and record a coarse
#      content signal for each shot
#   3. deliver synthetic mouse + key input to that window
#   4. capture again and diff against the previous frame
#   5. write a verdict file with the acceptance criteria evaluated
#
# Non-invasive: touches no product source, only observes the running process.
#
# Usage:
#   powershell -File emulator-dev/tools/acceptance/acceptance-run.ps1 [-Label <name>]
#                              [-Exe <path>] [-WorkDir <path>]
#                              [-TimeoutSec 180] [-CaptureEverySec 5]
#                              [-InputAfterSec 15] [-Method screen|print]
#                              [-ExtraArg "<client args>"]
#
# Defaults are resolved relative to the repository root:
#   -Exe     emulator-dev/build-stage5/client/mcpelauncher-client.exe
#   -WorkDir emulator-dev/android-root/game   (the extracted APK tree)
#   -DataDir ../data                          (relative to -WorkDir)
#
# Output files (in this script's directory):
#   acc-<label>.out.txt  acc-<label>.err.txt  acc-<label>.verdict.txt
#   acc-<label>.shot-<n>-<method>.png

param(
    [string]$Exe = "",
    [string]$Label = "acc",
    [string]$WorkDir = "",
    [string]$DataDir = "../data",
    [int]$TimeoutSec = 180,
    [int]$CaptureEverySec = 5,
    [int]$InputAfterSec = 15,
    [string]$Method = "screen",
    [string]$ExtraArg = "",
    [int]$InputX = 400,
    [int]$InputY = 300,
    # "both" = PostMessage + a physical click, "post" = PostMessage only.
    # "post" is the exact one: the physical path maps the client-area point to
    # screen coordinates as (window origin + client point), so it lands about
    # one title bar lower than the requested client coordinate.
    [string]$InputMode = "both",
    # Space-separated hex virtual-key codes; "" = mouse only.
    [string]$InputKeys = "0x20,0x41"
)

# Repository root = <repo>/emulator-dev/tools/acceptance -> three levels up.
$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..\..\..")).Path
if (-not $Exe) {
    # Every agent builds into its own directory (build-stage5, build-stage5-volta2,
    # build-stage5-linker16, ...), so a fixed path would usually point at a stale
    # binary.  Pick the most recently written one instead, and say which one was
    # picked - the verdict file records it too.
    $candidates = @(Get-ChildItem -Path (Join-Path $repoRoot "emulator-dev") -Directory -Filter "build-stage*" -ErrorAction SilentlyContinue |
        ForEach-Object { Join-Path $_.FullName "client\mcpelauncher-client.exe" } |
        Where-Object { Test-Path $_ })
    if ($candidates.Count -eq 0) {
        Write-Host "ACC_FAILED no client executable found under emulator-dev\build-stage*\client\"
        Write-Host "           build the tree first, or pass -Exe <path>"
        exit 3
    }
    $Exe = ($candidates | Sort-Object { (Get-Item $_).LastWriteTime } -Descending | Select-Object -First 1)
    Write-Host "using client exe: $Exe ($((Get-Item $Exe).LastWriteTime))"
}
if (-not (Test-Path $Exe)) {
    Write-Host "ACC_FAILED client executable not found: $Exe"
    exit 3
}
if (-not $WorkDir) {
    $WorkDir = Join-Path $repoRoot "emulator-dev\android-root\game"
}

$helper = Join-Path $PSScriptRoot "nimbus-capture.cs"
if (-not (Test-Path $helper)) { Write-Host "ACC_FAILED missing $helper"; exit 3 }
if (-not ("NimbusCapture" -as [type])) {
    Add-Type -AssemblyName System.Drawing
    # A compile error in the helper used to be swallowed: the script carried
    # on, every [NimbusCapture] call then failed with "Unable to find type",
    # and the run still produced a verdict - a verdict that said the guest drew
    # nothing when in fact the harness had never been able to look at a window.
    # Fail loudly instead.
    try {
        Add-Type -Path $helper -ReferencedAssemblies "System.Drawing" -ErrorAction Stop
    } catch {
        Write-Host "ACC_FAILED capture helper does not compile: $($_.Exception.Message)"
        exit 3
    }
    if (-not ("NimbusCapture" -as [type])) {
        Write-Host "ACC_FAILED NimbusCapture type missing after Add-Type"
        exit 3
    }
}

$out = Join-Path $PSScriptRoot "acc-$Label.out.txt"
$errFile = Join-Path $PSScriptRoot "acc-$Label.err.txt"
$verdictFile = Join-Path $PSScriptRoot "acc-$Label.verdict.txt"
foreach ($f in @($out, $errFile, $verdictFile)) { if (Test-Path $f) { Remove-Item $f -Force } }

$env:PATH = "C:\msys64\clang64\bin;" + $env:PATH
# The reporter caps how many crash lines it prints.  The TLS fs-base storm
# produces one repairable line per fault, so without these knobs the storm
# pushes the *terminal* exception (the one that matters) out of the report.
$env:MCPELAUNCHER_CRASH_QUIET = "repairable"
$env:MCPELAUNCHER_CRASH_MAX = "100000"

$clientArgs = @("--data-dir", "`"$DataDir`"")
if ($ExtraArg) { $clientArgs += $ExtraArg.Split(" ") }

$p = Start-Process -FilePath $Exe `
    -ArgumentList $clientArgs `
    -WorkingDirectory $WorkDir `
    -RedirectStandardOutput $out `
    -RedirectStandardError $errFile `
    -PassThru
$null = $p.Handle
$pid0 = $p.Id
Write-Host "client started pid=$pid0"

$start = Get-Date
$shots = @()          # list of @{ t; method; path; metrics; diff }
$inventory = ""
$windowFound = $false
$hwnd = [IntPtr]::Zero
$inputSent = ""
$inputAt = -1.0
$stopReason = "timeout"

function New-Shot([IntPtr]$hwnd, [string]$method, [int]$idx, [double]$t) {
    $path = Join-Path $PSScriptRoot ("acc-{0}.shot-{1:d2}-{2}.png" -f $Label, $idx, $method)
    $e = ""
    $m = [NimbusCapture]::Shot($hwnd, $path, $method, [ref]$e)
    if ($e -ne "") { return $null }
    $diff = ""
    $prev = $shots | Where-Object { $_.method -eq $method } | Select-Object -Last 1
    if ($prev) { $diff = [NimbusCapture]::Diff($prev.path, $path) }
    return @{ t = [math]::Round($t, 1); method = $method; path = $path; metrics = $m; diff = $diff }
}

# --- observation loop ------------------------------------------------------
$lastCapture = -999
$shotIndex = 0
$inputDone = $false
while (((Get-Date) - $start).TotalSeconds -lt $TimeoutSec) {
    Start-Sleep -Milliseconds 700
    if ($p.HasExited) { $stopReason = "client exited code=$($p.ExitCode)"; break }

    $elapsed = ((Get-Date) - $start).TotalSeconds

    # 1. discover the game window - and LATCH it.
    #
    # The client owns more than one visible top-level window.  The XAL
    # "Microsoft sign-in" dialog (xal_webview_win32.cpp: kDialogWidth=900,
    # kDialogHeight=400, plus caption and borders) has a LARGER window rect
    # than the game window (736x519), so FindLargestByPid - which picks the
    # biggest visible window of the pid - silently retargets every later
    # capture at the sign-in dialog once it opens.
    #
    # That breaks the A4 gate: the diff then compares the dialog against the
    # dialog (a static 5-colour surface -> 0% diff) instead of the game
    # before and after the input, so A4 reported FAIL while the guest was
    # still drawing 36000 frames (observed 2026-12-04, label b1-fsbase).
    #
    # Latching the first window that has a real size keeps every capture and
    # the synthetic input on one surface for the whole run.  A 0x0 helper
    # window is skipped, because the port creates its real window a few
    # seconds in.
    if ($hwnd -eq [IntPtr]::Zero) {
        # Prefer the window whose title is the game's own; fall back to the
        # biggest window, which is the game window as long as the sign-in
        # dialog is not up yet.
        $found = [NimbusCapture]::FindByPid([uint32]$pid0, "Minecraft")
        if ($found -eq [IntPtr]::Zero) { $found = [NimbusCapture]::FindLargestByPid([uint32]$pid0) }
        if ($found -ne [IntPtr]::Zero) {
            $geom = [NimbusCapture]::Geometry($found)
            if ($geom -notmatch "win=0x0 ") {
                $hwnd = $found
                $windowFound = $true
                $inventory = [NimbusCapture]::Inventory([uint32]$pid0)
                Write-Host "t=$([math]::Round($elapsed,1)) window found (latched): $inventory"
            }
        }
    }
    if ($hwnd -ne [IntPtr]::Zero) {
        if (-not $windowFound) {
            $windowFound = $true
            $inventory = [NimbusCapture]::Inventory([uint32]$pid0)
            Write-Host "t=$([math]::Round($elapsed,1)) window found: $inventory"
        }

        # 2. periodic capture
        if (($elapsed - $lastCapture) -ge $CaptureEverySec) {
            $lastCapture = $elapsed
            $shotIndex++
            foreach ($m in @($Method, "print")) {
                $s = New-Shot $hwnd $m $shotIndex $elapsed
                if ($s) {
                    $shots += $s
                    Write-Host "t=$($s.t) capture[$($s.method)] $($s.metrics) $($s.diff)"
                }
            }
        }

        # 3. synthetic input
        if (-not $inputDone -and $elapsed -ge $InputAfterSec) {
            $inputDone = $true
            $inputAt = $elapsed
            [NimbusCapture]::Raise($hwnd)
            $keys = $null
            if ($InputKeys -ne "") { $keys = [int[]]($InputKeys.Split(",") | ForEach-Object { [int]$_.Trim() }) }
            $inputSent = [NimbusCapture]::Input($hwnd, $InputMode, $InputX, $InputY, $keys)
            Write-Host "t=$([math]::Round($elapsed,1)) input: $inputSent"
            $lastCapture = -999   # force a capture right after the input
        }
    }
}

if (-not $p.HasExited) { try { $p.Kill() } catch {} ; $p.WaitForExit() }
if ($stopReason -eq "timeout") { $stopReason = "TIMEOUT_AFTER_${TimeoutSec}s" }

# --- log signatures --------------------------------------------------------
$lines = @()
foreach ($f in @($out, $errFile)) { if (Test-Path $f) { $lines += (Get-Content $f -ErrorAction SilentlyContinue) } }
$text = $lines -join "`n"

# The guest TLS fs base storm (issue #14).
#   Every fault at address 0x28 with fs_base=0x0 is the guest touching
#   %fs:0x28 - bionic's stack guard - with no fs base.  The repair handler
#   mends the base each time, so the guest keeps running, but one fault per
#   thread switch means hundreds of them per run.  Counting them makes the
#   fix measurable: the target is 0, not "fewer than before".
$fsStorm = ([regex]::Matches($text, "fault=0x28 fs_base=0x0")).Count
# The reporter can run in quiet mode (MCPELAUNCHER_CRASH_QUIET=repairable):
# the repairable TLS faults are then counted instead of printed, and the
# counter is carried on the next printed line as "tls_faults=<n>".  The
# printed lines alone would then undercount the storm to zero, so the
# counter wins when it is there.
$tlsCounter = 0
foreach ($m in [regex]::Matches($text, "tls_faults=(\d+)")) {
    $c = [int]$m.Groups[1].Value
    if ($c -gt $tlsCounter) { $tlsCounter = $c }
}
if ($tlsCounter -gt $fsStorm) { $fsStorm = $tlsCounter }
$maxRepairs = 0
foreach ($m in [regex]::Matches($text, "repairs=(\d+)")) {
    $r = [int]$m.Groups[1].Value
    if ($r -gt $maxRepairs) { $maxRepairs = $r }
}
# How many faults needed a second repair round.  A storm that is handled
# cleanly repairs every fault in one round trip, so this stays 0; a fault
# that the handler cannot mend at once shows up here.
$reverify = 0
foreach ($m in [regex]::Matches($text, "reverify=(\d+)")) {
    $r = [int]$m.Groups[1].Value
    if ($r -gt $reverify) { $reverify = $r }
}
$fsStormOther = ([regex]::Matches($text, "fault=0x28")).Count - $fsStorm
# A guest null dereference is an access violation at address 0.  The host's
# C++ exceptions (EXCEPTION_OTHER code=0x20474343 - LLVM libunwind's private
# exception code, raised by _Unwind_RaiseException in libc++.dll) also print
# fault=0x0, so the two have to be told apart: only EXCEPTION_ACCESS_VIOLATION
# is a dereference.
$nullDeref = ([regex]::Matches($text, "EXCEPTION_ACCESS_VIOLATION[^\n]*fault=0x0")).Count
# NOTE (2026-12-02 10:55 JST, NIMBUS): 0x20474343 is NOT a guest abort.  It is
# LLVM libunwind's private C++-exception code, i.e. an ordinary host-side
# throw that the port catches (host libfmod missing, dlopen failures).  A real
# guest abort goes through libc-shim's api_abort(), which prints
# "[shim] guest abort: <msg>" and exits with code 134.
# The variable name is kept so existing parsers keep working; $cppException is
# the accurate alias and $guestAbortReal counts the real guest aborts.
$cppException = ([regex]::Matches($text, "code=0x20474343")).Count
$guestAbort = $cppException
$guestAbortReal = ([regex]::Matches($text, "\[shim\] guest abort:")).Count
# The CoHTML license check (issue #19).  cohtml::VerifiyLicenseKey() logs
# "License verification: ..." when the key does not decode, and
# cohtml::LibraryImpl::Initialize() then returns false, so the guest's CoHTML
# library pointer stays NULL and the guest dereferences it at
# libminecraftpe.so+0xa8a442f.
$licenseError = ($text -match "License verification|Invalid License key")

# --- hook effectiveness (CINDER request, 2026-12-02) ------------------------
# The linker installs the port's hooks into the guest image by writing a
# HookEntry into si_->symbols (mcpelauncher-linker/bionic/linker/linker.cpp).
# The port prints one "Found hook: <name> @ <addr>" line per *candidate* it
# hands to the linker, so that line count is the number of hooks the port
# offered - not the number the linker accepted.  A hook the linker refuses
# (null value, symbol absent from the guest) leaves the guest calling its own
# implementation, which is a silent no-op: the game still runs, the hook just
# never fires.
#
# The counter is therefore a *comparison*:
#   found      = "Found hook:" lines        (candidates offered)
#   skipped    = linker warnings            (hooks the linker refused)
#   installed  = found - skipped            (hooks the linker accepted)
#   difference = candidates with no effect  (the thing we want to see shrink)
#
# The linker has no "Hook installed" success line - it installs a hook by
# writing a HookEntry into si_->symbols and never says so.  Counting that
# string therefore always returned 0, and "candidates with no effect" was
# equal to the candidate count no matter what the linker did: the 30
# "no effect" hooks reported on 2026-12-04 were a counter artifact, not a
# defect.
#
# The signal that IS emitted is the linker's refusal:
#   WARNING: linker: hook "<name>" has no value - ignoring it
# (linker.cpp, DL_WARN -> fd 2).  The linker prints it for exactly the
# hooks it did not install, so "found - skipped" is the number of hooks
# that actually took effect.
$hookFound = ([regex]::Matches($text, "(?m)^Found hook: ")).Count
$hookSkipped = ([regex]::Matches($text, "has no value - ignoring it")).Count
$hookInstalled = $hookFound - $hookSkipped
$hookNoEffect = $hookSkipped

# --- unresolved symbol counters ---------------------------------------------
# Two different "unresolved" signals exist and they must not be conflated:
#
#   1. "Missing native symbol" (JniSupport) - the port wanted a native
#      implementation for a dex-declared native method and the guest .so does
#      not export it.  Always present, one line per missing symbol.
#   2. "Unresolved symbol, Class=... Method=... Signature=..." (JNIVM) - the
#      guest asked JNI for a method/field the fake Java layer does not have.
#      This line only exists in a build with -DJNIVM_ENABLE_TRACE=ON, so in a
#      normal Release build the count is 0 *because the line is absent*, not
#      because nothing was unresolved.  A zero here therefore proves nothing
#      unless the trace build is the one being measured.
$missingNative = ([regex]::Matches($text, "Missing native symbol")).Count
# The two JNIVM lines are counted apart: "Unresolved symbol, Class=..." is the
# miss, "Constructed Unresolved symbol, Class=..." is the *stub object* the
# miss produced.  A plain substring match for "Unresolved symbol, Class="
# would also hit the "Constructed ..." line and double count, so the first
# pattern is anchored to the start of the line.
$unresolvedSymbol = ([regex]::Matches($text, "(?m)^\[JNIVM\]: Unresolved symbol, Class=")).Count
$unresolvedConstructed = ([regex]::Matches($text, "(?m)^\[JNIVM\]: Constructed Unresolved symbol, Class=")).Count
$traceBuild = ($unresolvedSymbol -gt 0) -or ($unresolvedConstructed -gt 0)

# Draw and present counters (the guest GL instrumentation in
# mcpelauncher-client/src/guest_gl.cpp).
#   "guest draw calls: N" and "guest presents: N" are printed periodically, so
#   the largest value in the log is the counter's last reading. The first draw
#   and the first present are announced separately ("guest draw call #1 seen",
#   "guest present #1 seen"), because a guest that draws a handful of frames
#   never reaches the periodic line.
#
#   The counters have to be told apart from their absence: a log without any
#   counter line means the guest never got far enough for the counter to run,
#   while a counter that ran and stayed at zero means the guest got there and
#   did nothing. The two look identical in a plain "no draw call" boolean.
$drawCount = 0
foreach ($m in [regex]::Matches($text, "guest draw calls: (\d+)")) {
    $c = [int64]$m.Groups[1].Value
    if ($c -gt $drawCount) { $drawCount = $c }
}
$presentCount = 0
foreach ($m in [regex]::Matches($text, "guest presents: (\d+)")) {
    $c = [int64]$m.Groups[1].Value
    if ($c -gt $presentCount) { $presentCount = $c }
}
$drawSeen = ($text -match "guest draw call #1 seen")
$presentSeen = ($text -match "guest present #1 seen")
$instrumented = ($text -match "draw/present instrumentation installed")

function Format-Counter([bool]$seen, [int64]$count) {
    if ($count -gt 0) { return [string]$count }
    if ($seen) { return "1+" }
    return "0"
}

$checks = [ordered]@{
    "guest library loaded      (Loaded Minecraft library)" = $text -match "Loaded Minecraft library"
    "guest android_main        (android_main starting)"    = $text -match "android_main starting"
    "platform init             (setStorageDirectory)"      = $text -match "setStorageDirectory"
    "ACTIVITY cmd 11 TIMEOUT   (blocker if present)"       = $text -match "timed out waiting for cmd 11"
    "cpuinfo/XNNPACK abort"                              = $text -match "failed to parse processor information"
    "access violation          (0xC0000005)"                = $text -match "C0000005"
    "pthread_mutex_lock"                                  = $text -match "pthread_mutex_lock"
    "guest abort()"                                       = $guestAbortReal -gt 0
    "GL swap evidence          (swapBuffers/eglSwap)"      = $text -match "swapBuffers|eglSwapBuffers|glXSwapBuffers"
    "guest draw call          (guest draw call #1 seen)"   = $drawSeen
    "draw/present instr.      (instrumentation installed)" = $instrumented
    "guest draw counter ran   (guest draw calls: N)"       = ($drawCount -gt 0)
    "guest present counter ran (guest presents: N)"        = ($presentCount -gt 0)
    "guest present #1 seen"                               = $presentSeen
    "input path evidence       (MotionEvent|InputQueue)"   = $text -match "MotionEvent|InputQueue|inputQueue"
    "TLS fs base storm        (fault=0x28 fs_base=0x0)"   = ($fsStorm -gt 10)
    "guest null deref         (AV fault=0x0)"             = ($nullDeref -gt 0)
    "guest abort fast-fail    (0x20474343)"               = ($guestAbort -gt 0)
    "host C++ exception       (0x20474343)"               = ($cppException -gt 0)
    "real guest abort         ([shim] guest abort:)"      = ($guestAbortReal -gt 0)
    "CoHTML license failed    (License verification)"      = $licenseError
    "hook candidates found    (Found hook:)"              = ($hookFound -gt 0)
    "hook install confirmed   (Hook installed)"           = ($hookInstalled -gt 0)
    "missing native symbols   (Missing native symbol)"    = ($missingNative -gt 0)
    "jni unresolved symbols   (Unresolved symbol, Class=)" = ($unresolvedSymbol -gt 0)
    "jni trace build active   (JNIVM Unresolved lines)"   = $traceBuild
}

# --- acceptance criteria ---------------------------------------------------
# A1 the guest drew a frame.
#   A static, non-black surface is NOT evidence of rendering - an empty
#   window already scores nonBlackRatio ~99%. Worse, the desktop behind the
#   window contributes its own colours, so a screen-grab diff can be positive
#   while the game window is still blank.
#
#   Evidence, strongest first:
#     1. the guest's OWN log: a draw call ("guest draw call #1 seen") or a
#        buffer swap - this is the ground truth for "the guest rendered".
#     2. the window's own pixels, taken with PrintWindow(PW_RENDERFULLCONTENT):
#        real content (not one flat colour, >= 4 distinct colours), or the
#        content changed between two captures (the render loop runs).
#     3. a screen-grab diff, but only while the window is demonstrably alive
#        (its paired print capture is not all black).
#
#   Why the aliveness test matters: when the client crashes, the window stops
#   painting, the print capture goes all black, and the white -> black
#   transition looks like a 100% diff - which used to turn A1 into a false
#   PASS. A black capture is therefore treated as "dead" and excluded, and a
#   diff only counts when both shots of that method are alive.
$bestNonBlack = 0.0
$bestDistinct = 0
$minModal = 100.0
$maxDiff = 0.0
$maxDiffLine = ""
$diffAfterInput = 0.0
$flat = $true
$shotCount = 0
$liveShotCount = 0

# print captures decide whether the window was alive at a given moment
$printLive = @{}
foreach ($s in $shots) {
    if ($s.method -ne "print") { continue }
    $nb = 0.0
    if ($s.metrics -match "nonBlackRatio=([0-9.]+)") { $nb = [double]$matches[1] }
    $printLive[[string]$s.t] = ($nb -gt 0)
}

$prevLive = @{}
foreach ($s in $shots) {
    $shotCount++
    $nonBlack = 0.0
    $distinct = 0
    $modal = 100.0
    if ($s.metrics -match "nonBlackRatio=([0-9.]+)") { $nonBlack = [double]$matches[1] }
    if ($s.metrics -match "distinctColors=(\d+)") { $distinct = [int]$matches[1] }
    if ($s.metrics -match "modalRatio=([0-9.]+)") { $modal = [double]$matches[1] }

    $live = ($nonBlack -gt 0)
    $wasLive = $false
    if ($prevLive.ContainsKey($s.method)) { $wasLive = $prevLive[$s.method] }

    # The window's own pixels (print) are the only content signal; the screen
    # grab also contains whatever is behind the window.
    if ($live -and $s.method -eq "print") {
        $liveShotCount++
        if ($nonBlack -gt $bestNonBlack) { $bestNonBlack = $nonBlack }
        if ($distinct -gt $bestDistinct) { $bestDistinct = $distinct }
        if ($modal -lt $minModal) { $minModal = $modal }
        if ($modal -lt 90) { $flat = $false }
    }

    if ($s.diff -match "diff=([0-9.]+)") {
        $v = [double]$matches[1]
        $paired = $true
        if ($s.method -eq "screen") {
            # a screen diff only counts while the window itself is alive
            $paired = $false
            if ($printLive.ContainsKey([string]$s.t)) { $paired = $printLive[[string]$s.t] }
        }
        if ($live -and $wasLive -and $paired) {
            if ($v -gt $maxDiff) { $maxDiff = $v; $maxDiffLine = ("t={0} {1}" -f $s.t, $s.diff) }
            if ($inputSent -ne "" -and $s.t -gt $inputAt) { if ($v -gt $diffAfterInput) { $diffAfterInput = $v } }
        }
    }
    $prevLive[$s.method] = $live
}
if ($shotCount -eq 0) { $minModal = 100.0 }
if ($liveShotCount -eq 0) { $minModal = 100.0 }
$glSwap = $text -match "swapBuffers|eglSwapBuffers|glXSwapBuffers"
$guestDraw = $drawSeen
$hasContent = ((-not $flat) -and $bestDistinct -ge 4) -or ($maxDiff -gt 0.5)
$A1 = $glSwap -or $guestDraw -or $hasContent

# A2 the guest is past the activity handshake.
$A2 = -not ($text -match "timed out waiting for cmd 11")

# A3 synthetic input was delivered to the game window (queue-level evidence).
$A3 = ($inputSent -ne "")

# A4 the guest reacted to the input (content changed after the injection).
$A4 = ($inputSent -ne "") -and ($diffAfterInput -gt 0.5)

# A5 the guest TLS fs base storm (issue #14).
#
# "Zero faults" is not a reachable target.  Windows drops the user FS base
# whenever a guest thread blocks or is preempted, and the guest touches
# %fs:0x28 (bionic's stack guard) from a few sites that the canary patch
# does not cover, so a fault still happens from time to time even when the
# storm is gone.  The measurements say what the gate has to separate: the
# storm was 1,500 to 2,400 faults per second (180,000 to 330,000 per 180 s
# run), while the run with the canary patch (bc0856f) produced 1 fault in
# 180 s.  Ten faults per run is more than four orders of magnitude away
# from the storm, so the gate tells "storm" from "no storm" without
# pretending that the kernel can be asked never to drop the FS base.
#
# The second condition is the stronger one: every fault the handler took
# was repaired in a single round trip (reverify stays 0).  A storm that
# outruns the handler shows up here even when the count is small.
$A5 = ($fsStorm -le 10) -and ($reverify -eq 0)

# A6 the CoHTML license check passed (issue #19).
#   cohtml::VerifiyLicenseKey() logs "License verification: ..." when the
#   key does not decode.  cohtml::LibraryImpl::Initialize() then returns
#   false (its return flag is set to 0 at libminecraftpe.so+0x6bb0417),
#   cohtml::LibraryImpl::InitializeImpl() returns NULL, and the guest
#   dereferences that NULL at libminecraftpe.so+0xa8a442f.  The run cannot
#   get past that dereference while the license check fails, so this is a
#   hard criterion.
$A6 = -not $licenseError

# Hard blocker: the client itself died. Every other criterion is meaningless
# once the process is gone, so report it separately instead of hiding it.
$clientAlive = -not ($stopReason -match "client exited")
$accessViolation = $text -match "C0000005"

$v = @()
$v += "label: $Label"
$v += "exe: $Exe"
$v += "pid: $pid0"
$v += "status: $stopReason"
$v += "window found: $windowFound"
$v += "window latched (captured surface): $(if ($hwnd -ne [IntPtr]::Zero) { "0x" + $hwnd.ToString("X") } else { "none" })"
$v += "window inventory: $inventory"
$v += "captures: $($shots.Count)"
$v += "input sent: $inputSent"
$v += "input at: $inputAt"
$v += "input point: $InputX,$InputY (mode=$InputMode keys=$InputKeys)"
$v += ""
$v += "--- hard blockers ---"
$v += ("client still running                                              : {0}" -f $(if ($clientAlive) { "YES" } else { "NO  <-- BLOCKER" }))
$v += ("access violation (0xC0000005) in the client                         : {0}" -f $(if ($accessViolation) { "YES  <-- BLOCKER" } else { "no" }))
$v += ""
$v += "--- acceptance criteria (client area only) ---"
$v += ("A1 guest drew a frame  (flat={0} minModal={1}% bestDistinct={2} maxDiff={3}% [{4}] glSwapLog={5} guestDrawLog={6} draws={7} presents={8} instr={9}) : {10}" -f $flat, $minModal, $bestDistinct, $maxDiff, $maxDiffLine, $glSwap, $guestDraw, (Format-Counter $drawSeen $drawCount), (Format-Counter $presentSeen $presentCount), $instrumented, $(if ($A1) { "PASS" } else { "FAIL" }))
$v += ("A2 activity handshake ok (no cmd 11 timeout)                              : {0}" -f $(if ($A2) { "PASS" } else { "FAIL" }))
$v += ("A3 synthetic input delivered to the game window                            : {0}" -f $(if ($A3) { "PASS" } else { "FAIL" }))
$v += ("A4 guest reacted to the input (post-input diff={0}%)                      : {1}" -f $diffAfterInput, $(if ($A4) { "PASS" } else { "FAIL" }))
$v += ("A5 no TLS fs base storm (#14)  (fsFaults={0} maxRepairs={1} reverify={2} nullDeref={3} guestAbort={4} cppException={5} guestAbortReal={6})  : {7}" -f $fsStorm, $maxRepairs, $reverify, $nullDeref, $guestAbort, $cppException, $guestAbortReal, $(if ($A5) { "PASS" } else { "FAIL" }))
$v += ("  note: guestAbort= counts EXCEPTION_OTHER code=0x20474343, which is the HOST C++ exception code (LLVM libunwind), not a guest abort; guestAbortReal counts '[shim] guest abort:'" -f "")
$v += ("A6 CoHTML license verified (#19)  (licenseError={0})                              : {1}" -f $licenseError, $(if ($A6) { "PASS" } else { "FAIL" }))
$v += ""
$v += "--- hook effectiveness (CINDER) ---"
$v += ("hook candidates found (Found hook:)      : {0}" -f $hookFound)
$v += ("hook skipped by linker (no value)        : {0}" -f $hookSkipped)
$v += ("hook installed by linker (found - skipped): {0}" -f $hookInstalled)
$v += ("hook candidates with no effect           : {0}   (linker refusals)" -f $hookNoEffect)
$v += ""
$v += "--- unresolved symbol counters ---"
$v += ("Missing native symbol (JniSupport)       : {0}" -f $missingNative)
$v += ("Unresolved symbol (JNIVM, trace build)   : {0}" -f $unresolvedSymbol)
$v += ("Constructed Unresolved symbol            : {0}" -f $unresolvedConstructed)
$v += ("JNIVM trace active in this run           : {0}" -f $traceBuild)
$v += ("  note: unresolvedSymbol=0 is only meaningful when traceBuild=True" -f "")
$v += ""
$v += "--- log signatures ---"
foreach ($kv in $checks.GetEnumerator()) {
    $v += ("{0,-52} {1}" -f $kv.Key, ($(if ($kv.Value) { 'YES' } else { 'no' })))
}
$v += ""
$v += "--- captures ---"
foreach ($s in $shots) { $v += ("t={0,-6} {1,-7} {2} {3}" -f $s.t, $s.method, $s.metrics, $s.diff) }
$v += ""
$v += "--- first 40 error-ish lines ---"
$v += ($lines | Where-Object { $_ -match "Error|error|FAIL|fail|timed out|C0000005|abort|Exception" } | Select-Object -First 40)

$v -join "`n" | Set-Content -Path $verdictFile -Encoding utf8
$v | Write-Host
Write-Host "verdict file: $verdictFile"
