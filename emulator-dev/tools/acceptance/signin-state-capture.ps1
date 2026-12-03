param(
    # Starts the client with an existing data dir and captures the menu after
    # the sign-in session in that data dir has been restored.  The picture
    # answers one question: does the game show the signed-in account?
    [string]$Exe = "C:\Users\GALLERIA_USER\AppData\Local\Temp\alpha7-final\mcpelauncher-client.exe",
    [string]$WorkDir = "C:\Users\GALLERIA_USER\AppData\Local\Temp\alpha7-final",
    [string]$GameDir = "C:\Users\GALLERIA_USER\Desktop\Minecraft emulator\emulator-dev\android-root\game",
    [string]$DataDir = "C:\Users\GALLERIA_USER\AppData\Local\Temp\argent-signin-alpha7-data",
    [string]$Out = "C:\Users\GALLERIA_USER\AppData\Local\Temp\argent-signedin-check.png",
    [int]$WaitSec = 55
)

$ErrorActionPreference = 'Continue'
$here = $PSScriptRoot
Add-Type -AssemblyName System.Drawing
Add-Type -Path (Join-Path $here "nimbus-capture.cs") -ReferencedAssemblies "System.Drawing" -ErrorAction Stop

$outFile = Join-Path $here "acc-signin-state.out.txt"
$errFile = Join-Path $here "acc-signin-state.err.txt"
foreach ($f in @($outFile, $errFile)) { if (Test-Path $f) { Remove-Item $f -Force } }

$env:PATH = "C:\msys64\clang64\bin;" + $env:PATH
Remove-Item Env:MCPELAUNCHER_XBL_STUB_XAL -ErrorAction SilentlyContinue
Remove-Item Env:MCPELAUNCHER_XBL_GUEST_XAL -ErrorAction SilentlyContinue
$env:MCPELAUNCHER_POLL_REAL = "3"

$p = Start-Process -FilePath $Exe -ArgumentList @("--game-dir", "`"$GameDir`"", "--data-dir", "`"$DataDir`"") `
    -WorkingDirectory $WorkDir -RedirectStandardOutput $outFile -RedirectStandardError $errFile -PassThru
$null = $p.Handle
Write-Host "client started pid=$($p.Id); waiting $WaitSec s for the menu"
Start-Sleep -Seconds $WaitSec

$game = [NimbusCapture]::FindLargestByPid([uint32]$p.Id)
if ($game -ne [IntPtr]::Zero) {
    $err = ""
    $metrics = [NimbusCapture]::Shot($game, $Out, "screen", [ref]$err)
    Write-Host "capture: $metrics err=$err -> $Out"
} else {
    Write-Host "no client window was found"
}

if (-not $p.HasExited) { try { $p.Kill() } catch { } ; $p.WaitForExit() }
Write-Host "done"
