<#
.SYNOPSIS
    Windows Setup Helper for SmartBusSystem (ESP32)
.DESCRIPTION
    Checks COM ports (USB-UART drivers), Arduino IDE / arduino-cli availability,
    and optionally installs the ESP32 core plus required Arduino libraries.
#>

$ErrorActionPreference = 'Continue'
$ProjectRoot = $PSScriptRoot
$Esp32Url = 'https://espressif.github.io/arduino-esp32/package_esp32_index.json'

Write-Host '================================================================' -ForegroundColor Cyan
Write-Host '  Smart Bus System (ESP32) - Windows Setup & Dependency Helper  ' -ForegroundColor Cyan
Write-Host '================================================================' -ForegroundColor Cyan
Write-Host "Project Folder: $ProjectRoot"
Write-Host ''

# 1. Detect connected COM ports
Write-Host '[1/4] Checking connected Serial/COM ports...' -ForegroundColor Yellow
$ports = Get-CimInstance Win32_PnPEntity -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -match '\(COM\d+\)' } |
    Select-Object -ExpandProperty Name

if ($ports) {
    foreach ($p in $ports) {
        Write-Host "  Found: $p" -ForegroundColor Green
    }
} else {
    Write-Host '  No active COM ports detected.' -ForegroundColor DarkYellow
    Write-Host '  If ESP32 is plugged in, install the CP210x (Silicon Labs) or CH340 USB driver'
    Write-Host '  and use a USB DATA cable (not a charge-only cable).'
}
Write-Host ''

# 2. Check Arduino IDE installation
Write-Host '[2/4] Checking Arduino IDE installation...' -ForegroundColor Yellow
$idePaths = @(
    "$env:LOCALAPPDATA\Programs\Arduino IDE\Arduino IDE.exe",
    "${env:ProgramFiles}\Arduino IDE\Arduino IDE.exe",
    "${env:ProgramFiles(x86)}\Arduino\arduino.exe"
)
$foundIde = $idePaths | Where-Object { Test-Path $_ } | Select-Object -First 1

if ($foundIde) {
    Write-Host "  Found Arduino IDE: $foundIde" -ForegroundColor Green
} else {
    Write-Host '  Arduino IDE not found in default Windows locations.' -ForegroundColor DarkYellow
    if (Get-Command winget -ErrorAction SilentlyContinue) {
        $ansIde = Read-Host '  Install Arduino IDE 2.x now using winget? [y/N]'
        if ($ansIde -match '^[Yy]') {
            winget install --id ArduinoSA.IDE.2 -e --source winget
        }
    } else {
        Write-Host '  Download Arduino IDE for Windows from: https://www.arduino.cc/en/software'
    }
}
Write-Host ''

# 3. Check arduino-cli for automated core + library setup
Write-Host '[3/4] Checking arduino-cli for automated ESP32 & library setup...' -ForegroundColor Yellow
$cliCmd = Get-Command arduino-cli -ErrorAction SilentlyContinue
if (-not $cliCmd -and (Get-Command winget -ErrorAction SilentlyContinue)) {
    $ansCli = Read-Host '  arduino-cli not found. Install arduino-cli via winget to auto-install ESP32 libraries? [y/N]'
    if ($ansCli -match '^[Yy]') {
        winget install --id ArduinoSA.CLI -e --source winget
        $env:Path = [Environment]::GetEnvironmentVariable('Path', 'Machine') + ';' + [Environment]::GetEnvironmentVariable('Path', 'User')
        $cliCmd = Get-Command arduino-cli -ErrorAction SilentlyContinue
    }
}

if ($cliCmd) {
    Write-Host "  Using: $($cliCmd.Source)" -ForegroundColor Green
    $configFile = Join-Path $env:LOCALAPPDATA 'Arduino15\arduino-cli.yaml'
    if (-not (Test-Path $configFile)) {
        arduino-cli config init | Out-Null
    }

    Write-Host '  Adding Espressif ESP32 Boards Manager URL...'
    arduino-cli config add board_manager.additional_urls $Esp32Url
    if ($LASTEXITCODE -ne 0) {
        Write-Host '  [Note] ESP32 URL check returned non-zero (it may already exist).' -ForegroundColor DarkGray
    }

    Write-Host '  Updating board index and installing esp32:esp32 core...'
    arduino-cli core update-index
    arduino-cli core install esp32:esp32

    Write-Host '  Installing required Arduino libraries...'
    arduino-cli lib update-index
    arduino-cli lib install "LiquidCrystal I2C"
    arduino-cli lib install "HX711 Arduino Library"
    Write-Host '  ESP32 core and libraries installed!' -ForegroundColor Green
} else {
    Write-Host '  Skipping CLI automation. Install inside Arduino IDE instead:' -ForegroundColor DarkYellow
    Write-Host '    1) File -> Preferences -> Additional boards manager URLs:'
    Write-Host "       $Esp32Url"
    Write-Host '    2) Boards Manager -> Install "esp32" by Espressif Systems'
    Write-Host '    3) Library Manager -> Install "LiquidCrystal I2C" (Frank de Brabander)'
    Write-Host '    4) Library Manager -> Install "HX711 Arduino Library" (Bogdan Necula)'
}
Write-Host ''

# 4. Print next steps
Write-Host '[4/4] Ready to Open in Arduino IDE' -ForegroundColor Yellow
Write-Host "  Main Firmware Sketch : $ProjectRoot\SmartBusSystem\SmartBusSystem.ino"
Write-Host "  Load Cell Test Sketch: $ProjectRoot\LoadCell_Calibration\LoadCell_Calibration.ino"
Write-Host ''
Write-Host '  Required Arduino IDE Tools Settings:' -ForegroundColor Cyan
Write-Host '    - Board            : ESP32 Dev Module'
Write-Host '    - Partition Scheme : Huge APP (3MB No OTA/1MB SPIFFS)'
Write-Host '    - Upload Speed     : 921600 (or 115200 if upload fails)'
Write-Host '================================================================' -ForegroundColor Cyan
