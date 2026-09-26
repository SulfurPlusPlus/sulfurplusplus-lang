#!/bin/bash
# Install esptool.py for ESP32 flashing
set -e

echo "=== Installing esptool.py ==="

if command -v pip3 &> /dev/null; then
    echo "Installing esptool via pip3..."
    pip3 install --user esptool
elif command -v pip &> /dev/null; then
    echo "Installing esptool via pip..."
    pip install --user esptool
elif command -v brew &> /dev/null; then
    echo "Installing esptool via Homebrew..."
    brew install esptool
else
    echo "ERROR: No package manager found. Install pip or Homebrew first."
    exit 1
fi

echo ""
echo "Verifying installation..."
if command -v esptool.py &> /dev/null; then
    echo "esptool.py installed successfully!"
    esptool.py version
elif command -v esptool &> /dev/null; then
    echo "esptool installed successfully!"
    esptool version
else
    echo "WARNING: esptool not found in PATH. You may need to restart your shell or add ~/.local/bin to PATH."
    exit 1
fi
