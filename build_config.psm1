$ErrorActionPreference = "Continue"

function Get-VisualStudioPath {
    <#
    .SYNOPSIS
    Get Visual Studio installation path

    .DESCRIPTION
    Get VS path in priority order:
    1. VS_ROOT environment variable
    2. vswhere.exe auto detection
    3. Common installation locations

    .RETURNS
    Visual Studio installation path, or $null if not found
    #>

    if ($env:VS_ROOT -and (Test-Path $env:VS_ROOT)) {
        Write-Host "  Using VS_ROOT env: $env:VS_ROOT" -ForegroundColor Green
        return $env:VS_ROOT
    }

    $vsWhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vsWhere) {
        $vsPath = & $vsWhere -latest -requires Microsoft.Component.MSBuild -property installationPath 2>$null
        if ($vsPath -and (Test-Path $vsPath)) {
            Write-Host "  Detected VS via vswhere: $vsPath" -ForegroundColor Green
            return $vsPath
        }
    }

    $commonPaths = @(
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Community",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Professional",
        "${env:ProgramFiles}\Microsoft Visual Studio\2022\Enterprise",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2019\Community",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2019\Professional",
        "${env:ProgramFiles(x86)}\Microsoft Visual Studio\2019\Enterprise"
    )

    foreach ($path in $commonPaths) {
        if (Test-Path $path) {
            Write-Host "  Found VS: $path" -ForegroundColor Green
            return $path
        }
    }

    Write-Host "  Visual Studio not found" -ForegroundColor Red
    return $null
}

function Get-WindowsSdkVersion {
    <#
    .SYNOPSIS
    Get Windows SDK version number

    .DESCRIPTION
    Get Windows SDK version in priority order:
    1. WindowsSdkVersion environment variable
    2. Auto detect latest installed version

    .RETURNS
    Windows SDK version string, or $null if not found
    #>

    if ($env:WindowsSdkVersion) {
        Write-Host "  Using WindowsSdkVersion env: $env:WindowsSdkVersion" -ForegroundColor Green
        return $env:WindowsSdkVersion
    }

    $windowsKitsPath = "${env:ProgramFiles(x86)}\Windows Kits\10\Include"
    if (Test-Path $windowsKitsPath) {
        $versions = Get-ChildItem $windowsKitsPath -Directory |
                    Where-Object { $_.Name -match '^\d+\.\d+\.\d+\.\d+$' } |
                    Sort-Object { [version]$_.Name } -Descending

        if ($versions) {
            $latestVersion = $versions[0].Name
            Write-Host "  Detected latest Windows SDK: $latestVersion" -ForegroundColor Green
            return $latestVersion
        }
    }

    Write-Host "  Windows SDK not found" -ForegroundColor Red
    return $null
}

function Get-JavaHome {
    <#
    .SYNOPSIS
    Get JDK installation path

    .DESCRIPTION
    Get JDK path in priority order:
    1. JAVA_HOME environment variable
    2. Common installation locations

    .PARAMETER RequiredVersion
    Optional, specifies required JDK version (e.g., 17, 21)

    .RETURNS
    JDK installation path, or $null if not found
    #>
    param(
        [string]$RequiredVersion = ""
    )

    if ($env:JAVA_HOME -and (Test-Path "$env:JAVA_HOME\include\jni.h")) {
        Write-Host "  Using JAVA_HOME env: $env:JAVA_HOME" -ForegroundColor Green
        return $env:JAVA_HOME
    }

    $searchPaths = @()

    if ($RequiredVersion) {
        $searchPaths += @(
            "${env:ProgramFiles}\Java\jdk-$RequiredVersion",
            "${env:ProgramFiles}\Eclipse Adoptium\jdk-$RequiredVersion*",
            "${env:ProgramFiles}\Microsoft\jdk-$RequiredVersion*",
            "${env:ProgramFiles}\AdoptOpenJDK\jdk-$RequiredVersion*"
        )
    } else {
        $searchPaths += @(
            "${env:ProgramFiles}\Java\jdk-*",
            "${env:ProgramFiles}\Eclipse Adoptium\jdk-*",
            "${env:ProgramFiles}\Microsoft\jdk-*",
            "${env:ProgramFiles}\AdoptOpenJDK\jdk-*"
        )
    }

    foreach ($pathPattern in $searchPaths) {
        $resolved = Get-Item $pathPattern -ErrorAction SilentlyContinue |
                    Where-Object { Test-Path "$($_.FullName)\include\jni.h" } |
                    Select-Object -First 1

        if ($resolved) {
            Write-Host "  Detected JDK: $($resolved.FullName)" -ForegroundColor Green
            return $resolved.FullName
        }
    }

    Write-Host "  JDK not found" -ForegroundColor Red
    return $null
}

