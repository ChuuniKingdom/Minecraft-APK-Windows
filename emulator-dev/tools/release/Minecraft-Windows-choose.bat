@echo off
title Minecraft (Minecraft-APK-Windows) - version selection
rem ============================================================
rem  Same as Minecraft-Windows.bat, but always asks which APK
rem  (which Minecraft version) to run.  Use this one after you
rem  put a newer or an older APK into the "apk" folder.
rem ============================================================
setlocal
cd /d "%~dp0"
if not exist "launch.ps1" (
  echo [ERROR] launch.ps1 not found. Unzip the whole package first.
  pause
  exit /b 1
)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0launch.ps1" -Menu
if errorlevel 1 pause
endlocal
