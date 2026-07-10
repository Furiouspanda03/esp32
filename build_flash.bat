@echo off
setlocal enabledelayedexpansion
set "ROOT=%~dp0"

echo ============================================
echo  ESP32 SecTool  -  Build + Flash
echo ============================================
echo.

:: ── 1. Auto-detect COM port ───────────────────
if not "%1"=="" (
    set "PORT=%1"
    echo [1/3] Port override: !PORT!
    goto :build
)

echo [1/3] Detecting COM port...
for /f "usebackq delims=" %%P in (`powershell -NoProfile -ExecutionPolicy Bypass -File "%ROOT%tools\find_port.ps1"`) do set "PORT=%%P"

if not defined PORT (
    set "PORT=COM5"
    echo       No device found, defaulting to COM5.
) else (
    echo       Found: !PORT!
)

:: ── 2. Build ──────────────────────────────────
:build
echo.
echo [2/3] Building...
echo.

powershell -NoProfile -ExecutionPolicy Bypass -Command ^
    ". '%ROOT%tools\idf_env.ps1'; Set-Location '%ROOT%'; idf.py build; exit $LASTEXITCODE"

if %ERRORLEVEL% NEQ 0 (
    echo.
    echo [ERROR] Build failed. Aborting flash.
    pause & exit /b 1
)

echo.
echo       Build OK.

:: ── 3. Flash ──────────────────────────────────
echo.
echo [3/3] Flashing to !PORT!...
echo.

powershell -NoProfile -ExecutionPolicy Bypass -Command ^
    ". '%ROOT%tools\idf_env.ps1'; Set-Location '%ROOT%'; idf.py -p !PORT! flash; exit $LASTEXITCODE"

if %ERRORLEVEL% EQU 0 (
    echo.
    echo ============================================
    echo  DONE  ^|  !PORT!
    echo ============================================
    echo.
    echo  WiFi AP:   ESP32-SecTool
    echo  Password:  sectools1
    echo  URL:       http://192.168.4.1
    echo  Login:     admin / esp32sec
    echo.
    echo  Run  monitor.bat  to see serial output.
) else (
    echo.
    echo [ERROR] Flash failed on !PORT!
    echo         Usage:  build_flash.bat COM3
)

endlocal
pause
