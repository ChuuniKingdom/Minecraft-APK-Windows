# BETA: fetch missing client build dependencies into emulator-dev\external\
# Run: powershell -File emulator-dev\tools\beta-fetch-externals.ps1
$ErrorActionPreference = "Continue"
$ext = Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) "external"
New-Item -ItemType Directory -Force $ext | Out-Null
Set-Location $ext

# required to compile mcpelauncher-client
$repos = @(
    @{ url = "https://github.com/minecraft-linux/android-support-headers.git"; dir = "android-support-headers" }, # EGL/egl.h, GLES, android/*.h, log.h
    @{ url = "https://github.com/minecraft-linux/argparser.git";               dir = "argparser" },               # CLI parsing
    @{ url = "https://github.com/minecraft-linux/properties-parser.git";       dir = "properties-parser" },       # options.txt
    @{ url = "https://github.com/minecraft-linux/axml-parser.git";             dir = "axml-parser" },             # mcpelauncher-apkinfo links axml_parser (<axml/axml_parser.h>)
    @{ url = "https://github.com/minecraft-linux/simpleipc.git";               dir = "simpleipc" },               # XboxLive + file import RPC (unix socket - may need win32 port)
    @{ url = "https://github.com/minecraft-linux/daemon-server-utils.git";     dir = "daemon-server-utils" },     # with simpleipc
    @{ url = "https://github.com/minecraft-linux/msa-daemon-client.git";       dir = "msa-daemon-client" },       # Xbox Live chain
    @{ url = "https://github.com/minecraft-linux/cll-telemetry.git";           dir = "cll-telemetry" },           # telemetry
    @{ url = "https://github.com/minecraft-linux/filepicker.git";              dir = "filepicker" },              # native file dialog
    @{ url = "https://github.com/minecraft-linux/mcpelauncher-errorwindow.git";dir = "mcpelauncher-errorwindow" } # error popup window
)
foreach ($r in $repos) {
    if (Test-Path $r.dir) { "skip (exists): $($r.dir)"; continue }
    git clone --depth 1 $r.url $r.dir 2>&1 | Select-Object -Last 1
}

# imgui (optional overlay UI) - shallow clone
if (-not (Test-Path "imgui")) {
    git clone --depth 1 --branch v1.91.8 https://github.com/ocornut/imgui.git imgui 2>&1 | Select-Object -Last 1
}

# GLFW 3.4 (game-window GLFW backend; builds with msys2 clang64)
if (-not (Test-Path "glfw")) {
    git clone --depth 1 --branch 3.4 https://github.com/glfw/glfw.git glfw 2>&1 | Select-Object -Last 1
}

# SDL3 (audio backend for the guest libfmod.so; USE_SDL3_AUDIO)
if (-not (Test-Path "sdl3")) {
    git clone --depth 1 --branch release-3.2.16 https://github.com/libsdl-org/SDL.git sdl3 2>&1 | Select-Object -Last 1
}

"=== fetched ==="
Get-ChildItem $ext | Select-Object -ExpandProperty Name
