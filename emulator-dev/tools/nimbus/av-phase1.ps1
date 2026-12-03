# NIMBUS - AV Phase 1: N acceptance runs, filtered by the agreed criterion
#     A1 PASS  AND  no guest abort (code=0x20474343) later than t = 2.5 s
#
# Why this is not emulator-dev/tools/acceptance/acceptance-run.ps1:
#   the acceptance harness redirects stdout and stderr into two separate
#   files, and the crash handler writes "[crash] ..." to stderr *without* a
#   timestamp.  The filter needs to know *when* an abort happened, which
#   requires stdout and stderr interleaved.  This runner merges both streams
#   into one file, so every fault line can be bracketed by the nearest
#   preceding timestamped stdout line (the same technique as merged-run.ps1,
#   which is how the 2.5 s startup window was measured in the first place).
#
# The AV itself is detected exactly like the acceptance harness detects it
# (EXCEPTION_ACCESS_VIOLATION / 0xC0000005), and the abort is detected by the
# guest fast-fail code 0x20474343 that the harness also counts.
#
# A1 here is the *log branch* of the harness criterion: the guest's own
# draw / present / swap evidence.  The harness additionally accepts a
# screenshot-content branch; the log branch is the stronger of the two (it is
# the guest's own ground truth rather than a window grab), so a run that
# fails this branch would also fail the harness A1 unless the window alone
# showed content.
#
# Usage:
#   powershell -File av-phase1.ps1 -Runs 20 -TimeoutSec 40 [-Exe <path>]
#               [-Label avp1] [-StartupWindowSec 2.5] [-CaptureEverySec 5]
#
# Outputs (in -WorkDir, default emulator-dev/nimbus-workspace):
#   avp1-<label>-<n>.log        merged stdout+stderr of the client
#   avp1-<label>-<n>.timeline.txt   every fault line with its elapsed time
#   avp1-<label>.csv            one row per run
#   avp1-<label>.summary.txt    the aggregated result

param(
    [int]$Runs = 20,
    [int]$TimeoutSec = 40,
    [string]$Exe = "",
    [string]$Label = "avp1",
    [string]$WorkDir = "",
    [string]$GameDir = "",
    [string]$DataDir = "../data",
    [double]$StartupWindowSec = 2.5,
    [int]$CaptureEverySec = 5
)

$ErrorActionPreference = "Continue"
$here = $PSScriptRoot
$repoRoot = (Resolve-Path (Join-Path $here "..\..\..")).Path
if (-not $WorkDir) { $WorkDir = Join-Path $repoRoot "emulator-dev\nimbus-workspace" }
if (-not $GameDir) { $GameDir = Join-Path $repoRoot "emulator-dev\android-root\game" }
if (-not $Exe) { $Exe = Join-Path $repoRoot "emulator-dev\build-stage5-nimbus\client\mcpelauncher-client.exe" }
if (-not (Test-Path $Exe)) { Write-Host "AVP1_FAILED client not found: $Exe"; exit 3 }
if (-not (Test-Path $WorkDir)) { New-Item -ItemType Directory -Force -Path $WorkDir | Out-Null }

$captureHelper = Join-Path $repoRoot "emulator-dev\tools\acceptance\nimbus-capture.cs"
$haveCapture = Test-Path $captureHelper
if ($haveCapture -and -not ("NimbusCapture" -as [type])) {
    try {
        Add-Type -AssemblyName System.Drawing
        Add-Type -Path $captureHelper -ReferencedAssemblies "System.Drawing" -ErrorAction Stop
    } catch {
        Write-Host "AVP1_WARN capture helper unavailable: $($_.Exception.Message)"
        $haveCapture = $false
    }
}

$env:PATH = "C:\msys64\clang64\bin;" + $env:PATH
$env:MCPELAUNCHER_CRASH_QUIET = "repairable"
$env:MCPELAUNCHER_CRASH_MAX = "100000"
$env:MCPELAUNCHER_POLL_REAL = "3"

function Format-Stamp([object]$t) {
    if ($null -eq $t) { return "-" }
    return ([datetime]$t).ToString("HH:mm:ss")
}

