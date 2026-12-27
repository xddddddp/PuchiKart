@echo off
setlocal
set "script=%~dp0Tools\Session.ps1"
if exist "%~dp0Session.ps1" set "script=%~dp0Session.ps1"
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%script%" -Mode Local
if errorlevel 1 (
    pause
    exit /b 1
)
exit /b 0
