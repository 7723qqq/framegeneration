@echo off
REM Official AMD FidelityFX SDK Build Script for Minecraft FSR Integration
REM Copyright (c) 2023 Advanced Micro Devices, Inc. All rights reserved.
REM Modified for Minecraft FSR integration by framegeneration project

echo ================================================
echo Building Official AMD FidelityFX SDK Integration
echo ================================================

setlocal

REM Set environment variables
set PROJECT_ROOT=%~dp0
set BUILD_DIR=%PROJECT_ROOT%build\official_sdk
set SRC_DIR=%PROJECT_ROOT%src\main\cpp\official

REM Check if required tools are available
where cmake >nul 2>&1
if %errorlevel% neq 0 (
    echo ERROR: CMake not found in PATH
    echo Please install CMake and add it to your PATH
    exit /b 1
)

where cl >nul 2>&1
if %errorlevel% neq 0 (
    echo WARNING: Visual Studio compiler not found
    echo Attempting to use system compiler...
)

REM Check if Vulkan SDK is available
if "%VULKAN_SDK%"=="" (
    echo WARNING: VULKAN_SDK environment variable not set
    echo Attempting to use default Vulkan SDK path...
    set VULKAN_SDK=C:\VulkanSDK\1.4.341.1
)

if not exist "%VULKAN_SDK%" (
    echo ERROR: Vulkan SDK not found at %VULKAN_SDK%
    echo Please install Vulkan SDK or set VULKAN_SDK environment variable
    exit /b 1
)

REM Check if Java is available
where java >nul 2>&1
if %errorlevel% neq 0 (
    echo ERROR: Java not found in PATH
    echo Please install Java and add it to your PATH
    exit /b 1
)

REM Create build directory
if not exist "%BUILD_DIR%" (
    mkdir "%BUILD_DIR%"
)

REM Configure the project
echo.
echo Configuring project...
cd /d "%BUILD_DIR%"
cmake "%SRC_DIR%" -DCMAKE_BUILD_TYPE=Release

if %errorlevel% neq 0 (
    echo ERROR: CMake configuration failed
    exit /b 1
)

REM Build the project
echo.
echo Building project...
cmake --build . --config Release --parallel

if %errorlevel% neq 0 (
    echo ERROR: Build failed
    exit /b 1
)

REM Copy the built library to resources directory
set RESOURCES_DIR=%PROJECT_ROOT%src\main\resources\native
if not exist "%RESOURCES_DIR%" (
    mkdir "%RESOURCES_DIR%"
)

if exist "%BUILD_DIR%\Release\fsr_adapter.dll" (
    copy "%BUILD_DIR%\Release\fsr_adapter.dll" "%RESOURCES_DIR%\fsr_adapter.dll" /Y
    echo Copied fsr_adapter.dll to resources
) else if exist "%BUILD_DIR%\fsr_adapter.dll" (
    copy "%BUILD_DIR%\fsr_adapter.dll" "%RESOURCES_DIR%\fsr_adapter.dll" /Y
    echo Copied fsr_adapter.dll to resources
) else (
    echo WARNING: Built library not found in expected location
)

REM Run tests if available
if exist "%BUILD_DIR%\Release\fsr_official_test.exe" (
    echo.
    echo Running tests...
    "%BUILD_DIR%\Release\fsr_official_test.exe"
) else if exist "%BUILD_DIR%\fsr_official_test" (
    echo.
    echo Running tests...
    "%BUILD_DIR%\fsr_official_test"
)

echo.
echo ================================================
echo Build completed successfully!
echo ================================================
echo.
echo Library: %RESOURCES_DIR%\fsr_adapter.dll
echo Build directory: %BUILD_DIR%
echo.

endlocal
pause