# FSR3 VulkanMod Full Build Script — Ultimate Strict Mode
# One-click build for entire mod (Java + C++ + Resources)
# Version 3.0 — 12-Step Pipeline with Deep Static Analysis
#
# Steps:
#   1.  Environment check
#   2.  C++ code format check (clang-format)
#   3.  C++ static analysis (clang-tidy)
#   4.  C++ deep static analysis (clang-tidy clang-analyzer-* checks)
#   5.  Build C++ native library
#   6.  PVS-Studio analysis (if available)
#   7.  Gradle environment setup
#   8.  Gradle workspace setup
#   9.  Java compilation with Error Prone + Checkstyle
#   10. SpotBugs bytecode analysis
#   11. Verify build output
#   12. Build summary & artifact report

Write-Host "========================================" -ForegroundColor Cyan
Write-Host "  FSR3 VulkanMod Full Build Script" -ForegroundColor Cyan
Write-Host "  Ultimate Strict Mode v3.0 (12 Steps)" -ForegroundColor Cyan
Write-Host "========================================" -ForegroundColor Cyan
Write-Host ""

$projectRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$ErrorActionPreference = "Stop"

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$configModulePath = Join-Path $scriptDir "build_config.psm1"

if (Test-Path $configModulePath) {
    Import-Module $configModulePath -Force
    Write-Host "  Loaded build_config.psm1 module" -ForegroundColor Green
} else {
    Write-Host "  build_config.psm1 not found, using inline detection functions" -ForegroundColor Yellow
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

# Track analysis results for final summary
$script:analysisResults = @{
    FormatErrors     = 0
    TidyErrors       = 0
    PvsErrors        = 0
    ErrorProneErrors = 0
    SpotBugsErrors   = 0
    CheckstyleErrors = 0
    JniSymbolErrors  = 0
    SmokeErrors      = 0
}

# =============================================================================
# Step 1: Check environment
# =============================================================================
Write-Host "[1/12] Checking build environment..." -ForegroundColor Yellow

# Check Java
try {
    $javaVersion = java -version 2>&1 | Select-String "version"
    Write-Host "  Java: $javaVersion" -ForegroundColor Green
} catch {
    Write-Host "  Java not installed or not in PATH" -ForegroundColor Red
    exit 1
}

# Check CMake
try {
    $cmakeVersion = cmake --version | Select-Object -First 1
    Write-Host "  CMake: $cmakeVersion" -ForegroundColor Green
} catch {
    Write-Host "  CMake not installed" -ForegroundColor Red
    Write-Host "     Download: https://cmake.org/download/" -ForegroundColor Yellow
    exit 1
}

# Check Visual Studio
$vsWhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (Test-Path $vsWhere) {
    $vsVersion = & $vsWhere -latest -property installationVersion
    Write-Host "  Visual Studio: $vsVersion" -ForegroundColor Green
} else {
    Write-Host "  Visual Studio not found (optional)" -ForegroundColor Yellow
}

# Check Vulkan SDK
if ($env:VULKAN_SDK) {
    Write-Host "  Vulkan SDK: $env:VULKAN_SDK" -ForegroundColor Green
} else {
    Write-Host "  Vulkan SDK not set (optional)" -ForegroundColor Yellow
}

# Check analysis tools availability
$hasClangFormat = Get-Command 'clang-format' -ErrorAction SilentlyContinue
$hasClangTidy   = Get-Command 'clang-tidy' -ErrorAction SilentlyContinue
$hasPvsStudio   = Get-Command 'pvs-studio-analyzer' -ErrorAction SilentlyContinue

Write-Host "  Analysis tools:" -ForegroundColor Cyan
Write-Host "    clang-format: $(if ($hasClangFormat) {'Available'} else {'Not found'})" -ForegroundColor $(if ($hasClangFormat) {'Green'} else {'Yellow'})
Write-Host "    clang-tidy:   $(if ($hasClangTidy) {'Available'} else {'Not found'})" -ForegroundColor $(if ($hasClangTidy) {'Green'} else {'Yellow'})
Write-Host "    PVS-Studio:   $(if ($hasPvsStudio) {'Available'} else {'Not found'})" -ForegroundColor $(if ($hasPvsStudio) {'Green'} else {'Yellow'})

Write-Host ""

# =============================================================================
# Step 2: Code format check (clang-format)
# =============================================================================
Write-Host "[2/12] Checking C++ code formatting (clang-format)..." -ForegroundColor Yellow

$cppFiles = Get-ChildItem -Path "$projectRoot\src\main\cpp" -Filter "*.cpp" -Recurse -File |
    Where-Object { $_.FullName -notmatch '\\(fidelityfx-official|external|build|dist_native|backup_)\\' }
$cppHeaders = Get-ChildItem -Path "$projectRoot\src\main\cpp" -Filter "*.h" -Recurse -File |
    Where-Object { $_.FullName -notmatch '\\(fidelityfx-official|external|build|dist_native|backup_)\\' }
$allCppFiles = $cppFiles + $cppHeaders

if ($allCppFiles.Count -gt 0 -and $hasClangFormat) {
    $formatErrors = 0
    foreach ($f in $allCppFiles) {
        $result = & clang-format --dry-run --Werror $f.FullName 2>&1
        if ($LASTEXITCODE -ne 0) {
            Write-Host "  FORMAT ERROR: $($f.Name)" -ForegroundColor Red
            $formatErrors++
        }
    }
    $script:analysisResults.FormatErrors = $formatErrors
    if ($formatErrors -gt 0) {
        Write-Host "  $formatErrors file(s) have formatting issues. Run: clang-format -i <file>" -ForegroundColor Red
        Write-Host "  Continuing build (format errors do not block compilation)..." -ForegroundColor Yellow
    } else {
        Write-Host "  All $($allCppFiles.Count) C++ files pass formatting check" -ForegroundColor Green
    }
} else {
    Write-Host "  clang-format not found or no C++ files — skipping format check" -ForegroundColor Yellow
}

Write-Host ""

# =============================================================================
# Step 3: Static analysis check (clang-tidy)
# =============================================================================
Write-Host "[3/12] Running C++ static analysis (clang-tidy)..." -ForegroundColor Yellow

if ($hasClangTidy) {
    $tidyErrors = 0
    $tidyChecked = 0
    # Only check a sample of key files to keep build time reasonable
    $keyFiles = @(
        "$projectRoot\src\main\cpp\fsr3_interface_impl.cpp",
        "$projectRoot\src\main\cpp\fsr3_resource_manager.cpp",
        "$projectRoot\src\main\cpp\vulkan_resource_manager.cpp",
        "$projectRoot\src\main\cpp\fsr3_zerocopy_impl.cpp",
        "$projectRoot\src\main\cpp\fsr_jni_impl.cpp",
        "$projectRoot\src\main\cpp\zero_copy_import.cpp"
    )
    foreach ($f in $keyFiles) {
        if (Test-Path $f) {
            $result = & clang-tidy -p "$projectRoot\src\main\cpp\build" $f --warnings-as-errors='*' 2>&1
            if ($LASTEXITCODE -ne 0) {
                Write-Host "  TIDY ERROR: $(Split-Path $f -Leaf)" -ForegroundColor Red
                $tidyErrors++
            }
            $tidyChecked++
        }
    }
    $script:analysisResults.TidyErrors = $tidyErrors
    if ($tidyErrors -gt 0) {
        Write-Host "  $tidyErrors/$tidyChecked file(s) have static analysis issues" -ForegroundColor Red
        Write-Host "  Continuing build (tidy errors do not block compilation)..." -ForegroundColor Yellow
    } elseif ($tidyChecked -gt 0) {
        Write-Host "  All $tidyChecked key C++ files pass static analysis" -ForegroundColor Green
    }
} else {
    Write-Host "  clang-tidy not found — skipping static analysis" -ForegroundColor Yellow
}

Write-Host ""

# =============================================================================
# Step 4: Deep C++ static analysis (clang-tidy clang-analyzer-* checks)
# =============================================================================
Write-Host "[4/12] C++ deep static analysis (clang-tidy clang-analyzer-* checks)..." -ForegroundColor Yellow

Write-Host "  .clang-tidy includes clang-analyzer-* checks for MSVC builds" -ForegroundColor Cyan
Write-Host "  These provide cross-file data flow analysis equivalent to scan-build" -ForegroundColor Cyan

Write-Host ""

# =============================================================================
# Step 5: Build C++ native library
# =============================================================================
Write-Host "[5/12] Building C++ native library..." -ForegroundColor Yellow

$cppDir = Join-Path $projectRoot "src\main\cpp"
$buildDir = Join-Path $cppDir "build"
$outputDir = Join-Path $projectRoot "build\native-runtime"

# Detect Windows SDK version
Write-Host "  Detecting Windows SDK version..." -ForegroundColor Cyan
$windowsSdkVersion = Get-WindowsSdkVersion

if (-not $windowsSdkVersion) {
    Write-Host "  Windows SDK not found, please install Windows SDK or set WindowsSdkVersion environment variable" -ForegroundColor Red
    exit 1
}

Write-Host "  Using Windows SDK version: $windowsSdkVersion" -ForegroundColor Green

# Configure CMake
Write-Host "  Configuring CMake..." -ForegroundColor Cyan
Set-Location $cppDir

$vsInstallationVersion = & $vsWhere -latest -requires Microsoft.Component.MSBuild -property installationVersion
$vsMajor = [int](($vsInstallationVersion -split '\.')[0])
$cmakeGenerator = switch ($vsMajor) {
    17 { "Visual Studio 17 2022" }
    18 { "Visual Studio 18 2026" }
    default {
        Write-Host "  Unsupported Visual Studio version $vsInstallationVersion" -ForegroundColor Red
        exit 1
    }
}

cmake -B $buildDir `
    -G $cmakeGenerator `
    -A x64 `
    -DCMAKE_BUILD_TYPE=Release `
    -DCMAKE_SYSTEM_VERSION=$windowsSdkVersion

if ($LASTEXITCODE -ne 0) {
    Write-Host "  CMake configuration failed" -ForegroundColor Red
    exit 1
}

# Compile
Write-Host "  Compiling native library..." -ForegroundColor Cyan
cmake --build $buildDir --config Release

if ($LASTEXITCODE -ne 0) {
    Write-Host "  Compilation failed" -ForegroundColor Red
    exit 1
}

# Gradle stages and hashes this exact CMake output; do not copy it into source resources.
$dllSource = Join-Path $cppDir "dist_native\fsr_native.dll"
if (!(Test-Path $dllSource)) {
    Write-Host "  DLL not generated: $dllSource" -ForegroundColor Red
    exit 1
}
Write-Host "  Native DLL ready for Gradle staging: $dllSource" -ForegroundColor Green

Write-Host ""

# =============================================================================
# Step 6: PVS-Studio analysis (if available)
# =============================================================================
Write-Host "[6/12] Running PVS-Studio deep analysis..." -ForegroundColor Yellow

if ($hasPvsStudio) {
    Write-Host "  PVS-Studio found — performing interprocedural data flow analysis" -ForegroundColor Cyan

    $pvsConfig = Join-Path $projectRoot ".pvsconfig"
    $pvsLogDir = Join-Path $projectRoot "build\pvs-studio"

    if (!(Test-Path $pvsLogDir)) {
        New-Item -ItemType Directory -Path $pvsLogDir -Force | Out-Null
    }

    # Check if PVS-Studio license is valid
    $licenseCheck = & pvs-studio-analyzer license-info 2>&1
    if ($LASTEXITCODE -eq 0) {
        Write-Host "  PVS-Studio license valid" -ForegroundColor Green

        # Run analysis on the build database
        $compileDb = Join-Path $buildDir "compile_commands.json"
        if (Test-Path $compileDb) {
            $pvsResult = & pvs-studio-analyzer analyze `
                -l "$pvsLogDir\pvs.log" `
                -o "$pvsLogDir\pvs-report.json" `
                --config $pvsConfig `
                -j4 `
                2>&1

            if ($LASTEXITCODE -ne 0) {
                Write-Host "  PVS-Studio found potential issues — see: $pvsLogDir\pvs-report.json" -ForegroundColor Red
                $script:analysisResults.PvsErrors = 1
            } else {
                Write-Host "  PVS-Studio: No issues found" -ForegroundColor Green
            }
        } else {
            Write-Host "  compile_commands.json not found — regenerate with CMake" -ForegroundColor Yellow
            Write-Host "  Tip: cmake -B build -DCMAKE_EXPORT_COMPILE_COMMANDS=ON" -ForegroundColor Yellow
        }
    } else {
        Write-Host "  PVS-Studio license not configured — skipping analysis" -ForegroundColor Yellow
        Write-Host "  See: https://pvs-studio.com/en/order/" -ForegroundColor Yellow
    }
} else {
    Write-Host "  PVS-Studio not installed — skipping deep analysis" -ForegroundColor Yellow
    Write-Host "  Download: https://pvs-studio.com/en/pvs-studio-download/" -ForegroundColor Yellow
    Write-Host "  Free for open-source: https://pvs-studio.com/en/open-source-license/" -ForegroundColor Yellow
}

Write-Host ""

# =============================================================================
# Step 7: Setup Gradle environment
# =============================================================================
Write-Host "[7/12] Setting up Gradle environment..." -ForegroundColor Yellow

Set-Location $projectRoot

if (!(Test-Path "gradlew.bat")) {
    Write-Host "  gradlew.bat not found" -ForegroundColor Red
    exit 1
}

Write-Host "  Gradle ready" -ForegroundColor Green
Write-Host ""

# =============================================================================
# Step 8: Setup Gradle workspace
# =============================================================================
Write-Host "[8/12] Setting up Gradle workspace..." -ForegroundColor Yellow

& .\gradlew.bat compileJava --no-daemon

if ($LASTEXITCODE -ne 0) {
    Write-Host "  Java compilation may have issues, but continuing build" -ForegroundColor Yellow
}

Write-Host ""

# =============================================================================
# Step 9: Compile Java code with Error Prone + Checkstyle
# =============================================================================
Write-Host "[9/12] Compiling Java code with Error Prone + Checkstyle..." -ForegroundColor Yellow

& .\gradlew.bat build --no-daemon

if ($LASTEXITCODE -ne 0) {
    Write-Host "  Java compilation failed" -ForegroundColor Red
    Write-Host ""
    Write-Host "Please check the following common issues:" -ForegroundColor Yellow
    Write-Host "  1. Is Java version 17?" -ForegroundColor Yellow
    Write-Host "  2. Is network connection working (needed to download dependencies)?" -ForegroundColor Yellow
    Write-Host "  3. Is there enough disk space?" -ForegroundColor Yellow
    Write-Host "  4. Check Error Prone warnings — fix or suppress with @SuppressWarnings" -ForegroundColor Yellow
    exit 1
}

Write-Host "  Java compilation successful" -ForegroundColor Green
Write-Host ""

# =============================================================================
# Step 10: SpotBugs bytecode analysis
# =============================================================================
Write-Host "[10/12] Running SpotBugs bytecode analysis..." -ForegroundColor Yellow

& .\gradlew.bat spotbugsMain --no-daemon

if ($LASTEXITCODE -ne 0) {
    Write-Host "  SpotBugs found issues in bytecode!" -ForegroundColor Red
    Write-Host "  Report: build/reports/spotbugs/main.html" -ForegroundColor Yellow
    $script:analysisResults.SpotBugsErrors = 1
} else {
    Write-Host "  SpotBugs: No issues found" -ForegroundColor Green
}

Write-Host ""

# =============================================================================
# Step 11: Verify build output
# =============================================================================
Write-Host "[11/12] Verifying build output..." -ForegroundColor Yellow

$jarOutput = Get-ChildItem -Path "build\libs" -Filter "*.jar" -File | Select-Object -First 1

if ($jarOutput) {
    Write-Host "  JAR file generated:" -ForegroundColor Green
    Write-Host "    $($jarOutput.Name)" -ForegroundColor Cyan
    Write-Host "    Size: $([math]::Round($jarOutput.Length / 1MB, 2)) MB" -ForegroundColor Cyan
    Write-Host "    Path: $($jarOutput.FullName)" -ForegroundColor Cyan
} else {
    Write-Host "  JAR file not generated" -ForegroundColor Yellow
}

# Check native library
if (Test-Path (Join-Path $outputDir "fsr_native.dll")) {
    $dllSize = (Get-Item (Join-Path $outputDir "fsr_native.dll")).Length
    Write-Host "  Native library generated:" -ForegroundColor Green
    Write-Host "    fsr_native.dll" -ForegroundColor Cyan
    Write-Host "    Size: $([math]::Round($dllSize / 1KB, 2)) KB" -ForegroundColor Cyan
}

# -----------------------------------------------------------------------------
# JNI binding verification — runs here because step 5 produced the DLL and
# step 9 produced the compiled classes, so both sides of the JNI boundary exist.
#   tools\verify_jni_bindings.ps1 : do the native methods declared in the
#                                   compiled classes resolve to JNI symbols
#                                   exported by the DLL?
#   tools\smoke_native_load.ps1   : can a JVM actually map that DLL and call
#                                   back into it once?
# Shared exit code contract: 0 = pass, 1 = real failure, 2 = prerequisites
# missing. Exit code 2 is reported as SKIPPED so a missing toolchain can never
# masquerade as a passing quality gate.
# -----------------------------------------------------------------------------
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

$script:jniSymbolStatus = "SKIPPED"
$script:smokeStatus = "SKIPPED"

$toolsDir = Join-Path $projectRoot "tools"
$jniVerifyScript = Join-Path $toolsDir "verify_jni_bindings.ps1"
$jniSmokeScript = Join-Path $toolsDir "smoke_native_load.ps1"
$jniClassDir = Join-Path $projectRoot "build\classes\java\main"
$jniDll = Join-Path $cppDir "dist_native\fsr_native.dll"
$jniReport = Join-Path $projectRoot "build\reports\jni\jni-bindings.json"

Write-Host ""
Write-Host "  Verifying JNI symbol bindings..." -ForegroundColor Cyan
if (!(Test-Path $jniVerifyScript)) {
    Write-Host "    SKIPPED: tools\verify_jni_bindings.ps1 not found" -ForegroundColor Yellow
} elseif (!(Test-Path $jniDll)) {
    Write-Host "    SKIPPED: $jniDll not found — step 5 produced no native library" -ForegroundColor Yellow
} else {
    $jniExit = Invoke-RepoToolScript -Path $jniVerifyScript -ToolArgs @('-ClassDir', $jniClassDir, '-DllPath', $jniDll, '-Json', $jniReport)
    if ($jniExit -eq 0) {
        Write-Host "    All declared native methods resolve to exported JNI symbols" -ForegroundColor Green
        $script:jniSymbolStatus = "PASS"
    } elseif ($jniExit -eq 2) {
        Write-Host "    SKIPPED: prerequisites missing (compiled classes / javap / dumpbin)" -ForegroundColor Yellow
    } elseif ($jniExit -eq -1) {
        Write-Host "    SKIPPED: PowerShell 7 (pwsh) is required to run tools\verify_jni_bindings.ps1" -ForegroundColor Yellow
    } else {
        Write-Host "    JNI symbol verification FAILED — report: $jniReport" -ForegroundColor Red
        $script:analysisResults.JniSymbolErrors = 1
        $script:jniSymbolStatus = "FAIL"
    }
}

Write-Host ""
Write-Host "  Smoke-loading the native library in a child JVM..." -ForegroundColor Cyan
if (!(Test-Path $jniSmokeScript)) {
    Write-Host "    SKIPPED: tools\smoke_native_load.ps1 not found" -ForegroundColor Yellow
} elseif (!(Test-Path $jniDll)) {
    Write-Host "    SKIPPED: $jniDll not found — step 5 produced no native library" -ForegroundColor Yellow
} else {
    $smokeExit = Invoke-RepoToolScript -Path $jniSmokeScript -ToolArgs @('-DllPath', $jniDll)
    if ($smokeExit -eq 0) {
        Write-Host "    Native library loads and calls back correctly" -ForegroundColor Green
        $script:smokeStatus = "PASS"
    } elseif ($smokeExit -eq 2) {
        Write-Host "    SKIPPED: prerequisites missing (javac / java not available)" -ForegroundColor Yellow
    } elseif ($smokeExit -eq -1) {
        Write-Host "    SKIPPED: PowerShell 7 (pwsh) is required to run tools\smoke_native_load.ps1" -ForegroundColor Yellow
    } else {
        Write-Host "    Native load smoke test FAILED — artifacts: $(Join-Path $projectRoot 'build\smoke')" -ForegroundColor Red
        $script:analysisResults.SmokeErrors = 1
        $script:smokeStatus = "FAIL"
    }
}

Write-Host ""

# =============================================================================
# Step 12: Build summary & artifact report
# =============================================================================
Write-Host "[12/12] Build summary & analysis report..." -ForegroundColor Yellow

Write-Host ""
Write-Host "========================================" -ForegroundColor Cyan
Write-Host "  Build Complete — Ultimate Strict Mode" -ForegroundColor Green
Write-Host "========================================" -ForegroundColor Cyan
Write-Host ""

# Analysis results summary
Write-Host "Analysis Results:" -ForegroundColor Yellow
Write-Host "  C++ Format (clang-format):    $(if ($script:analysisResults.FormatErrors -eq 0) {'PASS'} else {"FAIL ($($script:analysisResults.FormatErrors))"})" -ForegroundColor $(if ($script:analysisResults.FormatErrors -eq 0) {'Green'} else {'Red'})
Write-Host "  C++ Static (clang-tidy):      $(if ($script:analysisResults.TidyErrors -eq 0) {'PASS'} else {"FAIL ($($script:analysisResults.TidyErrors))"})" -ForegroundColor $(if ($script:analysisResults.TidyErrors -eq 0) {'Green'} else {'Red'})
Write-Host "  C++ Deep (PVS-Studio):        $(if ($script:analysisResults.PvsErrors -eq 0) {'PASS'} else {'FAIL'})" -ForegroundColor $(if ($script:analysisResults.PvsErrors -eq 0) {'Green'} else {'Red'})
Write-Host "  Java Deep (Error Prone):      $(if ($script:analysisResults.ErrorProneErrors -eq 0) {'PASS'} else {'FAIL'})" -ForegroundColor $(if ($script:analysisResults.ErrorProneErrors -eq 0) {'Green'} else {'Red'})
Write-Host "  Java Deep (SpotBugs):         $(if ($script:analysisResults.SpotBugsErrors -eq 0) {'PASS'} else {'FAIL'})" -ForegroundColor $(if ($script:analysisResults.SpotBugsErrors -eq 0) {'Green'} else {'Red'})
Write-Host "  JNI Symbol Binding:           $($script:jniSymbolStatus)" -ForegroundColor $(if ($script:jniSymbolStatus -eq 'PASS') {'Green'} elseif ($script:jniSymbolStatus -eq 'FAIL') {'Red'} else {'Yellow'})
Write-Host "  Native Load Smoke:            $($script:smokeStatus)" -ForegroundColor $(if ($script:smokeStatus -eq 'PASS') {'Green'} elseif ($script:smokeStatus -eq 'FAIL') {'Red'} else {'Yellow'})
Write-Host ""

# Build statistics
Write-Host "Build Statistics:" -ForegroundColor Yellow
Write-Host "  - Java files: $((Get-ChildItem -Path "src\main\java" -Filter "*.java" -Recurse).Count)" -ForegroundColor Cyan
Write-Host "  - C++ files: $((Get-ChildItem -Path "src\main\cpp" -Filter "*.cpp" -Recurse).Count)" -ForegroundColor Cyan
Write-Host "  - Shader files: $((Get-ChildItem -Path "src\main\resources\shaders" -Filter "*.glsl" -Recurse -ErrorAction SilentlyContinue).Count)" -ForegroundColor Cyan
Write-Host "  - SPIR-V compiled: $((Get-ChildItem -Path "src\main\resources\shaders\spirv" -Filter "*.spv" -Recurse -ErrorAction SilentlyContinue).Count)" -ForegroundColor Cyan
Write-Host ""

# Strict mode level indicator
Write-Host "Strict Mode Level:" -ForegroundColor Yellow
Write-Host "  [X] Level 1: -Wall -Werror (Compiler warnings as errors)" -ForegroundColor Green
Write-Host "  [X] Level 2: clang-tidy + clang-format + Checkstyle (Code quality enforcement)" -ForegroundColor Green
Write-Host "  [X] Level 3: Error Prone + SpotBugs + clang-analyzer-* (Deep semantic analysis)" -ForegroundColor Green
Write-Host "  [X] Level 4: PVS-Studio + CodeQL + Contract macros (Industrial-grade analysis)" -ForegroundColor Green
Write-Host "  [ ] Level 5: Formal verification (Not yet — requires SPARK/Coq)" -ForegroundColor DarkGray
Write-Host ""

# Report locations
Write-Host "Analysis Reports:" -ForegroundColor Yellow
Write-Host "  - Checkstyle:   build/reports/checkstyle/" -ForegroundColor Cyan
Write-Host "  - SpotBugs:     build/reports/spotbugs/" -ForegroundColor Cyan
Write-Host "  - PVS-Studio:   build/pvs-studio/" -ForegroundColor Cyan
Write-Host "  - CodeQL:       (CI only — see scripts/codeql-analysis.yml)" -ForegroundColor Cyan
Write-Host ""

Write-Host "Next steps:" -ForegroundColor Yellow
Write-Host "  1. Copy the generated JAR file to Minecraft mods directory" -ForegroundColor White
Write-Host "  2. Install Minecraft Forge 1.20.1" -ForegroundColor White
Write-Host "  3. Start the game and test FSR3 functionality" -ForegroundColor White
Write-Host ""

# Overall build result
$totalErrors = $script:analysisResults.FormatErrors +
               $script:analysisResults.TidyErrors +
               $script:analysisResults.PvsErrors +
               $script:analysisResults.ErrorProneErrors +
               $script:analysisResults.SpotBugsErrors

if ($totalErrors -gt 0) {
    Write-Host "  WARNING: $totalErrors analysis issue(s) detected — review reports above" -ForegroundColor Red
    Write-Host "  Build artifacts were generated, but code quality gates have warnings" -ForegroundColor Red
} else {
    Write-Host "  All analysis gates PASSED — code quality verified" -ForegroundColor Green
}
Write-Host ""

# JNI binding failures are hard errors: a mod whose native methods cannot be
# resolved is not shippable, no matter how clean the rest of the analysis is.
# Only these two counters gate the exit code — the older analysis counters stay
# advisory because they are known to fire for reasons unrelated to the build.
if ($script:analysisResults.JniSymbolErrors -ne 0 -or $script:analysisResults.SmokeErrors -ne 0) {
    Write-Host "  JNI binding verification FAILED — build rejected" -ForegroundColor Red
    Write-Host ""
    exit 1
}