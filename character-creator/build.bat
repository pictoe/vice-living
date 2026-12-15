@echo off
rem Character Creator: build CharacterCreator.asi. Needs Visual Studio's C++ tools. Kerosene's shared helpers and menu
rem are compiled in from ..\kerosene (in the repository), else ..\..\kerosene-src, or the KEROSENE variable; see LICENSE-Kerosene.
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
for %%f in (util game jobs metaped wardrobe ui engine_vicehook i18n models looks wallet spawn) do call set "SRC=%%SRC%% "%K%\src\%%f.cpp""
cl /nologo /std:c++17 /O2 /EHsc /MT /LD /utf-8 /W3 /Brepro /D_CRT_SECURE_NO_WARNINGS /DKEROSENE_CREATOR_MOD /DKEROSENE_MOD_BRANDED=0 /DKEROSENE_MOD_NAME=\"CharacterCreator\" /DKEROSENE_MOD_DIR=L\"CharacterCreator\" /DKEROSENE_MOD_WORDMARK=\"CHARACTER\040CREATOR\" /I"%K%\sdk\vicehook\inc" /I"%K%\src" /Fobuild\ main.cpp shim.cpp src\creator.cpp src\creator_research.cpp src\garments.cpp %SRC% /link /Brepro /LIBPATH:"%LIBDIR%" ViceHook.lib user32.lib gdi32.lib /OUT:build\CharacterCreator.asi
if errorlevel 1 exit /b 1
echo Built build\CharacterCreator.asi
