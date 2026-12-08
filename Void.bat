@echo off
setlocal

set "void_editor=%~dp0bin\Void\Void.exe"
if not exist "%void_editor%" (
    echo Finish the Void editor build, then open this launcher again.
    echo Expected executable: "%void_editor%"
    pause
    exit /b 1
)

start "" "%void_editor%" %*
