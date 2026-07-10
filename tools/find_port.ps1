# Outputs the first detected ESP32/USB-serial COM port, or empty string if none found.
$devices = Get-WMIObject Win32_PnPEntity | Where-Object {
    $_.Name -match 'CH340|CH341|CP210|FTDI|Silicon Labs|USB Serial|USB-SERIAL'
}

$port = $devices | ForEach-Object {
    if ($_.Name -match 'COM(\d+)') { 'COM' + $Matches[1] }
} | Select-Object -First 1

if (-not $port) {
    # Fallback: any serial port other than COM1
    $port = [System.IO.Ports.SerialPort]::GetPortNames() |
            Where-Object { $_ -ne 'COM1' } |
            Select-Object -First 1
}

Write-Output $port
