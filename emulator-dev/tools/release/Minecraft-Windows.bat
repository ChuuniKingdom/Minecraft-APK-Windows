@echo off
title Minecraft (Minecraft-APK-Windows)
rem ============================================================
rem  Minecraft-APK-Windows launcher (beginner flow)
rem  1) unzip this package   2) put your legally obtained
rem     Minecraft .apk into the "apk" folder   3) double-click me
rem ============================================================
setlocal
cd /d "%~dp0"
if not exist "launch.ps1" (
  echo [ERROR] launch.ps1 not found. Unzip the whole package first.
  pause
  exit /b 1
)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0launch.ps1"
if errorlevel 1 pause
endlocal
