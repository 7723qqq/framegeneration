@echo off
echo ============================================
echo FSR3 VulkanMod Shader Compiler
echo ============================================

set VULKAN_SDK_DIR=

if defined VULKAN_SDK (
    set VULKAN_SDK_DIR=%VULKAN_SDK%
    goto :found_vulkan
)

if defined WINDIR (
    set "VULKAN_CANDIDATES=%WINDIR%\VulkanSDK"
) else (
    if defined SystemRoot (
        set "VULKAN_CANDIDATES=%SystemRoot%\VulkanSDK"
    ) else (
        set "VULKAN_CANDIDATES="
    )
)

if defined ProgramFiles (
    set "VULKAN_CANDIDATES=%VULKAN_CANDIDATES% %ProgramFiles%\VulkanSDK"
)
if defined "ProgramFiles(x86)" (
    set "VULKAN_CANDIDATES=%VULKAN_CANDIDATES% %ProgramFiles(x86)%\VulkanSDK"
)

for %%D in (%VULKAN_CANDIDATES%) do (
    if exist "%%D\Bin\glslangValidator.exe" (
        set VULKAN_SDK_DIR=%%D
        goto :found_vulkan
    )
)

where glslangValidator >nul 2>&1
if %errorlevel% == 0 (
    set GLSLANG=glslangValidator
    goto :compile
)

echo [ERROR] Vulkan SDK or glslangValidator not found
echo Please install Vulkan SDK or ensure glslangValidator is in PATH
echo Download: https://vulkan.lunarg.com/sdk/home
pause
exit /b 1

:found_vulkan
echo [INFO] Found Vulkan SDK: %VULKAN_SDK_DIR%
set GLSLANG=%VULKAN_SDK_DIR%\Bin\glslangValidator.exe

if not exist "%GLSLANG%" (
    echo [ERROR] glslangValidator not found: %GLSLANG%
    pause
    exit /b 1
)

:compile
echo [INFO] Using compiler: %GLSLANG%
echo.

setlocal enabledelayedexpansion

REM Set output directory for compiled SPIR-V shaders
REM Default: output to the shaders source directory (same as source files)
REM To output to runtime directory, set SPIRV_OUTPUT_DIR environment variable
if not defined SPIRV_OUTPUT_DIR (
    set "SPIRV_OUTPUT_DIR=%CD%"
)

REM Ensure output directory exists
if not exist "%SPIRV_OUTPUT_DIR%" (
    mkdir "%SPIRV_OUTPUT_DIR%" 2>nul
)

echo [INFO] Output directory: %SPIRV_OUTPUT_DIR%
echo.

echo [COMPILE] FSR 1.0 EASU shader...
"%GLSLANG%" -V fsr1_easu_compute.glsl -o "%SPIRV_OUTPUT_DIR%\fsr1_easu.spv" -S comp --target-env vulkan1.2
if %errorlevel% neq 0 (
    echo [ERROR] FSR 1.0 EASU compilation failed
    pause
    exit /b 1
)
echo [SUCCESS] fsr1_easu.spv

echo [COMPILE] FSR 1.0 RCAS shader...
"%GLSLANG%" -V fsr1_rcas_compute.glsl -o "%SPIRV_OUTPUT_DIR%\fsr1_rcas.spv" -S comp --target-env vulkan1.2
if %errorlevel% neq 0 (
    echo [ERROR] FSR 1.0 RCAS compilation failed
    pause
    exit /b 1
)
echo [SUCCESS] fsr1_rcas.spv

echo [COMPILE] Motion vector shader...
"%GLSLANG%" -V motion_vector_compute.glsl -o "%SPIRV_OUTPUT_DIR%\motion_vector.spv" -S comp --target-env vulkan1.2
if %errorlevel% neq 0 (
    echo [ERROR] Motion vector shader compilation failed
    pause
    exit /b 1
)
echo [SUCCESS] motion_vector.spv

echo [COMPILE] FSR4 RCAS shader...
"%GLSLANG%" -V fsr4_rcas.comp -o "%SPIRV_OUTPUT_DIR%\fsr4_rcas.spv" -S comp --target-env vulkan1.2
if %errorlevel% neq 0 (
    echo [ERROR] FSR4 RCAS compilation failed
    pause
    exit /b 1
)
echo [SUCCESS] fsr4_rcas.spv

echo.
echo ============================================
echo All shaders compiled successfully!
echo ============================================
echo.
echo Generated files:
dir /b "%SPIRV_OUTPUT_DIR%\*.spv" 2>nul || dir /b *.spv
echo.
pause
