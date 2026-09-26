# Install avrdude and AVR toolchain for Arduino/AVR flashing
Write-Host "=== Installing avrdude and AVR toolchain ===" -ForegroundColor Cyan

if (Get-Command choco -ErrorAction SilentlyContinue) {
    Write-Host "Installing avrdude via Chocolatey..."
    choco install avrdude -y
} elseif (Get-Command winget -ErrorAction SilentlyContinue) {
    Write-Host "Installing avrdude via winget..."
    winget install avrdude
} else {
    Write-Host "ERROR: No package manager found. Install avrdude manually from https://github.com/avrdudes/avrdude/releases" -ForegroundColor Red
    exit 1
}

Write-Host ""
Write-Host "Verifying installation..."
if (Get-Command avrdude -ErrorAction SilentlyContinue) {
    Write-Host "avrdude installed successfully!" -ForegroundColor Green
    avrdude -v
} else {
    Write-Host "WARNING: avrdude not found in PATH." -ForegroundColor Yellow
    exit 1
}
