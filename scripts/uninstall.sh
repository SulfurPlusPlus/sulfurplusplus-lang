#!/usr/bin/env bash
# Sulfur++ (sfpp) Uninstaller
# Supports: Linux, macOS, WSL, MSYS2

set -e

RED='\033[0;31m'; GREEN='\033[0;32m'; YELLOW='\033[1;33m'
BLUE='\033[0;34m'; CYAN='\033[0;36m'; NC='\033[0m'

log_info() { echo -e "${BLUE}[INFO]${NC} $1"; }
log_ok()   { echo -e "${GREEN}[OK]${NC} $1"; }
log_warn() { echo -e "${YELLOW}[WARN]${NC} $1"; }
log_err()  { echo -e "${RED}[ERR]${NC} $1"; }

print_banner() {
    echo -e "${CYAN}+----------------------------------+"
    echo "|  Sulfur++ (sfpp) Uninstaller     |"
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

# Find installed sfpp locations
find_installations() {
    local locations=()
    
    # Check common locations
    for dir in "/usr/local/bin" "/usr/bin" "$HOME/.local/bin" "/opt/sfpp/bin" "/opt/homebrew/bin"; do
        if [ -f "$dir/sfpp" ]; then
            locations+=("$dir")
        fi
    done
    
    # Also check PATH
    IFS=':' read -ra PATH_DIRS <<< "$PATH"
    for dir in "${PATH_DIRS[@]}"; do
        if [ -f "$dir/sfpp" ]; then
            # Avoid duplicates
            if [[ ! " ${locations[@]} " =~ " ${dir} " ]]; then
                locations+=("$dir")
            fi
        fi
    done
    
    echo "${locations[@]}"
}

remove_from_path() {
    local dir="$1"
    local shell_rc=""
    
    if [ -n "$ZSH_VERSION" ]; then shell_rc="$HOME/.zshrc"
    elif [ -n "$BASH_VERSION" ]; then shell_rc="$HOME/.bashrc"
    else shell_rc="$HOME/.profile"; fi
    
    if [ -f "$shell_rc" ] && grep -q "export PATH.*$dir" "$shell_rc" 2>/dev/null; then
        # Create backup
        cp "$shell_rc" "$shell_rc.bak.$(date +%s)"
        # Remove the line
        sed -i "\|export PATH.*$dir|d" "$shell_rc"
        log_ok "Removed $dir from PATH in $shell_rc (backup: $shell_rc.bak.*)"
    fi
}

main() {
    print_banner
    detect_os
    
    PREFIX="${1:-}"
    REMOVE_PATH=false
    
    for arg in "$@"; do
        case "$arg" in
            --prefix=*) PREFIX="${arg#--prefix=}" ;;
            --remove-path) REMOVE_PATH=true ;;
            -h|--help)
                echo "Usage: $0 [options]"
                echo "  --prefix=PATH    Install prefix to remove (auto-detect if not specified)"
                echo "  --remove-path    Also remove from PATH in shell rc files"
                echo "  -h, --help       Show this help"
                exit 0
                ;;
        esac
    done
    
    # Auto-detect installations if no prefix specified
    if [ -z "$PREFIX" ]; then
        log_info "Auto-detecting sfpp installations..."
        locations=($(find_installations))
        if [ ${#locations[@]} -eq 0 ]; then
            log_warn "No sfpp installation found"
            exit 0
        elif [ ${#locations[@]} -eq 1 ]; then
            PREFIX="${locations[0]}"
            log_info "Found installation at: $PREFIX"
        else
            log_info "Multiple installations found:"
            for i in "${!locations[@]}"; do
                echo "  [$i] ${locations[$i]}"
            done
            echo -n "Select installation to remove (0-${#locations[@]}-1): "
            read -r idx
            if [[ "$idx" =~ ^[0-9]+$ ]] && [ "$idx" -lt ${#locations[@]} ]; then
                PREFIX="${locations[$idx]}"
            else
                log_err "Invalid selection"
                exit 1
            fi
        fi
    fi
    
    # Confirm
    if [ ! -f "$PREFIX/sfpp" ]; then
        log_err "No sfpp found at: $PREFIX"
        exit 1
    fi
    
    echo -n "Remove sfpp from $PREFIX? [y/N] "
    read -r confirm
    if [[ ! "$confirm" =~ ^[Yy]$ ]]; then
        log_info "Cancelled"
        exit 0
    fi
    
    # Remove binary
    log_info "Removing $PREFIX/sfpp..."
    rm -f "$PREFIX/sfpp"
    log_ok "Removed binary"
    
    # Remove stdlib copy if exists
    if [ -d "$PREFIX/../std" ]; then
        log_info "Removing stdlib..."
        rm -rf "$PREFIX/../std"
        log_ok "Removed stdlib"
    fi
    
    # Remove from PATH if requested
    if [ "$REMOVE_PATH" = true ]; then
        remove_from_path "$PREFIX"
    fi
    
    echo ""
    log_ok "Uninstall complete!"
    if [ "$REMOVE_PATH" = true ]; then
        echo "Restart your shell to apply PATH changes"
    fi
}

detect_os() {
    case "$(uname -s)" in
        Linux*)   OS="linux" ;;
        Darwin*)  OS="macos" ;;
        CYGWIN*|MINGW*|MSYS*) OS="windows" ;;
        *)        OS="unknown" ;;
    esac
}

main "$@"