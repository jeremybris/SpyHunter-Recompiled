@echo off
setlocal
rem Windows release: release.bat [version] makes SpyHunter-<version>-Windows-x64.zip from the Windows build. No game code
rem goes in it: the first start builds that from the player's copy.
set "GAME_EXE=SpyHunter"
cd /d "%~dp0"
set "OUT=out\build\release"
set "ZIP=%GAME_EXE%-Windows-x64.zip"
if not "%~1"=="" set "ZIP=%GAME_EXE%-%~1-Windows-x64.zip"
set "PATH=%PATH%;%ProgramFiles%\7-Zip"
where 7z >nul 2>nul || (echo 7z not found: install 7-Zip & exit /b 1)
set "D3DCOMPILER=%ProgramFiles(x86)%\Windows Kits\10\Redist\D3D\x64\d3dcompiler_47.dll"
if not exist "%D3DCOMPILER%" (echo d3dcompiler_47.dll not found: install the Windows SDK from the Visual Studio Installer & exit /b 1)
rem the Visual C++ runtime beside the executables, so a fresh Windows install needs nothing more
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSDIR=%%i"
for /d %%v in ("%VSDIR%\VC\Redist\MSVC\1*") do for /d %%c in ("%%v\x64\Microsoft.VC*.CRT") do set "VCRUNTIME=%%c"
if not exist "%VCRUNTIME%\vcruntime140.dll" (echo Visual C++ runtime not found: install Visual Studio with the C++ workload & exit /b 1)
if not exist "%OUT%\%GAME_EXE%.exe" call tools\build.bat || exit /b 1
rem the configure step writes where the SDK is
set /p SDK=<"%OUT%\sdk_dir.txt"
del /q "%ZIP%" 2>nul
rem an empty assets folder beside the exe, where the game (files or .iso) goes
rd /s /q "%OUT%\release" 2>nul
mkdir "%OUT%\release\assets"
rem xbe_recomp.exe needs its own copy of the runtime, Windows only looks beside the exe it starts
del /q "%OUT%\compiler\*.dll" 2>nul
for %%f in (msvcp140 vcruntime140 vcruntime140_1) do copy /y "%VCRUNTIME%\%%f.dll" "%OUT%\compiler\" >nul
rem the SDK's licence goes with the SDK's code
copy /y "%SDK%\LICENSE" "%OUT%\compiler\LICENSE" >nul
rem RecompLauncher reads recomplauncher.json from the top of the zip, beside the exe. The compiler folder goes without
rem its work folder, which holds the game's translated code
7z a "%ZIP%" ".\%OUT%\%GAME_EXE%.exe" ".\%OUT%\%GAME_EXE%Classic.exe" .\recomplauncher.json ".\%OUT%\release\assets" ".\%OUT%\compiler" ".\%OUT%\dxcompiler.dll" ".\%OUT%\dxil.dll" .\README.md .\LICENSE "%SDK%\THIRD_PARTY.txt" "%D3DCOMPILER%" "%VCRUNTIME%\msvcp140.dll" "%VCRUNTIME%\vcruntime140.dll" "%VCRUNTIME%\vcruntime140_1.dll" -xr!work >nul || exit /b 1
echo %ZIP%
