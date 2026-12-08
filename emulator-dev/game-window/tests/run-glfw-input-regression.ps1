[CmdletBinding()]
param(
    [string]$Compiler = "C:\msys64\clang64\bin\c++.exe",
    [string]$OutputDirectory = "",
    [switch]$Release
)

$ErrorActionPreference = "Stop"

$gameWindow = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot ".."))
$emulatorDev = [IO.Path]::GetFullPath((Join-Path $gameWindow ".."))
if([string]::IsNullOrWhiteSpace($OutputDirectory)) {
    $OutputDirectory = Join-Path $emulatorDev "build-input-tests"
}
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null

if(-not (Test-Path $Compiler -PathType Leaf)) {
    throw "Compiler not found: $Compiler"
}

$executableName = "glfw-input-regression.exe"
if($Release) {
    $executableName = "glfw-input-regression-release.exe"
}
$executable = Join-Path $OutputDirectory $executableName
# The test uses the compiler's libc++/libunwind DLLs at runtime.
$compilerBin = Split-Path $Compiler -Parent
if(-not (($env:PATH -split ';') -contains $compilerBin)) {
    $env:PATH = $compilerBin + ";" + $env:PATH
}
$optimization = "-O0"
if($Release) {
    $optimization = "-O3"
}
$arguments = @(
    "-std=gnu++17",
    $optimization,
    "-g",
    "-Wall",
    "-Wextra",
    "-Wno-unused-parameter",
    "-Wno-missing-field-initializers",
    "-Wno-delete-non-abstract-non-virtual-dtor",
    "-I" + (Join-Path $gameWindow "include"),
    "-I" + (Join-Path $gameWindow "src"),
    "-I" + (Join-Path $emulatorDev "external\glfw\include"),
    (Join-Path $PSScriptRoot "glfw_input_regression.cpp"),
    (Join-Path $gameWindow "src\window_glfw.cpp"),
    (Join-Path $gameWindow "src\joystick_manager_glfw.cpp"),
    "-o",
    $executable
)
if($Release) {
    $arguments = @("-DNDEBUG") + $arguments
}

& $Compiler @arguments
if($LASTEXITCODE -ne 0) {
    throw "GLFW input regression build failed with exit code $LASTEXITCODE"
}

& $executable
if($LASTEXITCODE -ne 0) {
    throw "GLFW input regression test failed with exit code $LASTEXITCODE"
}
