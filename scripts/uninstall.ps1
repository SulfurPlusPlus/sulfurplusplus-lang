<# 
.SYNOPSIS
    Sulfur++ (sfpp) Uninstaller for Windows
.DESCRIPTION
    Removes the Sulfur++ programming language runtime (sfpp).
.NOTES
    Requires: PowerShell 5.1+ / PowerShell Core 6+
#>

param(
    [string]$Prefix = "",
    [switch]$RemovePath,
    [switch]$Force,
    [switch]$Help
)

if ($Help) {
    @"
Sulfur++ (sfpp) Windows Uninstaller

Usage: .\uninstall.ps1 [options]

Options:
    -Prefix PATH    Install directory to remove (default: auto-detect)
    -RemovePath     Remove install directory from PATH permanently
    -Force          Skip confirmation prompt
    -Help           Show this help

Examples:
    .\uninstall.ps1                           # Auto-detect and uninstall
    .\uninstall.ps1 -Prefix "C:\sfpp"
    .\uninstall.ps1 -RemovePath -Force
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
    Write-Host "|  Sulfur++ (sfpp) Uninstaller     |"
    Write-Host "|  Enginostek Labs                 |"
    Write-Host "+----------------------------------+"
    Write-Host "${NC}"
}

function Log-Info { param($msg) Write-Host "${BLUE}[INFO]${NC} $msg" }
function Log-Ok   { param($msg) Write-Host "${GREEN}[OK]${NC} $msg" }
function Log-Warn { param($msg) Write-Host "${YELLOW}[WARN]${NC} $msg" }
function Log-Err  { param($msg) Write-Host "${RED}[ERR]${NC} $msg" }

function Detect-Prefix {
    if ($Prefix) { return $Prefix }
    
    # Check common locations
    $candidates = @(
        Join-Path $env:USERPROFILE ".local\bin\sfpp.exe",
        "C:\Program Files\sfpp\sfpp.exe",
        "C:\sfpp\sfpp.exe"
    )
    
    foreach ($c in $candidates) {
        if (Test-Path $c) {
            return Split-Path $c
        }
    }
    return ""
}

function Remove-FromPath {
    param([string]$Dir)
    $currentPath = [Environment]::GetEnvironmentVariable('Path', 'User')
    if ($currentPath -like "*$Dir*") {
        $newPath = ($currentPath -split ';') | Where-Object { $_ -ne $Dir -and $_ -ne '' } -join ';'
        [Environment]::SetEnvironmentVariable('Path', $newPath, 'User')
        Log-Ok "Removed $Dir from User PATH"
    } else {
        Log-Info "Directory not in PATH: $Dir"
    }
}

# Main
Write-Banner

if (-not $Prefix) {
    $Prefix = Detect-Prefix
    if (-not $Prefix) {
        Log-Err "Could not auto-detect installation. Use -Prefix to specify."
        exit 1
    }
    Log-Info "Auto-detected prefix: $Prefix"
} else {
    Log-Info "Using prefix: $Prefix"
}

$binary = Join-Path $Prefix "sfpp.exe"
if (-not (Test-Path $binary)) {
    Log-Err "Binary not found: $binary"
    exit 1
}

if (-not $Force) {
    $confirm = Read-Host "Remove sfpp from $Prefix? [y/N]"
    if ($confirm -ne 'y' -and $confirm -ne 'Y') {
        Write-Host "Cancelled"
        exit 0
    }
}

# Remove binary
Log-Info "Removing $binary..."
Remove-Item $binary -Force
Log-Ok "Removed binary"

# Remove directory if empty
$dir = Split-Path $binary
if ((Get-ChildItem $dir -ErrorAction SilentlyContinue | Measure-Object).Count -eq 0) {
    Remove-Item $dir -Force -Recurse
    Log-Ok "Removed empty directory: $dir"
}

if ($RemovePath) {
    Remove-FromPath -Dir $dir
}

Log-Ok "Uninstall complete!"
Write-Host "Restart your shell to apply PATH changes"