$rows = @()
$i = 1
while ($i -le $Runs) {
    $tag = "$Label-$i"
    $merged = Join-Path $WorkDir "avp1-$tag.log"
    $timeline = Join-Path $WorkDir "avp1-$tag.timeline.txt"
    foreach ($f in @($merged, $timeline)) { if (Test-Path $f) { Remove-Item $f -Force } }

    $cmdFile = Join-Path $WorkDir "run-avp1-$tag.cmd"
    @(
        "@echo off",
        "cd /d `"$GameDir`"",
        "`"$Exe`" --data-dir `"$DataDir`" > `"$merged`" 2>&1"
    ) | Set-Content -LiteralPath $cmdFile -Encoding ASCII
    $cmd = Start-Process -FilePath "cmd.exe" -ArgumentList "/c", "`"$cmdFile`"" -WorkingDirectory $GameDir -PassThru -WindowStyle Hidden

    # the client is the process that owns the game window
    $client = $null
    for ($k = 0; $k -lt 40; $k++) {
        Start-Sleep -Milliseconds 500
        $c = @(Get-Process -Name "mcpelauncher-client" -ErrorAction SilentlyContinue |
               Sort-Object StartTime -Descending | Select-Object -First 1)
        if ($c.Count -gt 0) { $client = $c[0]; break }
    }
    if (-not $client) {
        Write-Host "run $i state=early (no client process)"
        try { Stop-Process -Id $cmd.Id -Force -ErrorAction SilentlyContinue } catch {}
        $rows += [pscustomobject]@{ run = $i; state = "early"; a1 = $false; draws = 0; presents = 0; av = 0; abortStartup = 0; abortLate = 0; rip = "" }
        $i++
        continue
    }

    $start = Get-Date
    $hwnd = [IntPtr]::Zero
    $shot = 0
    $lastCapture = -999
    while (((Get-Date) - $start).TotalSeconds -lt $TimeoutSec) {
        Start-Sleep -Milliseconds 400
        $elapsed = ((Get-Date) - $start).TotalSeconds
        if ($client.HasExited) { break }
        if ($haveCapture) {
            if ($hwnd -eq [IntPtr]::Zero) {
                $hwnd = [NimbusCapture]::FindLargestByPid([uint32]$client.Id)
            }
            if ($hwnd -ne [IntPtr]::Zero -and (($elapsed - $lastCapture) -ge $CaptureEverySec)) {
                $lastCapture = $elapsed
                $shot++
                $e = ""
                [void][NimbusCapture]::Shot($hwnd, (Join-Path $WorkDir ("avp1-{0}.shot-{1:d2}.png" -f $tag, $shot)), "print", [ref]$e)
            }
        }
    }
    $wall = ((Get-Date) - $start).TotalSeconds
    try { Stop-Process -Id $client.Id -Force -ErrorAction SilentlyContinue } catch {}
    try { Stop-Process -Id $cmd.Id -Force -ErrorAction SilentlyContinue } catch {}

    Start-Sleep -Milliseconds 300
    $lines = @(Get-Content -LiteralPath $merged -ErrorAction SilentlyContinue)
    $text = $lines -join "`n"

    # --- A1 (log branch) -----------------------------------------------------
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
    $a1 = ($drawCount -gt 0) -or ($presentCount -gt 0) -or
          ($text -match "guest draw call #1 seen") -or ($text -match "guest present #1 seen") -or
          ($text -match "swapBuffers|eglSwapBuffers|glXSwapBuffers")

    # --- faults with their elapsed time --------------------------------------
    $anchor = $null
    $lastStamp = $null
    $avLines = @()
    $abortLines = @()
    $tl = @()
    foreach ($ln in $lines) {
        if ($ln -match "^(\d\d):(\d\d):(\d\d)") {
            $t = Get-Date -Hour ([int]$Matches[1]) -Minute ([int]$Matches[2]) -Second ([int]$Matches[3])
            if ($null -eq $anchor) { $anchor = $t }
            $lastStamp = $t
        }
        $isFault = ($ln -match "EXCEPTION_ACCESS_VIOLATION|0xC0000005|code=0x20474343")
        if (-not $isFault) { continue }
        $stamp = $lastStamp
        if ($null -eq $stamp) { $stamp = $anchor }
        $el = 0.0
        if ($null -ne $anchor -and $null -ne $stamp) { $el = ($stamp - $anchor).TotalSeconds }
        $tl += ("---- fault at t={0}s (line before: {1}) ----`n{2}`n" -f $el, (Format-Stamp $stamp), $ln)
        if ($ln -match "EXCEPTION_ACCESS_VIOLATION|0xC0000005") { $avLines += $ln }
        if ($ln -match "code=0x20474343") { $abortLines += $el }
    }
    if ($tl.Count -gt 0) { $tl | Set-Content -LiteralPath $timeline -Encoding UTF8 }

    $abortStartup = 0
    $abortLate = 0
    foreach ($el in $abortLines) {
        if ($el -le $StartupWindowSec) { $abortStartup++ } else { $abortLate++ }
    }
    $rip = ""
    if ($avLines.Count -gt 0) {
        $mm = [regex]::Match($avLines[0], "rip=0x[0-9a-fA-F]+")
        if ($mm.Success) { $rip = $mm.Value }
    }
    $state = "ok"
    if ($avLines.Count -gt 0) { $state = "AV" }
    elseif ($abortLate -gt 0) { $state = "abort-late" }
    elseif (-not $a1) { $state = "no-a1" }

    Write-Host ("run {0} state={1} A1={2} draws={3} presents={4} av={5} abortStartup={6} abortLate={7} wall={8}s {9}" -f `
        $i, $state, $a1, $drawCount, $presentCount, $avLines.Count, $abortStartup, $abortLate, [math]::Round($wall,1), $rip)

    $rows += [pscustomobject]@{
        run = $i; state = $state; a1 = $a1; draws = $drawCount; presents = $presentCount
        av = $avLines.Count; abortStartup = $abortStartup; abortLate = $abortLate; rip = $rip
    }
    $i++
}

# --- aggregate ---------------------------------------------------------------
$eligible = @($rows | Where-Object { $_.a1 -and ($_.abortLate -eq 0) })
$avRuns = @($rows | Where-Object { $_.av -gt 0 })
$avEligible = @($eligible | Where-Object { $_.av -gt 0 })
$a1Runs = @($rows | Where-Object { $_.a1 })
$abortLateRuns = @($rows | Where-Object { $_.abortLate -gt 0 })

$csv = Join-Path $WorkDir "avp1-$Label.csv"
$rows | Export-Csv -LiteralPath $csv -NoTypeInformation -Encoding UTF8

$summary = Join-Path $WorkDir "avp1-$Label.summary.txt"
$s = @()
$s += "NIMBUS AV Phase 1 - filter: A1 PASS AND no abort after t > $StartupWindowSec s"
$s += ("runs requested : {0}" -f $Runs)
$s += ("runs executed  : {0}" -f $rows.Count)
$s += ("A1 PASS runs   : {0}" -f $a1Runs.Count)
$s += ("late abort runs: {0}   (abort after t > $StartupWindowSec s)" -f $abortLateRuns.Count)
$s += ("eligible runs  : {0}   (A1 PASS and no late abort)" -f $eligible.Count)
$s += ("AV runs        : {0}" -f $avRuns.Count)
$s += ("AV in eligible : {0}" -f $avEligible.Count)
if ($eligible.Count -gt 0) {
    $s += ("AV rate (eligible denominator): {0}/{1} = {2}%" -f $avEligible.Count, $eligible.Count, [math]::Round(100.0 * $avEligible.Count / $eligible.Count, 1))
} else {
    $s += "AV rate (eligible denominator): no eligible runs - the statistic is EMPTY, not 0"
}
$s += ""
$s += "run,state,A1,draws,presents,AV,abortStartup,abortLate,rip"
foreach ($r in $rows) {
    $s += ("{0},{1},{2},{3},{4},{5},{6},{7},{8}" -f $r.run, $r.state, $r.a1, $r.draws, $r.presents, $r.av, $r.abortStartup, $r.abortLate, $r.rip)
}
$s | Set-Content -LiteralPath $summary -Encoding UTF8

Write-Host ""
Write-Host ("=== AV Phase 1 SUMMARY runs={0} A1PASS={1} lateAbort={2} eligible={3} AVruns={4} AVinEligible={5} ===" -f `
    $rows.Count, $a1Runs.Count, $abortLateRuns.Count, $eligible.Count, $avRuns.Count, $avEligible.Count)
Write-Host "summary: $summary"
Write-Host "csv:     $csv"
exit 0
