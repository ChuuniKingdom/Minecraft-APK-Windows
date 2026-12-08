@echo off
rem ============================================================
rem  Removes the double-click association registered by
rem  register-pack-handler.bat (HKCU keys written by us only).
rem ============================================================
setlocal
cd /d "%~dp0"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0register-pack-handler.ps1" -Unregister
pause
endlocal
