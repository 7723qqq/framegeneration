# FSR3 VulkanMod Zero Copy Library Build Script

Write-Host "Building FSR3 VulkanMod Zero-Copy Library..." -ForegroundColor Green

$projectRoot = $PSScriptRoot
$configModulePath = Join-Path $projectRoot "build_config.psm1"

if (Test-Path $configModulePath) {
    Import-Module $configModulePath -Force
} else {
    Write-Host "Warning: build_config.psm1 not found, using inline detection functions" -ForegroundColor Yellow
}

if (-not (Get-Command 'Get-WindowsSdkVersion' -ErrorAction SilentlyContinue)) {
    function Get-WindowsSdkVersion {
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
}

$cppDir = Join-Path $projectRoot "src\main\cpp"
$buildDir = Join-Path $cppDir "build"
$outputDir = Join-Path $cppDir "dist_native"

# Check Visual Studio
$vsWhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (!(Test-Path $vsWhere)) {
    Write-Host "Error: Visual Studio not found" -ForegroundColor Red
    exit 1
}

$vsPath = & $vsWhere -latest -requires Microsoft.Component.MSBuild -property installationPath
if ([string]::IsNullOrEmpty($vsPath)) {
    Write-Host "Error: Visual Studio installation not found" -ForegroundColor Red
    exit 1
}
$vsInstallationVersion = & $vsWhere -latest -requires Microsoft.Component.MSBuild -property installationVersion
$vsMajor = [int](($vsInstallationVersion -split '\.')[0])
$cmakeGenerator = switch ($vsMajor) {
    17 { "Visual Studio 17 2022" }
    18 { "Visual Studio 18 2026" }
    default {
        Write-Host "Error: unsupported Visual Studio version $vsInstallationVersion" -ForegroundColor Red
        exit 1
    }
}

Write-Host "Found Visual Studio at: $vsPath ($cmakeGenerator)" -ForegroundColor Cyan

# Setup VC environment variables
$vcVarsAll = Join-Path $vsPath "VC\Auxiliary\Build\vcvarsall.bat"
if (!(Test-Path $vcVarsAll)) {
    Write-Host "Error: vcvarsall.bat not found" -ForegroundColor Red
    exit 1
}

Write-Host "Setting up Visual Studio environment..." -ForegroundColor Yellow
& "$env:COMSPEC" /c "`"$vcVarsAll`" amd64 && set" | ForEach-Object {
    if ($_ -match "^(.*?)=(.*)$") {
        $name = $matches[1]
        $value = $matches[2]
        # Skip corrupted WindowsSdkVersion (single backslash or empty)
        if ($name -eq "WindowsSdkVersion" -and ($value -eq "\" -or [string]::IsNullOrWhiteSpace($value))) {
            Write-Host "  Skipping corrupted WindowsSdkVersion='$value'" -ForegroundColor Yellow
            return
        }
        if ($name -eq "WindowsSdkLibVersion" -and ($value -eq "\" -or [string]::IsNullOrWhiteSpace($value))) {
            Write-Host "  Skipping corrupted WindowsSdkLibVersion='$value'" -ForegroundColor Yellow
            return
        }
        [Environment]::SetEnvironmentVariable($name, $value)
    }
}

# Validate WindowsSdkVersion after vcvarsall
if ($env:WindowsSdkVersion -eq "\" -or [string]::IsNullOrWhiteSpace($env:WindowsSdkVersion)) {
    Write-Host "  Resetting corrupted WindowsSdkVersion, will auto-detect" -ForegroundColor Yellow
    $env:WindowsSdkVersion = ""
    $env:WindowsSdkDir = ""
}

# Check CMake (try PATH first, then VS bundled)
$cmakeExe = "cmake"
$vsCmakePath = Join-Path $vsPath "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if (Get-Command cmake -ErrorAction SilentlyContinue) {
    $cmakeVersion = & cmake --version 2>&1 | Select-Object -First 1
    Write-Host "Found CMake in PATH: $cmakeVersion" -ForegroundColor Green
} elseif (Test-Path $vsCmakePath) {
    $cmakeExe = $vsCmakePath
    $cmakeVersion = & $cmakeExe --version 2>&1 | Select-Object -First 1
    Write-Host "Found VS bundled CMake: $cmakeVersion" -ForegroundColor Green
} else {
    Write-Host "Error: CMake not found. Please install CMake." -ForegroundColor Red
    exit 1
}

# Detect Windows SDK version
Write-Host "Detecting Windows SDK version..." -ForegroundColor Yellow
$WindowsSdkVersion = Get-WindowsSdkVersion
if (-not $WindowsSdkVersion) {
    Write-Host "Error: Windows SDK not found. Please install Windows SDK or set WindowsSdkVersion environment variable." -ForegroundColor Red
    exit 1
}
Write-Host "Using Windows SDK version: $WindowsSdkVersion" -ForegroundColor Green

# Configure and build
Write-Host "Configuring CMake..." -ForegroundColor Yellow
Set-Location $cppDir

& $cmakeExe -B $buildDir `
    -G $cmakeGenerator `
    -A x64 `
    -DCMAKE_BUILD_TYPE=Release `
    -DCMAKE_SYSTEM_VERSION=$WindowsSdkVersion

if ($LASTEXITCODE -ne 0) {
    Write-Host "CMake configuration failed!" -ForegroundColor Red
    exit 1
}

Write-Host "Building..." -ForegroundColor Yellow
& $cmakeExe --build $buildDir --config Release

if ($LASTEXITCODE -ne 0) {
    Write-Host "Build failed!" -ForegroundColor Red
    exit 1
}

# =============================================================================
# JNI binding verification
#   tools\verify_jni_bindings.ps1 : do the native methods declared in the
#                                   compiled classes resolve to JNI symbols
#                                   exported by the DLL?
#   tools\smoke_native_load.ps1   : can a JVM actually map that DLL and call
#                                   back into it once?
# Shared exit code contract: 0 = pass, 1 = real failure, 2 = prerequisites
# missing. This script never compiles Java, so an absent class directory is a
# normal state here and is reported as a skip instead of a failure.
# Runs at this point because the library has just been produced and the
# vcvarsall block above already put dumpbin.exe on PATH.
# =============================================================================
function Invoke-RepoToolScript {
    param(
        [Parameter(Mandatory = $true)][string]$Path,
        [string[]]$ToolArgs = @()
    )
    # tools\*.ps1 are UTF-8 without BOM and only parse correctly on PowerShell 7+,
    # so prefer pwsh whenever the host is Windows PowerShell 5.1.
    $pwshCmd = Get-Command pwsh -ErrorAction SilentlyContinue
    if ($pwshCmd) {
        & $pwshCmd.Source -NoProfile -File $Path @ToolArgs | Out-Host
        return $LASTEXITCODE
    }
    if ($PSVersionTable.PSVersion.Major -ge 6) {
        & $Path @ToolArgs | Out-Host
        return $LASTEXITCODE
    }
    return -1
}

$toolsDir = Join-Path $projectRoot "tools"
$jniVerifyScript = Join-Path $toolsDir "verify_jni_bindings.ps1"
$jniSmokeScript = Join-Path $toolsDir "smoke_native_load.ps1"
$jniClassDir = Join-Path $projectRoot "build\classes\java\main"
$jniDll = Join-Path $cppDir "dist_native\fsr_native.dll"
$jniReport = Join-Path $projectRoot "build\reports\jni\jni-bindings.json"
$jniFailed = $false

Write-Host ""
Write-Host "Verifying JNI symbol bindings..." -ForegroundColor Yellow
if (!(Test-Path $jniVerifyScript)) {
    Write-Host "  SKIPPED: tools\verify_jni_bindings.ps1 not found" -ForegroundColor Yellow
} elseif (!(Test-Path $jniDll)) {
    Write-Host "  SKIPPED: $jniDll not found - CMake produced no native library" -ForegroundColor Yellow
} else {
    $jniExit = Invoke-RepoToolScript -Path $jniVerifyScript -ToolArgs @('-ClassDir', $jniClassDir, '-DllPath', $jniDll, '-Json', $jniReport)
    if ($jniExit -eq 0) {
        Write-Host "  All declared native methods resolve to exported JNI symbols" -ForegroundColor Green
    } elseif ($jniExit -eq 2) {
        Write-Host "  SKIPPED: prerequisites missing (compiled classes / javap / dumpbin)" -ForegroundColor Yellow
        Write-Host "  Run .\gradlew.bat build -PskipNative=true first for a full check" -ForegroundColor Yellow
    } elseif ($jniExit -eq -1) {
        Write-Host "  SKIPPED: PowerShell 7 (pwsh) is required to run tools\verify_jni_bindings.ps1" -ForegroundColor Yellow
    } else {
        Write-Host "  JNI symbol verification FAILED - report: $jniReport" -ForegroundColor Red
        $jniFailed = $true
    }
}

Write-Host ""
Write-Host "Smoke-loading the native library in a child JVM..." -ForegroundColor Yellow
if (!(Test-Path $jniSmokeScript)) {
    Write-Host "  SKIPPED: tools\smoke_native_load.ps1 not found" -ForegroundColor Yellow
} elseif (!(Test-Path $jniDll)) {
    Write-Host "  SKIPPED: $jniDll not found - CMake produced no native library" -ForegroundColor Yellow
} else {
    $smokeExit = Invoke-RepoToolScript -Path $jniSmokeScript -ToolArgs @('-DllPath', $jniDll)
    if ($smokeExit -eq 0) {
        Write-Host "  Native library loads and calls back correctly" -ForegroundColor Green
    } elseif ($smokeExit -eq 2) {
        Write-Host "  SKIPPED: prerequisites missing (javac / java not available)" -ForegroundColor Yellow
    } elseif ($smokeExit -eq -1) {
        Write-Host "  SKIPPED: PowerShell 7 (pwsh) is required to run tools\smoke_native_load.ps1" -ForegroundColor Yellow
    } else {
        Write-Host "  Native load smoke test FAILED - artifacts: $(Join-Path $projectRoot 'build\smoke')" -ForegroundColor Red
        $jniFailed = $true
    }
}

if ($jniFailed) {
    Write-Host ""
    Write-Host "JNI binding verification failed - build rejected" -ForegroundColor Red
    exit 1
}

Write-Host ""

# Verify the CMake output consumed by Gradle's native runtime staging task.
$dllSource = Join-Path $outputDir "fsr_native.dll"

if (Test-Path $dllSource) {
    Write-Host "Successfully built: $dllSource" -ForegroundColor Green
    $dllSize = (Get-Item $dllSource).Length
    Write-Host "DLL size: $([math]::Round($dllSize / 1024.0, 2)) KB" -ForegroundColor Cyan
} else {
    Write-Host "Error: DLL not found at $dllSource" -ForegroundColor Red
    exit 1
}

Write-Host "Build completed successfully!" -ForegroundColor Green
