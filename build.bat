@echo off
rem Usage: build.bat [nosign]   (env CERT_THUMBPRINT = real code-signing cert)
setlocal
cd /d "%~dp0"
for /f "usebackq delims=" %%i in (`powershell -NoProfile -ExecutionPolicy Bypass -File tools\genver.ps1`) do set VER=%%i
set "VSW=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSW%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%i"
if not defined VSROOT (echo [ERROR] MSVC not found. Install: winget install Microsoft.VisualStudio.2022.BuildTools & exit /b 1)
call "%VSROOT%\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist build mkdir build
powershell -NoProfile -ExecutionPolicy Bypass -File tools\mkicon.ps1 || exit /b 1
rc /nologo /i src /i build /fo build\app.res src\app.rc || exit /b 1
cl /nologo /std:c++17 /EHsc /O2 /MT /utf-8 /W3 /DUNICODE /D_UNICODE /Fo:build\ /Fe:build\set-logo_x64.exe src\main.cpp build\app.res /link /SUBSYSTEM:CONSOLE /ENTRY:wWinMainCRTStartup /MANIFEST:NO || exit /b 1
if /i "%1"=="nosign" goto done
powershell -NoProfile -ExecutionPolicy Bypass -File tools\sign.ps1 -File "%~dp0build\set-logo_x64.exe" -Thumbprint "%CERT_THUMBPRINT%" || exit /b 1
:done
echo Build OK: build\set-logo_x64.exe  version %VER%
