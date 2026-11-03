<#
.SYNOPSIS
    Computes SHA-256 hashes of native libraries and updates FSR3Constants.java

.DESCRIPTION
    This script locates the native DLL files produced by the build,
    computes their SHA-256 hashes, and updates the corresponding constants
    in FSR3Constants.java.

    It supports two modes:
      1. Auto-update mode (default): Directly modifies FSR3Constants.java
      2. Report mode (-ReportOnly): Prints hashes without modifying files

.PARAMETER ReportOnly
    If specified, only prints the computed hashes without modifying FSR3Constants.java.

.PARAMETER BuildDir
    Path to the build output directory containing native libraries.
    Default: .\src\main\cpp\build\Release

.PARAMETER DistDir
    Path to the distribution directory containing native libraries.
    Default: .\src\main\cpp\dist_native

.PARAMETER NativeLibDir
    Path to the native library directory (for AMD DLLs).
    Default: .\src\main\native\lib

.PARAMETER ConstantsFile
    Path to FSR3Constants.java.
    Default: .\src\main\java\com\framegeneration\config\FSR3Constants.java

.EXAMPLE
    .\compute_hashes.ps1
    Computes hashes and updates FSR3Constants.java

.EXAMPLE
    .\compute_hashes.ps1 -ReportOnly
    Computes hashes and prints them to console

.EXAMPLE
    .\compute_hashes.ps1 -BuildDir .\build_output\Release
    Uses a custom build directory

.NOTES
    This script MUST be run after building native libraries.
    Production builds require valid SHA-256 hashes for integrity verification.
#>

param(
    [switch]$ReportOnly = $false,
    [string]$BuildDir = ".\src\main\cpp\build\Release",
    [string]$DistDir = ".\src\main\cpp\dist_native",
    [string]$NativeLibDir = ".\src\main\native\lib",
    [string]$ConstantsFile = ".\src\main\java\com\framegeneration\config\FSR3Constants.java"
)

$ErrorActionPreference = "Stop"

# ============================================================
# Helper: Compute SHA-256 hash of a file
# ============================================================
function Get-FileSHA256 {
    param([string]$FilePath)

    if (-not (Test-Path $FilePath)) {
        Write-Warning "File not found: $FilePath"
        return $null
    }

    $hash = Get-FileHash -Path $FilePath -Algorithm SHA256
    return $hash.Hash.ToLowerInvariant()
}

# ============================================================
# Define native library file names (from FSR3Constants.java)
# ============================================================
$NativeLibraries = @{
    "SHA256_MAIN_NATIVE_WINDOWS" = @(
        "fsr3_vulkanmod.dll",
        "fsr3_jni.dll",
        "fsr_native.dll"
    )
    "SHA256_AMD_VK_DLL" = @(
        "amd_fidelityfx_vk.dll"
    )
}

# Search directories for native libraries (in priority order)
$SearchDirs = @(
    (Resolve-Path $BuildDir -ErrorAction SilentlyContinue),
    (Resolve-Path $DistDir -ErrorAction SilentlyContinue),
    (Resolve-Path $NativeLibDir -ErrorAction SilentlyContinue),
    (Resolve-Path ".\src\main\resources\native\windows\x64" -ErrorAction SilentlyContinue),
    (Resolve-Path ".\src\main\cpp\lib" -ErrorAction SilentlyContinue)
) | Where-Object { $_ -ne $null }

# ============================================================
# Compute hashes
# ============================================================
Write-Host "=== FSR3 Native Library SHA-256 Hash Computation ===" -ForegroundColor Cyan
Write-Host ""

$ComputedHashes = @{}

foreach ($entry in $NativeLibraries.GetEnumerator()) {
    $constantName = $entry.Key
    $fileNames = $entry.Value
    $foundHash = $null

    foreach ($fileName in $fileNames) {
        foreach ($dir in $SearchDirs) {
            $fullPath = Join-Path $dir $fileName
            if (Test-Path $fullPath) {
                $hash = Get-FileSHA256 -FilePath $fullPath
                if ($hash) {
                    Write-Host "  Found: $fileName" -ForegroundColor Green
                    Write-Host "    Path: $fullPath"
                    Write-Host "    SHA256: $hash"
                    $foundHash = $hash
                    break
                }
            }
        }
        if ($foundHash) { break }
    }

    if ($foundHash) {
        $ComputedHashes[$constantName] = $foundHash
    } else {
        # Use the well-known empty hash as placeholder
        $placeholderHash = "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"
        $ComputedHashes[$constantName] = $placeholderHash
        Write-Host "  NOT FOUND for $constantName - using placeholder" -ForegroundColor Yellow
        Write-Host "    Searched for: $($fileNames -join ', ')"
        Write-Host "    Searched in: $($SearchDirs -join ', ')"
    }
}

