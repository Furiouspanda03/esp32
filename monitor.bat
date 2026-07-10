@echo off
setlocal enabledelayedexpansion
set "ROOT=%~dp0"

if not "%1"=="" (
    set "PORT=%1"
    goto :do_monitor
)

echo [ESP32 SecTool] Auto-detecting COM port...
for /f "usebackq delims=" %%P in (`powershell -NoProfile -ExecutionPolicy Bypass -File "%ROOT%tools\find_port.ps1"`) do set "PORT=%%P"

if not defined PORT (
    echo [WARN] Defaulting to COM5.
    set "PORT=COM5"
) else (
    echo [OK]   Detected: !PORT!
)

:do_monitor
echo [ESP32 SecTool] Serial monitor on !PORT!  (Ctrl+] to exit)
echo.

powershell -NoProfile -ExecutionPolicy Bypass -Command ^
    ". '%ROOT%tools\idf_env.ps1'; Set-Location '%ROOT%'; idf.py -p !PORT! monitor"

endlocal
