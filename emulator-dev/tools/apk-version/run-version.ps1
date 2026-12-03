# Run the Windows client against one extracted APK version and capture the log.
#
# Usage:
#   powershell -File run-version.ps1 -Version 1.26.45.1 -GameDir <dir> `
#              -DataDir <dir> -Exe <client.exe> [-TimeoutSec 70]
#
# Prints a one line verdict plus the tail of the log so a failing version
# can be compared against a working one.
param(
    [Parameter(Mandatory = $true)][string]$Version,
    [Parameter(Mandatory = $true)][string]$GameDir,
    [Parameter(Mandatory = $true)][string]$DataDir,
    [Parameter(Mandatory = $true)][string]$Exe,
    [int]$TimeoutSec = 70,
    [string]$LogFile = ''
)

$ErrorActionPreference = 'Stop'
$GameDir = (Resolve-Path -LiteralPath $GameDir).Path
if (-not (Test-Path -LiteralPath $Exe)) { Write-Host "RUN ${Version}: client missing: $Exe"; exit 2 }
if (-not (Test-Path -LiteralPath $DataDir)) { New-Item -ItemType Directory -Force -Path $DataDir | Out-Null }
if (-not $LogFile) {
    $LogFile = Join-Path ([System.IO.Path]::GetTempPath()) ("apkver-run-" + $Version + ".log")
}
if (Test-Path -LiteralPath $LogFile) { Remove-Item -LiteralPath $LogFile -Force -Confirm:$false }

# the guest's select() spin is the main CPU burner; the port ships a knob
# for it and the release launcher sets it too
$env:MCPELAUNCHER_POLL_REAL = '3'

# the client links against the MSYS2 runtime DLLs; without this the process
# dies with STATUS_DLL_NOT_FOUND (0xC0000135) before main() runs
$msysBin = 'C:\msys64\clang64\bin'
if (Test-Path -LiteralPath $msysBin) {
    $env:PATH = $msysBin + ';' + $env:PATH
}

# -dg/-dd stay relative: absolute native argv paths with non-ASCII characters
# upset the CRT narrow command-line conversion on this machine.
# ([System.IO.Path]::GetRelativePath does not exist on .NET Framework 4.x)
$dataFull = (Resolve-Path -LiteralPath $DataDir).Path
$fromUri = [Uri]($GameDir.TrimEnd('\') + '\')
$toUri = [Uri]($dataFull.TrimEnd('\') + '\')
$relData = [Uri]::UnescapeDataString($fromUri.MakeRelativeUri($toUri).ToString()).Replace('/', '\')

$psi = New-Object System.Diagnostics.ProcessStartInfo
$psi.FileName = $Exe
# no quoting: the port's own option parser does not strip a trailing quote
# from the value, and the temp path has no spaces anyway
$psi.Arguments = "-dg . -dd $relData"
$psi.WorkingDirectory = $GameDir
$psi.UseShellExecute = $false
$psi.RedirectStandardOutput = $true
$psi.RedirectStandardError = $true

$proc = New-Object System.Diagnostics.Process
$proc.StartInfo = $psi
$sb = New-Object System.Text.StringBuilder
$onOut = Register-ObjectEvent -InputObject $proc -EventName OutputDataReceived -Action {
    if ($null -ne $EventArgs.Data) { [void]$Event.MessageData.AppendLine($EventArgs.Data) }
} -MessageData $sb
$onErr = Register-ObjectEvent -InputObject $proc -EventName ErrorDataReceived -Action {
    if ($null -ne $EventArgs.Data) { [void]$Event.MessageData.AppendLine($EventArgs.Data) }
} -MessageData $sb

[void]$proc.Start()
$proc.BeginOutputReadLine()
$proc.BeginErrorReadLine()
$sw = [System.Diagnostics.Stopwatch]::StartNew()
$exited = $proc.WaitForExit($TimeoutSec * 1000)
$sw.Stop()
if (-not $exited) {
    try { $proc.Kill($true) } catch { }
    $proc.WaitForExit(5000) | Out-Null
    $verdict = "TIMEOUT after ${TimeoutSec}s"
    $code = -1
} else {
    $code = $proc.ExitCode
    $verdict = "exited code=$code after $([int]$sw.Elapsed.TotalSeconds)s"
}
Start-Sleep -Milliseconds 300
Unregister-Event -SourceIdentifier $onOut.Name -ErrorAction SilentlyContinue
Unregister-Event -SourceIdentifier $onErr.Name -ErrorAction SilentlyContinue
[System.IO.File]::WriteAllText($LogFile, $sb.ToString())

$text = $sb.ToString()
$markers = @(
    'Game version:',
    'Minecraft Version Code:',
    'libminecraftpe.so',
    'SELFTEST',
    'ERROR',
    'error',
    'FATAL',
    'crash',
    'SIGNIN',
    'sign-in',
    'Character',
    'abort',
    'Unhandled'
)
$hits = @()
foreach ($m in $markers) {
    $n = ([regex]::Matches($text, [regex]::Escape($m))).Count
    if ($n -gt 0) { $hits += "$m=$n" }
}
Write-Host "RUN ${Version} : $verdict"
Write-Host ("  markers: " + ($hits -join ' '))
Write-Host "  log: $LogFile"
exit 0
