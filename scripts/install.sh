#!/usr/bin/env bash
# Sulfur++ (sfpp) Installer - One-click install
# Supports: Linux (apt/pacman/dnf/zypper), macOS (Homebrew), Windows (WSL/MSYS2/Choco/Scoop/Winget)

set -e

# Colors
RED='\033[0;31m'; GREEN='\033[0;32m'; YELLOW='\033[1;33m'
BLUE='\033[0;34m'; CYAN='\033[0;36m'; NC='\033[0m'

log_info() { echo -e "${BLUE}[INFO]${NC} $1"; }
log_ok()   { echo -e "${GREEN}[OK]${NC} $1"; }
log_warn() { echo -e "${YELLOW}[WARN]${NC} $1"; }
log_err()  { echo -e "${RED}[ERR]${NC} $1"; }

print_banner() {
    echo -e "${CYAN}+----------------------------------+"
    echo "|  Sulfur++ (sfpp) Installer       |"
    echo "|  Enginostek Labs                 |"
    echo "+----------------------------------+${NC}"
}

detect_os() {
    case "$(uname -s)" in
        Linux*)   OS="linux" ;;
        Darwin*)  OS="macos" ;;
        CYGWIN*|MINGW*|MSYS*) OS="windows" ;;
        *)        OS="unknown" ;;
    esac
}

detect_pkg_mgr() {
    case "$OS" in
        linux)
            if command -v apt-get >/dev/null; then PKG="apt"
            elif command -v pacman >/dev/null; then PKG="pacman"
            elif command -v dnf >/dev/null; then PKG="dnf"
            elif command -v zypper >/dev/null; then PKG="zypper"
            else PKG="unknown"; fi
            ;;
        macos)  command -v brew >/dev/null && PKG="brew" || PKG="unknown" ;;
        windows)
            if command -v pacman >/dev/null; then PKG="pacman"
            elif command -v choco >/dev/null; then PKG="choco"
            elif command -v scoop >/dev/null; then PKG="scoop"
            elif command -v winget >/dev/null; then PKG="winget"
            else PKG="unknown"; fi
            ;;
        *) PKG="unknown" ;;
    esac
}

# Choose best install prefix based on OS and privileges
choose_prefix() {
    if [ "$OS" = "windows" ]; then
        PREFIX="$HOME/.local/bin"
    elif [ "$(id -u)" -eq 0 ]; then
        PREFIX="/usr/local/bin"
    elif [ -d "$HOME/.local/bin" ] && [[ ":$PATH:" == *":$HOME/.local/bin:"* ]]; then
        PREFIX="$HOME/.local/bin"
    else
        PREFIX="$HOME/.local/bin"
    fi
}

install_deps() {
    log_info "Installing dependencies via $PKG..."
    case "$PKG" in
        apt)      apt-get update -y && apt-get install -y git llvm clang make gcc g++ cmake libedit-dev pkg-config curl ;;
        pacman)   pacman -Sy --noconfirm git llvm clang make gcc cmake libedit pkgconf curl ;;
        dnf)      dnf install -y git llvm clang make gcc gcc-c++ cmake libedit-devel pkgconf curl ;;
        zypper)   zypper install -y git llvm clang make gcc gcc-c++ cmake libedit-devel pkgconf curl ;;
        brew)     brew update && brew install git llvm clang cmake pkg-config curl && brew link --force llvm 2>/dev/null || true ;;
        choco)    choco install -y git llvm clang cmake make ;;
        scoop)    scoop install git llvm clang cmake make ;;
        winget)   winget install -e --id Git.Git LLVM.LLVM Kitware.CMake GnuWin32.Make ;;
        *) log_warn "Unknown package manager. Please install: git, llvm, clang, make, gcc/g++, cmake, libedit, pkg-config, curl"; return 1 ;;
    esac
    log_ok "Dependencies installed"
}

build_sfpp() {
    log_info "Configuring CMake..."
    mkdir -p build
    cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

    log_info "Building sfpp (using $(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4) threads)..."
    cmake --build build --config Release -- -j$(nproc 2>/dev/null || sysctl -n hw.ncpu 2>/dev/null || echo 4)

    log_ok "Build complete: ./build/sfpp"
}

install_binary() {
    log_info "Installing sfpp to $PREFIX..."
    mkdir -p "$PREFIX"
    cp build/sfpp "$PREFIX/sfpp"
    chmod +x "$PREFIX/sfpp"
    log_ok "Installed: $PREFIX/sfpp"
}

add_to_path() {
    local dir="$1"
    local shell_rc=""
    
    if [ -n "$ZSH_VERSION" ]; then shell_rc="$HOME/.zshrc"
    elif [ -n "$BASH_VERSION" ]; then shell_rc="$HOME/.bashrc"
    else shell_rc="$HOME/.profile"; fi

    if [ -f "$shell_rc" ] && grep -q "export PATH.*$dir" "$shell_rc" 2>/dev/null; then
        log_info "PATH already contains $dir in $shell_rc"
        return
    fi

    echo "export PATH=\"$dir:\$PATH\"" >> "$shell_rc"
    log_ok "Added $dir to PATH in $shell_rc"
    export PATH="$dir:$PATH"
}

main() {
    print_banner

    detect_os
    log_info "Detected OS: $OS"

    detect_pkg_mgr
    log_info "Package manager: $PKG"

    choose_prefix
    log_info "Install prefix: $PREFIX"

    install_deps
    build_sfpp
    install_binary
    add_to_path "$PREFIX"

    echo ""
    log_ok "Installation complete!"
    echo "Restart your shell or run: source ${shell_rc:-~/.bashrc}"
    echo "Then run: sfpp --help"
}

main "$@"