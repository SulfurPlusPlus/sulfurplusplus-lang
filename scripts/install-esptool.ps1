# Install esptool.py for ESP32 flashing
Write-Host "=== Installing esptool.py ===" -ForegroundColor Cyan

if (Get-Command pip3 -ErrorAction SilentlyContinue) {
    Write-Host "Installing esptool via pip3..."
    pip3 install --user esptool
} elseif (Get-Command pip -ErrorAction SilentlyContinue) {
    Write-Host "Installing esptool via pip..."
    pip install --user esptool
} else {
    Write-Host "ERROR: pip not found. Install Python and pip first." -ForegroundColor Red
    exit 1
}

Write-Host ""
Write-Host "Verifying installation..."
if (Get-Command esptool.py -ErrorAction SilentlyContinue) {
    Write-Host "esptool.py installed successfully!" -ForegroundColor Green
    esptool.py version
} elseif (Get-Command esptool -ErrorAction SilentlyContinue) {
    Write-Host "esptool installed successfully!" -ForegroundColor Green
    esptool version
} else {
    Write-Host "WARNING: esptool not found in PATH. You may need to restart your shell or add ~/.local/bin to PATH." -ForegroundColor Yellow
    exit 1
}
