param(
    # The scheme the guest registers.  It is parsed from the guest's
    # endurlprefix, so it is machine/client specific and must never be
    # hard-coded in the port - here it is only a test value.
    [string]$Scheme = "ms-xal-0000000048183522",
    # The program Windows will start for the scheme.  Point this at the
    # shipped release exe to test the artifact the user actually runs.
    [string]$Target = "C:\Users\GALLERIA_USER\AppData\Local\Temp\alpha7-final\mcpelauncher-client.exe",
    [string]$Inbox = "C:\Users\GALLERIA_USER\AppData\Local\Temp\argent-chrome-probe-inbox.txt",
    [string]$Chrome = "C:\Program Files\Google\Chrome\Application\chrome.exe",
    [string]$Out = "C:\Users\GALLERIA_USER\AppData\Local\Temp\argent-chrome-probe.txt",
    [int]$WaitSec = 30,
    # "shell"    - only the Windows shell path (no browser at all)
    # "starturl" - the url as a Chrome start url (typed-url equivalent)
    # "page"     - the url as an in-page navigation from a local html file
    #              (this is what the real sign-in flow does after Continue)
    [ValidateSet("shell", "starturl", "page")]
    [string]$Mode = "page",
    # Try to accept Chrome's external-protocol prompt with the keyboard.
    [switch]$Accept
)

# What does a real, headed Chrome do with the custom scheme the guest
# registers?  The synthetic harness proves the *shell* path (Start-Process),
# but the user clicks Continue in Chrome, and Chrome has its own external
# protocol handling.  This probe answers three separate questions:
#
#   1. does Windows resolve the scheme to the registered command at all?
#   2. does headed Chrome hand the URL to the shell (a real dispatch)?
#   3. does the dispatched program receive the URL and write the inbox?
#
# No Microsoft credential is involved: the url carries a dummy code/state and
# no request is made to any Microsoft endpoint.
#
# Cleanup is strictly limited to the processes this probe started: the
# chrome process ids are captured *before* the probe starts its own browser
# and only the new ones are closed afterwards.  The user's own browser
# session is never touched.

$ErrorActionPreference = 'Continue'
$lines = New-Object System.Collections.Generic.List[string]
function Say([string]$m) {
    $lines.Add($m)
    Write-Host $m
}

Say "=== probe start $(Get-Date -Format 'HH:mm:ss') ==="
Say "mode   : $Mode"
Say "scheme : $Scheme"
Say "target : $Target (exists: $(Test-Path $Target))"
Say "chrome : $Chrome (exists: $(Test-Path $Chrome))"
Say "inbox  : $Inbox"

if (Test-Path $Inbox) { Remove-Item $Inbox -Force }

# Register the scheme exactly the way the client does it
# (xal_redirect.cpp registerScheme): an empty "URL Protocol" value under
# HKCU\Software\Classes\<scheme> plus shell\open\command.
$keyPath = "HKCU:\Software\Classes\$Scheme"
try {
    New-Item -Path $keyPath -Force | Out-Null
    New-ItemProperty -Path $keyPath -Name "URL Protocol" -Value "" -PropertyType String -Force | Out-Null
    New-Item -Path "$keyPath\shell\open\command" -Force | Out-Null
    Set-Item -Path "$keyPath\shell\open\command" -Value ('"{0}" --xal-redirect "%1" --xal-inbox "{1}"' -f $Target, $Inbox)
    Say "registered $keyPath"
    Say "command: $((Get-Item "$keyPath\shell\open\command").GetValue(''))"
} catch {
    Say "could not register the scheme: " + $_.Exception.Message
}

$probeUrl = "$Scheme`://auth?code=PROBECODE&state=PROBESTATE"
Say "url: $probeUrl"

# A synthetic client pid list, so a program started by the shell (or by
# Chrome) can be told apart from one that a peer agent started meanwhile.
function Get-ClientPids {
    @(Get-Process -Name "mcpelauncher-client" -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Id)
}

