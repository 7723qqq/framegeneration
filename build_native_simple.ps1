# FSR3 VulkanMod Build Script
Write-Host "Building FSR3 VulkanMod..."

# Check CMake
try {
    $cmakeVersion = cmake --version
    Write-Host "Found CMake: $cmakeVersion"
} catch {
    Write-Host "Error: CMake not found"
    exit 1
}

# Configure and build
Set-Location "src\main\cpp"

cmake -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_BUILD_TYPE=Release
if ($LASTEXITCODE -ne 0) {
    Write-Host "CMake configuration failed"
    exit 1
}

cmake --build build --config Release
if ($LASTEXITCODE -ne 0) {
    Write-Host "Build failed"
    exit 1
}

Write-Host "Build completed successfully"