function Get-VulkanSdkPath {
    <#
    .SYNOPSIS
    Get Vulkan SDK installation path

    .DESCRIPTION
    Get Vulkan SDK path in priority order:
    1. VULKAN_SDK environment variable
    2. Default installation location search

    .RETURNS
    Vulkan SDK installation path, or $null if not found
    #>

    if ($env:VULKAN_SDK -and (Test-Path $env:VULKAN_SDK)) {
        Write-Host "  Using VULKAN_SDK env: $env:VULKAN_SDK" -ForegroundColor Green
        return $env:VULKAN_SDK
    }

    $vulkanSdkPath = "${env:VULKAN_SDK}"
    if (-not $vulkanSdkPath) {
        $defaultPaths = Get-ChildItem "C:\VulkanSDK\*" -Directory -ErrorAction SilentlyContinue |
                        Sort-Object Name -Descending |
                        Select-Object -First 1

        if ($defaultPaths) {
            $vulkanSdkPath = $defaultPaths.FullName
            Write-Host "  Detected Vulkan SDK: $vulkanSdkPath" -ForegroundColor Green
            return $vulkanSdkPath
        }
    }

    Write-Host "  Vulkan SDK not found" -ForegroundColor Yellow
    return $null
}

function Get-MsvcVersion {
    <#
    .SYNOPSIS
    Get MSVC compiler version

    .DESCRIPTION
    Get MSVC version from Visual Studio installation path

    .PARAMETER VsPath
    Visual Studio installation path

    .RETURNS
    MSVC version number, or $null if not found
    #>
    param(
        [Parameter(Mandatory=$true)]
        [string]$VsPath
    )

    $msvcPath = Join-Path $VsPath "VC\Tools\MSVC"
    if (Test-Path $msvcPath) {
        $versions = Get-ChildItem $msvcPath -Directory | Sort-Object Name -Descending
        if ($versions) {
            return $versions[0].Name
        }
    }
    return $null
}

function Initialize-BuildEnvironment {
    <#
    .SYNOPSIS
    Initialize build environment

    .DESCRIPTION
    Detect and setup all necessary build environment variables and paths

    .RETURNS
    Hashtable containing all detected paths
    #>

    Write-Host "Initializing build environment..." -ForegroundColor Cyan

    $config = @{
        VsPath = $null
        MsvcVersion = $null
        WindowsSdkVersion = $null
        JavaHome = $null
        VulkanSdkPath = $null
    }

    Write-Host "Detecting Visual Studio..." -ForegroundColor Yellow
    $config.VsPath = Get-VisualStudioPath

    if ($config.VsPath) {
        $config.MsvcVersion = Get-MsvcVersion -VsPath $config.VsPath
        if ($config.MsvcVersion) {
            Write-Host "  MSVC version: $($config.MsvcVersion)" -ForegroundColor Green
        }
    }

    Write-Host "Detecting Windows SDK..." -ForegroundColor Yellow
    $config.WindowsSdkVersion = Get-WindowsSdkVersion

    Write-Host "Detecting JDK..." -ForegroundColor Yellow
    $config.JavaHome = Get-JavaHome

    Write-Host "Detecting Vulkan SDK..." -ForegroundColor Yellow
    $config.VulkanSdkPath = Get-VulkanSdkPath

    return $config
}

function Test-BuildPrerequisites {
    <#
    .SYNOPSIS
    Check build prerequisites

    .DESCRIPTION
    Verify all necessary build tools are available

    .PARAMETER Config
    Configuration hashtable returned by Initialize-BuildEnvironment

    .PARAMETER RequireVulkan
    Whether Vulkan SDK is required (default: false)

    .RETURNS
    $true if all required components exist, otherwise $false
    #>
    param(
        [Parameter(Mandatory=$true)]
        [hashtable]$Config,
        [switch]$RequireVulkan = $false
    )

    $allOk = $true

    if (-not $Config.VsPath) {
        Write-Host "X Missing Visual Studio" -ForegroundColor Red
        $allOk = $false
    }

    if (-not $Config.WindowsSdkVersion) {
        Write-Host "X Missing Windows SDK" -ForegroundColor Red
        $allOk = $false
    }

    if (-not $Config.JavaHome) {
        Write-Host "X Missing JDK" -ForegroundColor Red
        $allOk = $false
    }

    if ($RequireVulkan -and -not $Config.VulkanSdkPath) {
        Write-Host "X Missing Vulkan SDK" -ForegroundColor Red
        $allOk = $false
    }

    return $allOk
}

Export-ModuleMember -Function @(
    'Get-VisualStudioPath',
    'Get-WindowsSdkVersion',
    'Get-JavaHome',
    'Get-VulkanSdkPath',
    'Get-MsvcVersion',
    'Initialize-BuildEnvironment',
    'Test-BuildPrerequisites'
)
