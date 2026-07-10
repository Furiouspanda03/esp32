@echo off
setlocal
set "ROOT=%~dp0"

echo [ESP32 SecTool] Building firmware...
echo.

powershell -NoProfile -ExecutionPolicy Bypass -Command ^
    ". '%ROOT%tools\idf_env.ps1'; Set-Location '%ROOT%'; idf.py build; exit $LASTEXITCODE"

if %ERRORLEVEL% EQU 0 (
    echo.
    echo [OK] Build succeeded  -  build\jakes_esp32_tool.bin
) else (
    echo.
    echo [ERROR] Build failed. See output above.
)

endlocal
pause
