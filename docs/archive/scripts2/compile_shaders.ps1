#!/usr/bin/env pwsh
# FSR3 Shader Compilation Script
# Compile HLSL Shader to SPIR-V (requires glslangValidator)

param(
    [string]$OutputDir = "build\shaders",
    [string]$Backend = "dx12",
    [string]$Platform = "vulkan"
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

Write-Host "========================================================" -ForegroundColor Cyan
Write-Host "     FSR3 Shader Compilation (HLSL to SPIR-V)" -ForegroundColor Cyan
Write-Host "========================================================" -ForegroundColor Cyan
Write-Host ""

# Check if glslangValidator is available
$GlslangValidator = "glslangValidator"
$Dxc = "dxc"

function Test-Compiler($compiler, $command) {
    try {
        & $compiler $command 2>&1 | Out-Null
        return $true
    } catch {
        return $false
    }
}

$HasGlslang = Test-Path $GlslangValidator
$HasDxc = Test-Path $Dxc

Write-Host "Checking compilers:" -ForegroundColor Yellow
if ($HasGlslang) {
    Write-Host "  glslangValidator available" -ForegroundColor Green
} else {
    Write-Host "  glslangValidator not available" -ForegroundColor Red
    Write-Host "     Install: pip install glslang or download from GitHub" -ForegroundColor Gray
}

if ($HasDxc) {
    Write-Host "  dxc (DirectX Compiler) available" -ForegroundColor Green
} else {
    Write-Host "  dxc not available" -ForegroundColor Red
    Write-Host "     Install: download from DirectX Shader Compiler GitHub" -ForegroundColor Gray
}

Write-Host ""

# If no compiler is available, try to use dxc to compile to SPIR-V (if supported)
if (-not $HasGlslang -and -not $HasDxc) {
    Write-Host "Warning: No available shader compiler found!" -ForegroundColor Yellow
    Write-Host "Recommended to install one of:" -ForegroundColor Gray
    Write-Host "  1. glslangValidator: https://github.com/KhronosGroup/glslang" -ForegroundColor Gray
    Write-Host "  2. dxc (DirectX Compiler): https://github.com/Microsoft/DirectXShaderCompiler" -ForegroundColor Gray
    Write-Host ""
    Write-Host "Note: If compilers are missing, the program will try to load pre-compiled SPIR-V from files" -ForegroundColor Cyan
    exit 0
}

# Setup output directory
$OutputDir = Join-Path $PSScriptRoot "..\$OutputDir"
if (-not (Test-Path $OutputDir)) {
    New-Item -ItemType Directory -Path $OutputDir | Out-Null
    Write-Host "Created output directory: $OutputDir" -ForegroundColor Green
} else {
    Write-Host "Output directory: $OutputDir" -ForegroundColor Green
}
Write-Host ""

# Shader directory
$ShaderDir = Join-Path $PSScriptRoot "src\main\cpp\fidelityfx-official\src\backends\$Backend\shaders"

if (-not (Test-Path $ShaderDir)) {
    Write-Host "Error: Shader directory not found: $ShaderDir" -ForegroundColor Red
    exit 1
}

Write-Host "Shader directory: $ShaderDir" -ForegroundColor Green
Write-Host ""

# Shader list to compile
$ShaderCategories = @(
    @{ Name = "fsr3"; Path = "fsr3" },
    @{ Name = "fsr3upscaler"; Path = "fsr3upscaler" },
    @{ Name = "opticalflow"; Path = "opticalflow" },
    @{ Name = "frameinterpolation"; Path = "frameinterpolation" },
    @{ Name = "fsr2"; Path = "fsr2" },
    @{ Name = "fsr1"; Path = "fsr1" },
)

function Compile-Shader {
    param(
        [string]$InputFile,
        [string]$OutputFile,
        [string]$Category
    )

    $BaseName = (Split-Path $InputFile -Leaf).Replace(".hlsl", "")

    if ($HasGlslang) {
        # glslangValidator HLSL to SPIR-V
        $cmd = "$GlslangValidator -V `"$InputFile`" -o `"$OutputFile`""
        try {
            & $cmd 2>&1 | Out-Null
            Write-Host "  [$Category] $BaseName" -ForegroundColor Green
            return $true
        } catch {
            Write-Host "  [$Category] $BaseName (compilation failed)" -ForegroundColor Red
            return $false
        }
    } elseif ($HasDxc) {
        # dxc HLSL to SPIR-V
        $cmd = "$Dxc -T cs_6_3 -E main -spirv -Fo`"$OutputFile`" `"$InputFile`""
        try {
            & $cmd 2>&1 | Out-Null
            Write-Host "  [$Category] $BaseName" -ForegroundColor Green
            return $true
        } catch {
            Write-Host "  [$Category] $BaseName (compilation failed)" -ForegroundColor Red
            return $false
        }
    }

    return $false
}

$CompiledCount = 0
$FailedCount = 0

foreach ($Category in $ShaderCategories) {
    $CategoryDir = Join-Path $ShaderDir $Category.Path
    if (Test-Path $CategoryDir) {
        Write-Host "Compiling [$($Category.Name)]..." -ForegroundColor Cyan

        $CategoryOutputDir = Join-Path $OutputDir $Category.Name
        if (-not (Test-Path $CategoryOutputDir)) {
            New-Item -ItemType Directory -Path $CategoryOutputDir | Out-Null
        }

        $Shaders = Get-ChildItem -Path $CategoryDir -Filter "*.hlsl"
        foreach ($Shader in $Shaders) {
            $OutputFile = Join-Path $CategoryOutputDir ($Shader.Name -replace "\.hlsl$", ".spv")
            if (Compile-Shader -InputFile $Shader.FullName -OutputFile $OutputFile -Category $Category.Name) {
                $CompiledCount++
            } else {
                $FailedCount++
            }
        }
    } else {
        Write-Host "  Skipped: directory not found" -ForegroundColor Yellow
    }
}

Write-Host ""
Write-Host "========================================================" -ForegroundColor Cyan
Write-Host "                  Compilation Complete" -ForegroundColor Cyan
Write-Host "========================================================" -ForegroundColor Cyan
Write-Host ""
Write-Host "Statistics:" -ForegroundColor White
Write-Host "  Success: $CompiledCount" -ForegroundColor Green
Write-Host "  Failed: $FailedCount" -ForegroundColor $(if($FailedCount -eq 0) { "Green" } else { "Red" })
Write-Host ""
Write-Host "SPIR-V output path: $OutputDir" -ForegroundColor Cyan
Write-Host ""

if ($FailedCount -gt 0) {
    exit 1
}
exit 0
