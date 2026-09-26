#!/bin/bash
# Install avrdude and AVR toolchain for Arduino/AVR flashing
set -e

echo "=== Installing avrdude and AVR toolchain ==="

if command -v apt-get &> /dev/null; then
    echo "Detected Debian/Ubuntu-based system"
    echo "Installing avrdude, avr-libc, and avr-gcc..."
    sudo apt-get update
    sudo apt-get install -y avrdude avr-libc avr-gcc
elif command -v dnf &> /dev/null; then
    echo "Detected Fedora/RHEL-based system"
    echo "Installing avrdude, avr-libc, and avr-gcc..."
    sudo dnf install -y avrdude avr-libc avr-gcc
elif command -v brew &> /dev/null; then
    echo "Installing avrdude via Homebrew..."
    brew install avrdude
else
    echo "ERROR: No package manager found. Install avrdude manually from https://github.com/avrdudes/avrdude/releases"
    exit 1
fi

echo ""
echo "Verifying installation..."
if command -v avrdude &> /dev/null; then
    echo "avrdude installed successfully!"
    avrdude -v
else
    echo "WARNING: avrdude not found in PATH."
    exit 1
fi

if command -v avr-gcc &> /dev/null; then
    echo "avr-gcc installed successfully!"
    avr-gcc --version | head -n1
else
    echo "WARNING: avr-gcc not found in PATH."
    exit 1
fi
