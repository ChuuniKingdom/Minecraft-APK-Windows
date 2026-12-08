@echo off
title Minecraft (firewall setup - optional)
rem ============================================================
rem  OPTIONAL one-time step for MULTIPLAYER (external servers).
rem
rem  Multiplayer servers send their replies back to your PC as
rem  incoming UDP packets. Windows Firewall blocks incoming
rem  packets by default, so joining external servers (The Hive,
rem  Galaxite, ...) can stop at "InitialConnection" errors even
rem  when everything else works.
rem
rem  This script asks first, then adds exactly two rules that
rem  allow INBOUND traffic for THIS folder's mcpelauncher-client.exe
rem  (one TCP + one UDP). Nothing else is changed, nothing is
rem  installed, and you can remove the rules any time with:
rem    netsh advfirewall firewall delete rule name="Minecraft APK Windows (client TCP)"
rem    netsh advfirewall firewall delete rule name="Minecraft APK Windows (client UDP)"
rem ============================================================
setlocal
cd /d "%~dp0"
if not exist "mcpelauncher-client.exe" (
  echo [ERROR] mcpelauncher-client.exe not found. Unzip the whole package first.
  pause
  exit /b 1
)
net session >nul 2>&1
if errorlevel 1 (
  echo [ERROR] Administrator rights are needed to change the firewall.
  echo         Close this window, right-click this file and choose
  echo         "Run as administrator", then press Y at the question.
  pause
  exit /b 1
)
echo This will ADD two Windows Firewall rules allowing INBOUND traffic
echo for this folder's mcpelauncher-client.exe only:
echo   - "Minecraft APK Windows (client TCP)"
echo   - "Minecraft APK Windows (client UDP)"
echo You can delete them later with the netsh commands shown at the top
echo of this file. Single-player play never needed these rules.
echo.
choice /C YN /M "Add the two firewall rules now"
if errorlevel 2 (
  echo Cancelled. Nothing was changed.
  pause
  exit /b 0
)
netsh advfirewall firewall add rule dir=in action=allow enable=yes program="%~dp0mcpelauncher-client.exe" protocol=tcp name="Minecraft APK Windows (client TCP)"
netsh advfirewall firewall add rule dir=in action=allow enable=yes program="%~dp0mcpelauncher-client.exe" protocol=udp name="Minecraft APK Windows (client UDP)"
if errorlevel 1 (
  echo [ERROR] netsh returned an error. Make sure you ran this file as
  echo         administrator ^(right-click -^> Run as administrator^).
  pause
  exit /b 1
)
echo.
echo Done. The two rules were added. You can now start the game with
echo Minecraft-Windows.bat ^(or run-with-nettrace.bat to also record a
echo network log while testing multiplayer^).
pause
endlocal
