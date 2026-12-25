@echo off
setlocal
rem Takes Vice Living out of the game folder and keeps your homes, cars and outfits. Drag the game folder onto this file, or double-click it.
if not exist "%~dp0install.ps1" (
  echo This file was opened inside the zip, so the rest of Vice Living isn't beside it.
  echo Right-click the ViceLiving zip, choose Extract All, and run Uninstall.cmd from the extracted folder.
  if not defined VL_NO_PAUSE pause
  exit /b 1
)
rem From a PowerShell 7 window, Windows PowerShell would look for its own commands in the wrong place.
set "PSModulePath="
powershell -NoProfile -ExecutionPolicy Bypass -STA -File "%~dp0install.ps1" -Uninstall -Runner "%~1"
exit /b %errorlevel%
