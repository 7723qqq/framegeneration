<#
End-to-End Flow Runner
- Builds the project (Java via Gradle, C/C++ via CMake when present) and runs the main
  executable to exercise the full code path. This is a pragmatic, real flow that
  exercises actual components instead of stubs.
Note: This script is Windows-specific (PowerShell).
#>
"""End-to-end flow runner for the FrameGeneration project"""

$ErrorActionPreference = 'Stop'

# Resolve project root (assumes this script is in <root>/scripts)
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Definition
$rootDir = Resolve-Path (Join-Path $scriptDir "..")
$rootDir = $rootDir.Path

# Logging
$logDir = Join-Path $rootDir "logs"
if (!(Test-Path $logDir)) { New-Item -ItemType Directory -Path $logDir | Out-Null }
$logPath = Join-Path $logDir "e2e_flow.log"
if (Test-Path $logPath) { Remove-Item $logPath -Force }

Write-Output "Starting end-to-end flow..." | Tee-Object -FilePath $logPath -Append

try {
  # Step 1: Build Java components (if Gradle wrapper exists or system Gradle is installed)
  $gradleWrapper = Join-Path $rootDir "gradlew.bat"
  if (Test-Path $gradleWrapper) {
    Write-Output "[BUILD] Java components via Gradle wrapper" | Tee-Object -FilePath $logPath -Append
    & $gradleWrapper clean assemble 2>&1 | Tee-Object -FilePath $logPath -Append
  } elseif (Get-Command gradle -ErrorAction SilentlyContinue) {
    Write-Output "[BUILD] Java components via system Gradle" | Tee-Object -FilePath $logPath -Append
    & gradle clean build 2>&1 | Tee-Object -FilePath $logPath -Append
  } else {
    Write-Output "[BUILD] No Gradle wrapper or Gradle installed; skipping Java build" | Tee-Object -FilePath $logPath -Append
  }

  # Step 2: Build CMake targets (if CMakeLists.txt exists)
  $cmakeLists = Join-Path $rootDir "CMakeLists.txt"
  if (Test-Path $cmakeLists) {
    $buildDir = Join-Path $rootDir "out\build_e2e"
    if (Test-Path $buildDir) { Remove-Item -Recurse -Force $buildDir }
    New-Item -ItemType Directory -Path $buildDir | Out-Null
    Write-Output "[BUILD] Configuring with CMake" | Tee-Object -FilePath $logPath -Append
    cmake -S "$rootDir" -B "$buildDir" -DCMAKE_BUILD_TYPE=Release 2>&1 | Tee-Object -FilePath $logPath -Append
    if ($LASTEXITCODE -ne 0) { throw "CMake configuration failed" }
    Write-Output "[BUILD] Building with CMake" | Tee-Object -FilePath $logPath -Append
    cmake --build "$buildDir" --config Release 2>&1 | Tee-Object -FilePath $logPath -Append
    if ($LASTEXITCODE -ne 0) { throw "CMake build failed" }
  } else {
    Write-Output "[BUILD] No CMakeLists.txt found; skipping CMake build" | Tee-Object -FilePath $logPath -Append
  }

  # Step 3: Run the end-to-end executable (best effort across common locations)
  $exeCandidates = @(
    Join-Path $rootDir "ConsoleApplication1\x64\Debug\ConsoleApplication1.exe",
    Join-Path $rootDir "ConsoleApplication1\x64\Release\ConsoleApplication1.exe",
    Join-Path $rootDir "out\build\x64-Debug\ConsoleApplication1.exe",
    Join-Path $rootDir "out\build\Release\ConsoleApplication1.exe"
  )
  $exeToRun = $null
  foreach ($p in $exeCandidates) { if (Test-Path $p) { $exeToRun = $p; break } }

  if ($exeToRun -ne $null) {
    Write-Output "[RUN] Executing: $exeToRun" | Tee-Object -FilePath $logPath -Append
    & "$exeToRun" 2>&1 | Tee-Object -FilePath $logPath -Append
    $exitCode = $LASTEXITCODE
    if ($exitCode -ne 0) { throw "End-to-end flow failed with exit code $exitCode" }
    Write-Output "[RUN] End-to-end flow completed successfully" | Tee-Object -FilePath $logPath -Append
  } else {
    Write-Output "[RUN] Executable not found; end-to-end flow cannot run" | Tee-Object -FilePath $logPath -Append
  }
}
catch {
  Write-Error $_.Exception.Message
  exit 1
}

Write-Output "End-to-end flow script finished." | Tee-Object -FilePath $logPath -Append
exit 0
