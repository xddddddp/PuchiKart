@echo off
setlocal
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0Tools\UE.ps1" -Mode Package -EngineRoot "%~1"
if errorlevel 1 (
    pause
    exit /b 1
)
echo Consulta los mensajes anteriores y Saved\Logs.
pause
exit /b 0
