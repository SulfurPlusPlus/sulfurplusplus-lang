<# 
.SYNOPSIS
    Sulfur++ (sfpp) Installer for Windows
.DESCRIPTION
    Builds and installs the Sulfur++ programming language runtime (sfpp).
    Supports Chocolatey, Winget, Scoop, and MSYS2 package managers.
.NOTES
    Requires: PowerShell 5.1+ / PowerShell Core 6+
#>

param(
    [switch]$SkipDeps,
    [switch]$Install,
    [string]$Prefix = "",
    [switch]$AddPath,
    [switch]$UseMsys2,
    [switch]$Help
)

if ($Help) {
    @"
Sulfur++ (sfpp) Windows Installer

Usage: .\install.ps1 [options]

Options:
    -SkipDeps      Skip dependency installation
    -Install       Install sfpp to -Prefix (default: %USERPROFILE%\.local\bin)
    -Prefix PATH   Custom install directory
    -AddPath       Add install directory to PATH permanently
    -UseMsys2      Force using MSYS2/pacman for dependencies
    -Help          Show this help

Examples:
    .\install.ps1                           # Build only
    .\install.ps1 -Install                  # Build and install to default location
    .\install.ps1 -Install -Prefix "C:\sfpp"
    .\install.ps1 -Install -AddPath         # Install and add to PATH
    .\install.ps1 -SkipDeps -Install        # Build & install, skip deps
"@
    exit 0
}

# Colors
$RED    = if ($PSVersionTable.PSEdition -eq 'Core') { "`e[31m" } else { "" }
$GREEN  = if ($PSVersionTable.PSEdition -eq 'Core') { "`e[32m" } else { "" }
$YELLOW = if ($PSVersionTable.PSEdition -eq 'Core') { "`e[33m" } else { "" }
$BLUE   = if ($PSVersionTable.PSEdition -eq 'Core') { "`e[34m" } else { "" }
$CYAN   = if ($PSVersionTable.PSEdition -eq 'Core') { "`e[36m" } else { "" }
$NC     = if ($PSVersionTable.PSEdition -eq 'Core') { "`e[0m" } else { "" }

function Write-Banner {
    Write-Host "${CYAN}"
    Write-Host "+----------------------------------+"
    Write-Host "|  Sulfur++ (sfpp) Installer       |"
    Write-Host "|  Enginostek Labs                 |"
    Write-Host "+----------------------------------+"
    Write-Host "${NC}"
}

function Log-Info { param($msg) Write-Host "${BLUE}[INFO]${NC} $msg" }
function Log-Ok   { param($msg) Write-Host "${GREEN}[OK]${NC} $msg" }
function Log-Warn { param($msg) Write-Host "${YELLOW}[WARN]${NC} $msg" }
function Log-Err  { param($msg) Write-Host "${RED}[ERR]${NC} $msg" }

function Detect-PkgMgr {
    if ($UseMsys2 -or (Get-Command pacman -ea 0)) { return "pacman" }
    if (Get-Command choco -ea 0) { return "choco" }
    if (Get-Command scoop -ea 0) { return "scoop" }
    if (Get-Command winget -ea 0) { return "winget" }
    return "unknown"
}

function Install-Dependencies {
    param([string]$PkgMgr)
    Log-Info "Installing dependencies via $PkgMgr..."
    switch ($PkgMgr) {
        "pacman" { pacman -Sy --noconfirm git mingw-w64-x86_64-clang mingw-w64-x86_64-cmake mingw-w64-x86_64-make mingw-w64-x86_64-gcc mingw-w64-x86_64-libedit }
        "choco" { choco install -y git llvm clang cmake make }
        "scoop" { scoop install git llvm clang cmake make }
        "winget" { winget install -e --id Git.Git LLVM.LLVM Kitware.CMake GnuWin32.Make }
        default { Log-Warn "No supported package manager found. Install manually: git, llvm, clang, cmake, make"; return 1 }
    }
    Log-Ok "Dependencies installed"
}

function Build-Sfpp {
    Log-Info "Configuring CMake..."
    if (-not (Test-Path "build")) { New-Item -ItemType Directory -Path "build" | Out-Null }
    
    # Try Ninja first, fallback to default
    if (Get-Command ninja -ea 0) {
        cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -G "Ninja" -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
    } else {
        cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
    }
    if ($LASTEXITCODE -ne 0) { cmake -S . -B build -DCMAKE_BUILD_TYPE=Release }

    Log-Info "Building sfpp..."
    $cpuCount = [Environment]::ProcessorCount
    cmake --build build --config Release -- -j$cpuCount
    if ($LASTEXITCODE -ne 0) { throw "Build failed" }
    Log-Ok "Build complete: .\build\sfpp.exe"
}

function Install-Binary {
    param([string]$Prefix)
    Log-Info "Installing sfpp to $Prefix..."
    New-Item -ItemType Directory -Force -Path $Prefix | Out-Null
    Copy-Item "build\sfpp.exe" "$Prefix\sfpp.exe" -Force
    Log-Ok "Installed: $Prefix\sfpp.exe"
}

function Add-ToPath {
    param([string]$Dir)
    $currentPath = [Environment]::GetEnvironmentVariable('Path', 'User')
    if ($currentPath -like "*$Dir*") {
        Log-Info "PATH already contains $Dir"
        return
    }
    $newPath = $currentPath + ";" + $Dir
    [Environment]::SetEnvironmentVariable('Path', $newPath, 'User')
    Log-Ok "Added $Dir to User PATH"
    Log-Warn "Restart terminal or run: refreshenv"
}

# Main
Write-Banner
$pkgMgr = Detect-PkgMgr
Log-Info "Package manager: $pkgMgr"

# Default prefix for Windows
if (-not $Prefix) {
    $Prefix = Join-Path $env:USERPROFILE ".local\bin"
}
Log-Info "Install prefix: $Prefix"

if (-not $SkipDeps) {
    Install-Dependencies -PkgMgr $pkgMgr
} else {
    Log-Info "Skipping dependency installation"
}

try {
    Build-Sfpp
} catch {
    Log-Err "Build failed: $_"
    exit 1
}

if ($Install) {
    Install-Binary -Prefix $Prefix
    if ($AddPath) { Add-ToPath -Dir $Prefix }
} else {
    Write-Host ""
    Log-Ok "Build successful! Run with: .\build\sfpp.exe"
    Write-Host "To install: .\install.ps1 -Install [-Prefix C:\path] [-AddPath]"
}