Write-Host ""
Write-Host "=== Computed Hashes Summary ===" -ForegroundColor Cyan
foreach ($entry in $ComputedHashes.GetEnumerator()) {
    $isPlaceholder = $entry.Value -eq "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"
    $status = if ($isPlaceholder) { "PLACEHOLDER" } else { "VALID" }
    $color = if ($isPlaceholder) { "Yellow" } else { "Green" }
    Write-Host "  $($entry.Key) = $($entry.Value) [$status]" -ForegroundColor $color
}

# ============================================================
# Update FSR3Constants.java (if not ReportOnly)
# ============================================================
if (-not $ReportOnly) {
    Write-Host ""
    Write-Host "=== Updating $ConstantsFile ===" -ForegroundColor Cyan

    if (-not (Test-Path $ConstantsFile)) {
        Write-Error "Constants file not found: $ConstantsFile"
        exit 1
    }

    $content = Get-Content -Path $ConstantsFile -Raw -Encoding UTF8
    if ($null -eq $content) {
        Write-Error "Failed to read constants file: $ConstantsFile"
        exit 1
    }

    $modified = $false

    foreach ($entry in $ComputedHashes.GetEnumerator()) {
        $constantName = $entry.Key
        $hashValue = $entry.Value
        $isPlaceholder = $hashValue -eq "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"

        # Pattern to match: public static final String <NAME> = "<HASH>" // comment
        $pattern = "(public\s+static\s+final\s+String\s+$constantName\s*=\s*`")([^`"]*?)(`".*?$)"
        $replacement = "`$1$hashValue`$3"

        if ($content -match $pattern) {
            $oldHash = $Matches[2]
            if ($oldHash -ne $hashValue) {
                # Update the comment to reflect the status
                if ($isPlaceholder) {
                    $replacement = "`$1$hashValue`"; // PLACEHOLDER - native library not found, run compute_hashes.ps1 after build"
                } else {
                    $replacement = "`$1$hashValue`"; // Computed by compute_hashes.ps1 on $(Get-Date -Format 'yyyy-MM-dd')"
                }
                $content = $content -replace $pattern, $replacement
                $modified = $true
                Write-Host "  Updated $constantName" -ForegroundColor Green
            } else {
                Write-Host "  $constantName unchanged" -ForegroundColor Gray
            }
        } else {
            Write-Warning "  Could not find constant $constantName in file"
        }
    }

    if ($modified) {
        # Also update SKIP_SHA256_VALIDATION to false if all hashes are valid
        $allValid = $true
        foreach ($entry in $ComputedHashes.GetEnumerator()) {
            if ($entry.Value -eq "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") {
                $allValid = $false
                break
            }
        }

        if ($allValid) {
            # Change default from "true" to "false" since all hashes are valid
            $skipPattern = '(System\.getProperty\("framegeneration\.skip_sha256",\s*")true("\))'
            if ($content -match $skipPattern) {
                $content = $content -replace $skipPattern, '$1false$2'
                Write-Host "  Updated SKIP_SHA256_VALIDATION default to false (all hashes valid)" -ForegroundColor Green
            }
        } else {
            Write-Host "  Keeping SKIP_SHA256_VALIDATION default as true (some hashes are placeholders)" -ForegroundColor Yellow
        }

        Set-Content -Path $ConstantsFile -Value $content -Encoding UTF8 -NoNewline
        Write-Host ""
        Write-Host "=== FSR3Constants.java updated successfully ===" -ForegroundColor Green
    } else {
        Write-Host "  No changes needed" -ForegroundColor Gray
    }
}

Write-Host ""
Write-Host "=== Done ===" -ForegroundColor Cyan

# Return exit code based on whether all hashes are valid
$hasPlaceholders = $false
foreach ($entry in $ComputedHashes.GetEnumerator()) {
    if ($entry.Value -eq "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") {
        $hasPlaceholders = $true
        break
    }
}

if ($hasPlaceholders) {
    Write-Warning "Some native library hashes are still placeholders."
    Write-Warning "Build the native libraries first, then re-run this script."
    exit 1
} else {
    Write-Host "All native library hashes are valid." -ForegroundColor Green
    exit 0
}
