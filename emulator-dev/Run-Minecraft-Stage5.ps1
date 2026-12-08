# MCEmulator - run mcpelauncher-client against android-root\game (BETA)
# CWD trick: PathHelper detects lib/x86_64/libminecraftpe.so in the working
# directory and uses it as the game dir (AndroidManifest.xml + libs + assets).
# -dd points the data dir at android-root\data (options.txt, fake proc/sys).
param(
    [string]$BuildDirectory = 'build-stage5',
    [string]$LogFile = ''
)
$ErrorActionPreference = 'Continue'
$dev = $PSScriptRoot
$game = Join-Path $dev 'android-root\game'
$data = Join-Path $dev 'android-root\data'
$build = if ([System.IO.Path]::IsPathRooted($BuildDirectory)) {
    $BuildDirectory
} else {
    Join-Path $dev $BuildDirectory
}
$exe  = Join-Path $build 'client\mcpelauncher-client.exe'
$log = if (-not [string]::IsNullOrWhiteSpace($LogFile)) {
    if ([System.IO.Path]::IsPathRooted($LogFile)) {
        $LogFile
    } else {
        Join-Path $dev $LogFile
    }
}

if (-not (Test-Path $exe))   { Write-Host "STAGE5 RUN FAILED: client not built ($exe)"; exit 1 }
if (-not (Test-Path (Join-Path $game 'lib\x86_64\libminecraftpe.so'))) {
    Write-Host "STAGE5 RUN FAILED: game dir not ready (run tools\beta-setup-androidroot.ps1)"; exit 1
}
New-Item -ItemType Directory -Force $data | Out-Null
New-Item -ItemType Directory -Force (Join-Path $data 'games\com.mojang\minecraftpe') | Out-Null
if ($log) {
    $logParent = Split-Path -Parent $log
    if ($logParent) { New-Item -ItemType Directory -Force $logParent | Out-Null }
    if (Test-Path $log) { Remove-Item $log -Force -Confirm:$false }
    Set-Content -LiteralPath $log -Value "STAGE5 run - $(Get-Date -Format s)" -Encoding UTF8
}

$msys = 'C:\msys64'
$env:PATH = (Join-Path $msys 'clang64\bin') + ';' + $env:PATH

Push-Location $game
try {
    $exit = 1
    Write-Host "launching: $exe (game=$game data=$data)"
    if ($log) { Add-Content -LiteralPath $log -Value "launching: $exe (game=$game data=$data)" }
    # Keep both paths relative to the game CWD. Passing -dd alone replaces
    # PathHelper's CWD-derived game directory with the data directory, and absolute
    # native argv paths needlessly expose the non-ASCII installation path to the
    # CRT's narrow command-line conversion.
    if ($log) {
        & $exe -dg . -dd ../data -ww 1920 -wh 1080 @args 2>&1 |
            ForEach-Object {
                $line = "$_"
                Write-Host $line
                Add-Content -LiteralPath $log -Value $line
            }
        $exit = $LASTEXITCODE
    } else {
        & $exe -dg . -dd ../data -ww 1920 -wh 1080 @args
        $exit = $LASTEXITCODE
    }
    if ($log) { Add-Content -LiteralPath $log -Value "STAGE5_RUN_EXIT=$exit" }
} finally {
    Pop-Location
}
exit $exit
