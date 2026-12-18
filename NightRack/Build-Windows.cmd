@echo off
setlocal
cd /d "%~dp0"
cmake -S . -B build-win -G "Visual Studio 17 2022" -A x64 || exit /b 1
cmake --build build-win --config Release --target NightRack_VST3 NightRack_Standalone --parallel 2 || exit /b 1
set "ISCC=%ProgramFiles(x86)%\Inno Setup 6\ISCC.exe"
if not exist "%ISCC%" (echo Install Inno Setup 6 first & exit /b 1)
"%ISCC%" Windows.iss || exit /b 1
echo Installer: dist\NightRack-Setup-Win64.exe
