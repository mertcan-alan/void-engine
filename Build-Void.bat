@echo off
setlocal

set "root=%~dp0"
set "build_script=%root%misc\void\build-windows.ps1"

if not exist "%build_script%" (
    echo Build script not found: "%build_script%"
    pause
    exit /b 1
)

powershell.exe -NoProfile -ExecutionPolicy RemoteSigned -File "%build_script%" %*
if errorlevel 1 (
    echo.
    echo Void build failed.
    if "%~1"=="" pause
    exit /b 1
)

echo.
echo Void build succeeded: "%root%bin\Void\Void.exe"
echo Run "%root%Void.bat" to launch Void.
if "%~1"=="" pause
