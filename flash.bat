@echo off
setlocal enabledelayedexpansion
set "ROOT=%~dp0"

:: Manual port override:  flash.bat COM3
if not "%1"=="" (
    set "PORT=%1"
    echo [INFO] Using port: !PORT!
    goto :do_flash
)

echo [ESP32 SecTool] Auto-detecting COM port...
for /f "usebackq delims=" %%P in (`powershell -NoProfile -ExecutionPolicy Bypass -File "%ROOT%tools\find_port.ps1"`) do set "PORT=%%P"

if not defined PORT (
    echo [WARN] No device found. Defaulting to COM5.
    set "PORT=COM5"
) else (
    echo [OK]   Detected: !PORT!
)

:do_flash
echo [ESP32 SecTool] Flashing to !PORT!...
echo.

powershell -NoProfile -ExecutionPolicy Bypass -Command ^
    ". '%ROOT%tools\idf_env.ps1'; Set-Location '%ROOT%'; idf.py -p !PORT! flash; exit $LASTEXITCODE"

if %ERRORLEVEL% EQU 0 (
    echo.
    echo [OK] Flash complete on !PORT!
    echo.
    echo      WiFi:     ESP32-SecTool  /  sectools1
    echo      Browser:  http://192.168.4.1
    echo      Login:    admin / esp32sec
) else (
    echo.
    echo [ERROR] Flash failed on !PORT!
    echo         Try:  flash.bat COM3
)

endlocal
pause
