@echo off
cd /d "%~dp0"
for /f "usebackq delims=" %%I in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath`) do call "%%I\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /O2 /MT /LD /W3 /utf-8 boot.cpp /link /OUT:ViceHookBoot.dll user32.lib kernel32.lib
