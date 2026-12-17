@echo off
rem Drag your runner folder (the one with mods\ in it) onto this file, or double-click and type it.
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0install.ps1" -Runner "%~1"