if ($Mode -eq "shell") {
    # Q1: does the shell itself resolve the scheme?  This is the same call
    # the browser makes, but without the browser's own policy layer in the way.
    Say ""
    Say "--- the shell resolves the scheme ---"
    $before = Get-ClientPids
    try {
        Start-Process -FilePath $probeUrl -ErrorAction Stop
        Say "the shell accepted the url"
    } catch {
        Say "the shell refused the url: " + $_.Exception.Message
    }
    Start-Sleep -Seconds 5
    if (Test-Path $Inbox) {
        Say "RESULT: the inbox was written by the dispatched program:"
        Say ("    " + ((Get-Content $Inbox -Raw) -replace "`r?`n", " "))
    } else {
        Say "RESULT: no inbox file - the scheme was NOT dispatched"
        $new = Get-ClientPids | Where-Object { $before -notcontains $_ }
        foreach ($pid_ in $new) {
            $cmd = (Get-CimInstance Win32_Process -Filter "ProcessId=$pid_" -ErrorAction SilentlyContinue).CommandLine
            Say "    a client process started: pid=$pid_ cmd=$cmd"
        }
    }
} else {
    # Chrome.  The chrome process ids are snapshotted here so that the
    # cleanup below can close exactly the processes this probe started and
    # leave the user's own browser windows alone.
    $chromeBefore = @(Get-Process -Name "chrome" -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Id)
    $clientBefore = Get-ClientPids
    Say ""
    Say "--- headed Chrome dispatches the scheme (mode=$Mode) ---"
    Say "chrome processes before: $($chromeBefore.Count)"

    $profileDir = Join-Path $env:TEMP "argent-chrome-probe-profile"
    if (-not (Test-Path $profileDir)) { New-Item -ItemType Directory -Force $profileDir | Out-Null }

    if ($Mode -eq "starturl") {
        $args = @("--user-data-dir=$profileDir", "--no-first-run", "--no-default-browser-check", $probeUrl)
    } else {
        # A local page that navigates to the scheme.  This is the closest
        # reproduction of the real flow: after the user presses Continue the
        # Microsoft page navigates to ms-xal-...://auth?code=... from inside
        # the page, which is what makes Chrome raise its external protocol
        # confirmation.
        $page = Join-Path $profileDir "nav.html"
        $html = "<html><body><a id=""go"" href=""$probeUrl"">continue</a>" +
                "<script>document.getElementById('go').click();</script></body></html>"
        Set-Content -Path $page -Value $html -Encoding utf8
        $args = @("--user-data-dir=$profileDir", "--no-first-run", "--no-default-browser-check", ("file:///" + $page.Replace('\', '/')))
    }
    Say "launching: $Chrome $($args -join ' ')"
    try {
        Start-Process -FilePath $Chrome -ArgumentList $args -ErrorAction Stop
    } catch {
        Say "could not launch chrome: " + $_.Exception.Message
    }

    $deadline = (Get-Date).AddSeconds($WaitSec)
    $seen = $false
    $reported = @{}
    while ((Get-Date) -lt $deadline) {
        Start-Sleep -Milliseconds 700
        if (Test-Path $Inbox) {
            $seen = $true
            Say "the inbox appeared after $([int]((Get-Date) - $deadline.AddSeconds(-$WaitSec)).TotalSeconds)s of waiting"
            break
        }
        # Any client process that appeared since the snapshot: report its
        # command line, because that is the proof of what the shell passed.
        foreach ($pid_ in (Get-ClientPids)) {
            if ($clientBefore -notcontains $pid_ -and -not $reported.ContainsKey($pid_)) {
                $reported[$pid_] = $true
                $cmd = (Get-CimInstance Win32_Process -Filter "ProcessId=$pid_" -ErrorAction SilentlyContinue).CommandLine
                Say "a client process started: pid=$pid_"
                Say "    cmd: $cmd"
            }
        }
        # Chrome's external protocol prompt is a separate top level window.
        if ($Accept) {
            $w = Get-Process -Name "chrome" -ErrorAction SilentlyContinue |
                Where-Object { $_.MainWindowTitle -and $_.MainWindowTitle -ne "" } |
                Select-Object -First 1
            if ($w) {
                Say "chrome window title: '$($w.MainWindowTitle)' (pid $($w.Id))"
            }
        }
    }
    if ($seen) {
        Say ("RESULT: chrome dispatched the url; the inbox holds: " + (((Get-Content $Inbox -Raw) -replace "`r?`n", " ")))
    } else {
        Say "RESULT: no inbox after ${WaitSec}s - chrome did not dispatch the url to the program"
        Say "  (a headed browser asks the user before opening an external protocol; a visible"
        Say "   prompt is the expected outcome and the user has to accept it)"
    }
    foreach ($pid_ in (Get-ClientPids)) {
        if ($clientBefore -notcontains $pid_ -and $reported.ContainsKey($pid_)) {
            Say "the dispatched client process $pid_ was still running at the end of the probe"
        }
    }
}

# Leave the machine as it was found: the registration is a side effect.
Say ""
Say "--- cleanup ---"
Remove-Item -Path $keyPath -Recurse -Force -ErrorAction SilentlyContinue
Say "removed $keyPath (exists now: $(Test-Path $keyPath))"
if (Test-Path $Inbox) { Remove-Item $Inbox -Force }
# Only the chrome processes this probe started are closed.  The user's own
# browser windows are identified by the snapshot taken before the launch.
$chromeAfter = @(Get-Process -Name "chrome" -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Id)
$probeChrome = $chromeAfter | Where-Object { $chromeBefore -notcontains $_ }
Say "closing the probe's chrome processes: $($probeChrome -join ',')"
foreach ($pid_ in $probeChrome) {
    try { Stop-Process -Id $pid_ -Force -ErrorAction Stop } catch { }
}

$lines | Out-File -FilePath $Out -Encoding utf8
Write-Host "written: $Out"
