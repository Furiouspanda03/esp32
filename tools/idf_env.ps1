# Activates ESP-IDF v6.0.2 and adds Git to PATH.
# Source this script (. .\tools\idf_env.ps1) before running idf.py commands.
. 'C:\Espressif\tools\Microsoft.v6.0.2.PowerShell_profile.ps1'
$env:PATH = 'C:\Program Files\Git\cmd;' + $env:PATH
