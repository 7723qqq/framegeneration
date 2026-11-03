# Minecraft FSR Mod Fixed Version Deployment Script
# Automatically deploy the framegeneration mod

param(
    [Parameter(Mandatory=$false)]
    [string]$SourcePath = "",

    [Parameter(Mandatory=$false)]
    [string]$DestPath = "",

    [switch]$Auto,
    [switch]$CreateBackup,
    [switch]$Rollback
)

$ErrorActionPreference = "Stop"

$projRoot = $PSScriptRoot

$minecraftVersion = "1.20.1"
$forgeVersion = "47.4.16"
$modVersion = "1.1.2"
$modId = "framegeneration"

$propertiesFile = Join-Path $projRoot "gradle.properties"
if (Test-Path $propertiesFile) {
    $props = @{}
    Get-Content $propertiesFile | ForEach-Object {
        if ($_ -match '^\s*([^#\s=]+)\s*=\s*(.+)$') {
            $props[$matches[1]] = $matches[2].Trim()
        }
    }
    if ($props['minecraft_version']) { $minecraftVersion = $props['minecraft_version'] }
    if ($props['forge_version']) { $forgeVersion = $props['forge_version'] }
    if ($props['mod_version']) { $modVersion = $props['mod_version'] }
    if ($props['mod_id']) { $modId = $props['mod_id'] }
}

$jarName = "$modId-$modVersion.jar"
$forgeDirName = "$minecraftVersion-Forge_$forgeVersion"

$ModSource = if ($SourcePath) { $SourcePath } else { Join-Path $projRoot "build\libs\$jarName" }

$DefaultMinecraftPath = Join-Path $env:USERPROFILE "AppData\Roaming\.minecraft"
$VersionDir = if ($DestPath) { $DestPath } else { Join-Path $DefaultMinecraftPath "versions\$forgeDirName" }
$ModDest = Join-Path $VersionDir "mods\$jarName"

$BackupDir = Join-Path $projRoot "backups\fsr3_mod_backup"
$BackupFile = Join-Path $BackupDir "$jarName.bak"

function Write-Colored {
    param([string]$Text, [string]$Color = "White")
    Write-Host $Text -ForegroundColor $Color
}

function Get-MinecraftPath {
    $paths = @(
        (Join-Path $env:USERPROFILE "AppData\Roaming\.minecraft"),
        (Join-Path $env:APPDATA ".minecraft"),
        "C:\Users\Public\.minecraft"
    )

    foreach ($path in $paths) {
        if (Test-Path $path) {
            return $path
        }
    }
    return $null
}

function Find-MinecraftVersion {
    param([string]$MinecraftPath, [string]$VersionHint = "$minecraftVersion-Forge")

    $versionsPath = Join-Path $MinecraftPath "versions"
    if (-not (Test-Path $versionsPath)) {
        return $null
    }

    $versions = Get-ChildItem -Path $versionsPath -Directory | Where-Object { $_.Name -like "*$VersionHint*" }

    if ($versions.Count -eq 1) {
        return $versions[0].FullName
    } elseif ($versions.Count -gt 1) {
        Write-Colored "Multiple matching versions found:" "Yellow"
        for ($i = 0; $i -lt $versions.Count; $i++) {
            Write-Colored "  [$($i+1)] $($versions[$i].Name)" "White"
        }
        $choice = Read-Host "Select version number (1-$($versions.Count))"
        if ($choice -match "^\d+$" -and [int]$choice -ge 1 -and [int]$choice -le $versions.Count) {
            return $versions[[int]$choice - 1].FullName
        }
        return $versions[0].FullName
    }

    return $null
}

Write-Colored "========================================" "Cyan"
Write-Colored "FSR Mod Fixed Version Deployment Tool" "Cyan"
Write-Colored "========================================" "Cyan"
Write-Colored ""

# Check source file
if (-not (Test-Path $ModSource)) {
    Write-Colored "Error: Fixed version mod file not found!" "Red"
    Write-Colored "Please build the project first: .\gradlew build" "Yellow"
    exit 1
}

$sourceSize = (Get-Item $ModSource).Length / 1MB
Write-Colored "Found mod: $jarName ($([math]::Round($sourceSize, 2)) MB)" "Green"
Write-Colored ""

# Rollback option
if ($Rollback) {
    Write-Colored "Executing rollback..." "Yellow"

    if (Test-Path $BackupFile) {
        Copy-Item -Path $BackupFile -Destination $ModDest -Force
        Write-Colored "Rolled back to original version" "Green"
    } else {
        Write-Colored "Error: Backup file not found: $BackupFile" "Red"
        exit 1
    }

    exit 0
}

# Backup current version
if ($CreateBackup -or -not (Test-Path $BackupDir)) {
    Write-Colored "[1/4] Creating backup..." "Cyan"

    if (-not (Test-Path $BackupDir)) {
        New-Item -ItemType Directory -Force -Path $BackupDir | Out-Null
    }

    if (Test-Path $ModDest) {
        $currentSize = (Get-Item $ModDest).Length / 1MB
        Copy-Item -Path $ModDest -Destination $BackupFile -Force
        Write-Colored "  Backed up current version ($([math]::Round($currentSize, 2)) MB)" "Green"
    } else {
        Write-Colored "  No framegeneration mod found in current directory" "Yellow"
    }
} else {
    Write-Colored "[1/4] Skipping backup (already exists)" "Gray"
}

# Remove old version
Write-Colored ""
Write-Colored "[2/4] Removing old version..." "Cyan"

if (Test-Path $ModDest) {
    Remove-Item -Path $ModDest -Force
    Write-Colored "  Removed old version" "Green"
} else {
    Write-Colored "  Old version not found" "Yellow"
}

# Deploy new version
Write-Colored ""
Write-Colored "[3/4] Deploying fixed version..." "Cyan"

Copy-Item -Path $ModSource -Destination $ModDest -Force
Write-Colored "  Deployed fixed version" "Green"

# Verify deployment
Write-Colored ""
Write-Colored "[4/4] Verifying deployment..." "Cyan"

$deployedSize = (Get-Item $ModDest).Length / 1MB
Write-Colored "  Deployment successful ($([math]::Round($deployedSize, 2)) MB)" "Green"

# Complete
Write-Colored ""
Write-Colored "========================================" "Green"
Write-Colored "Deployment Complete!" "Green"
Write-Colored "========================================" "Green"
Write-Colored ""
Write-Colored "Next steps:" "White"
Write-Colored "  1. Launch Minecraft $forgeDirName" "White"
Write-Colored "  2. Enter game to test FSR functionality" "White"
Write-Colored "  3. Check logs/latest.log for no errors" "White"
Write-Colored ""
Write-Colored "Expected results:" "White"
Write-Colored "  Game launches normally (no red screen)" "Green"
Write-Colored "  FSR functionality works" "Green"
Write-Colored "  Logs contain no ERROR/FATAL" "Green"
Write-Colored ""

# Rollback instructions
Write-Colored "Rollback method (to restore original version):" "Yellow"
Write-Colored "  Backup location: $BackupFile" "White"
Write-Colored "  Or run: .\DEPLOY_TO_MINECRAFT.ps1 -Rollback" "White"
Write-Colored ""

# Pause
if (-not $Auto) {
    Read-Host "Press Enter to exit"
}
