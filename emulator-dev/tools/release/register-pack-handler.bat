@echo off
rem ============================================================
rem  Registers double-click open for .mcworld/.mcpack/.mcaddon
rem  (user-level registry only, no admin rights needed).
rem  After this, double-clicking such a file imports it into
rem  the mods folder of this install, like normal Minecraft.
rem  Undo with unregister-pack-handler.bat
rem ============================================================
setlocal
cd /d "%~dp0"
if not exist "pack-import-onclick.ps1" (
  echo [ERROR] pack-import-onclick.ps1 not found. Unzip the whole package first.
  pause
  exit /b 1
)
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0register-pack-handler.ps1" -Register
pause
endlocal
