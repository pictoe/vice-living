@echo off
rem Vice Living: build ViceLiving.asi. Needs Visual Studio's C++ tools. Kerosene's shared helpers and feature files are
rem compiled in from ..\kerosene (in the repository), else ..\..\kerosene-src, or the KEROSENE variable; see LICENSE-Kerosene.
setlocal
cd /d "%~dp0"
set "K=%~dp0..\kerosene"
if not exist "%K%\src\util.cpp" set "K=%~dp0..\..\kerosene-src"
if defined KEROSENE set "K=%KEROSENE%"
where cl >nul 2>&1 || for /f "usebackq delims=" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do call "%%I\VC\Auxiliary\Build\vcvars64.bat" >nul
if not exist build mkdir build
if not exist "%K%\build\ViceHook.lib" lib /nologo /machine:x64 /def:"%K%\sdk\vicehook\ViceHook.def" /out:build\ViceHook.lib >nul
set "LIBDIR=%K%\build"
if exist build\ViceHook.lib set "LIBDIR=build"
set "SRC="
for %%f in (util game jobs wallet teleport engine_vicehook models i18n nokey trackers spawn myshop vehmods vehpresets metaped wardrobe looks heat) do call set "SRC=%%SRC%% "%K%\src\%%f.cpp""
cl /nologo /MP8 /std:c++17 /O2 /EHa /MT /LD /utf-8 /W3 /Brepro /D_CRT_SECURE_NO_WARNINGS /DKEROSENE_MOD_NAME=\"ViceLiving\" /DKEROSENE_MOD_DIR=L\"ViceLiving\" /I"%K%\sdk\vicehook\inc" /I"%K%\src" /Fobuild\ main.cpp shim.cpp vehspot.cpp src\homes.cpp src\garage.cpp src\businesses.cpp src\staff.cpp src\crew.cpp src\trouble.cpp src\neighbours.cpp src\tenants.cpp src\career.cpp src\crime.cpp src\dealer.cpp src\burglary.cpp src\cleaner.cpp src\counter.cpp src\skies.cpp src\haunt.cpp src\mypics.cpp src\padkeys.cpp src\config.cpp src\phone.cpp src\clothes.cpp src\face.cpp src\fitting.cpp src\livein.cpp src\parts.cpp src\pets.cpp src\modshop.cpp src\garages.cpp src\keys.cpp src\bank.cpp src\doors.cpp src\economy.cpp src\hidpads.cpp src\needs.cpp src\skills.cpp src\addons.cpp src\clips.cpp src\lamps.cpp src\screens.cpp src\party.cpp src\ownclothes.cpp src\salon.cpp src\getlook.cpp src\story.cpp src\backup.cpp src\uiguard.cpp src\welcome.cpp src\notes.cpp src\lang.cpp src\worlds.cpp src\vihomes.cpp src\voices.cpp src\feelings.cpp src\cards.cpp src\backroom.cpp src\night.cpp src\word.cpp src\market.cpp src\auction.cpp src\atdoor.cpp src\standing.cpp src\street.cpp src\prompts.cpp %SRC% /link /Brepro /LIBPATH:"%LIBDIR%" ViceHook.lib user32.lib gdi32.lib /OUT:build\ViceLiving.asi
if errorlevel 1 exit /b 1
echo Built build\ViceLiving.asi
rem ViceLivingLink.asi (plugins\): the VISE plugin that carries Vice Living's messages to Leonida Account (VISE event bus)
cl /nologo /std:c++17 /O2 /EHsc /MT /LD /utf-8 /W3 /Brepro /D_CRT_SECURE_NO_WARNINGS /Fobuild\ link\link.cpp link\js.cpp link\jsre.cpp link\pages.cpp link\paint.cpp link\glass.cpp link\mouse.cpp gdiplus.lib /link /Brepro /OUT:build\ViceLivingLink.asi
if errorlevel 1 exit /b 1
echo Built build\ViceLivingLink.asi
rem ViceLivingPictures.dll (ViceLiving\): gives the game the clothes packs' own pictures
cl /nologo /std:c++17 /O2 /EHsc /MT /LD /utf-8 /W3 /Brepro /Fobuild\ pictures\pictures.cpp ole32.lib windowscodecs.lib /link /Brepro /OUT:build\ViceLivingPictures.dll
if errorlevel 1 exit /b 1
echo Built build\ViceLivingPictures.dll
