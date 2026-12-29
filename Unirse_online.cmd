@echo off
setlocal
set "script=%~dp0Tools\Online.ps1"
if exist "%~dp0Online.ps1" set "script=%~dp0Online.ps1"
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%script%" -Mode Join
if errorlevel 1 (
    pause
    exit /b 1
)
exit /b 0
