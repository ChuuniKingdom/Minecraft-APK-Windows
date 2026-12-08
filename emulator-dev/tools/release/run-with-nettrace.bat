@echo off
title Minecraft (network trace mode)
rem ============================================================
rem  NET_TRACE monitoring launch (for debugging connection failures)
rem    - Sets MCPELAUNCHER_NET_TRACE=1 / MCPELAUNCHER_SELECT_TRACE=1 and launches.
rem    - Records the network log (stderr) line by line in nettrace.log (previous run is preserved as nettrace-previous.log).
rem    - alpha13 payload inclusion candidate (§103: setsockopt has no trace / read fallback also has no trace, so capture the user-side run trace with this)
rem ============================================================
setlocal
cd /d "%~dp0"
if not exist "launch.ps1" (
  echo [ERROR] launch.ps1 not found. Unzip the whole package first.
  pause
  exit /b 1
)
set MCPELAUNCHER_NET_TRACE=1
set MCPELAUNCHER_SELECT_TRACE=1
if exist "%~dp0nettrace.log" copy /y "%~dp0nettrace.log" "%~dp0nettrace-previous.log" >nul
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0launch.ps1" 2> "%~dp0nettrace.log"
echo.
echo Log saved to nettrace.log in the same folder.
if errorlevel 1 pause
endlocal
