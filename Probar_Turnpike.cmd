@echo off
setlocal
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0Tools\UE.ps1" -Mode Test -DemoTrack Turnpike -EngineRoot "%~1"
if errorlevel 1 (
    pause
    exit /b 1
)
exit /b 0
