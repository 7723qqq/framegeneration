@echo off
setlocal enabledelayedexpansion

echo FSR4 Community Model Downloader
echo ================================
echo.

set MODEL_DIR=src\main\resources\models
set MODEL_FILE=fsr4_model.bin
set MODEL_PATH=%MODEL_DIR%\%MODEL_FILE%

if not exist "%MODEL_DIR%" mkdir "%MODEL_DIR%"

if exist "%MODEL_PATH%" (
    echo Model file already exists: %MODEL_PATH%
    echo Checking file size...
    for %%A in ("%MODEL_PATH%") do set SIZE=%%~zA
    echo File size: !SIZE! bytes
    if !SIZE! GTR 1000000 (
        echo Model file appears valid.
        goto :end
    ) else (
        echo Model file appears corrupted, re-downloading...
        del "%MODEL_PATH%"
    )
)

echo.
echo Attempting to download FSR4 community model...
echo.

set URL1=https://github.com/optiscaler/OptiScaler/releases/download/v1.0/fsr4_model.bin
set URL2=https://raw.githubusercontent.com/optiscaler/OptiScaler/main/OptiScaler/dependencies/fsr4/fsr4_model.bin
set URL3=https://github.com/GPUOpen-Effects/FidelityFX-FSR4/raw/main/models/fsr4_model.bin

echo Trying URL 1: %URL1%
curl -L -o "%MODEL_PATH%" "%URL1%" --connect-timeout 30 --max-time 120
if exist "%MODEL_PATH%" (
    for %%A in ("%MODEL_PATH%") do set SIZE=%%~zA
    if !SIZE! GTR 1000000 (
        echo Download successful! File size: !SIZE! bytes
        goto :end
    )
)

echo.
echo Trying URL 2: %URL2%
curl -L -o "%MODEL_PATH%" "%URL2%" --connect-timeout 30 --max-time 120
if exist "%MODEL_PATH%" (
    for %%A in ("%MODEL_PATH%") do set SIZE=%%~zA
    if !SIZE! GTR 1000000 (
        echo Download successful! File size: !SIZE! bytes
        goto :end
    )
)

echo.
echo Trying URL 3: %URL3%
curl -L -o "%MODEL_PATH%" "%URL3%" --connect-timeout 30 --max-time 120
if exist "%MODEL_PATH%" (
    for %%A in ("%MODEL_PATH%") do set SIZE=%%~zA
    if !SIZE! GTR 1000000 (
        echo Download successful! File size: !SIZE! bytes
        goto :end
    )
)

echo.
echo ========================================
echo Automatic download failed.
echo.
echo Please download the FSR4 model manually:
echo 1. Visit: https://github.com/optiscaler/OptiScaler
echo 2. Download fsr4_model.bin from releases
echo 3. Place it in: %MODEL_DIR%
echo.
echo Or use your browser to download from:
echo %URL1%
echo ========================================

:end
echo.
pause
