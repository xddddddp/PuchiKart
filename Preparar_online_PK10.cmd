@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Tools\ConfigurarPK10.ps1" -PK9 "%~1"
if errorlevel 1 (
    pause
    exit /b 1
)
pause
