@echo off
setlocal enabledelayedexpansion

echo ========================================
echo   Clean and Update FSR3 Mod
echo ========================================
echo.

set "SCRIPT_DIR=%~dp0"

set "MINECRAFT_VER=1.20.1"
set "FORGE_VER=47.4.16"
set "MOD_VERSION=1.2.0"
set "MOD_ID=framegeneration"

if exist "%SCRIPT_DIR%gradle.properties" (
    for /f "tokens=1,2 delims==" %%a in ('findstr /b /v "#" "%SCRIPT_DIR%gradle.properties"') do (
        if "%%a"=="minecraft_version" set "MINECRAFT_VER=%%b"
        if "%%a"=="forge_version" set "FORGE_VER=%%b"
        if "%%a"=="mod_version" set "MOD_VERSION=%%b"
        if "%%a"=="mod_id" set "MOD_ID=%%b"
    )
)

set "JAR_NAME=%MOD_ID%-%MOD_VERSION%.jar"
set "FORGE_DIR=%MINECRAFT_VER%-Forge_%FORGE_VER%"

echo [Step 1] Checking mods directory...
if defined MINECRAFT_GAME_DIR (
    set "MODS_DIR=%MINECRAFT_GAME_DIR%\mods"
) else (
    set "MODS_DIR=%APPDATA%\.minecraft\versions\%FORGE_DIR%\mods"
)

if not exist "%MODS_DIR%" (
    echo Error: mods directory not found!
    pause
    exit /b 1
)

echo [Step 2] Deleting old %MOD_ID% JAR files...
if exist "%MODS_DIR%\%MOD_ID%-*.jar" (
    del /q "%MODS_DIR%\%MOD_ID%-*.jar"
    echo    Deleted old JAR files
) else (
    echo    No old JAR files found
)

echo.
echo [Step 3] Deleting cached class folders...
if exist "%MODS_DIR%\com" (
    rmdir /s /q "%MODS_DIR%\com"
    echo    Deleted com folder
) else (
    echo    com folder does not exist
)

echo.
echo [Step 4] Copying new JAR file...
set "SOURCE_FILE=%SCRIPT_DIR%build\libs\%JAR_NAME%"
set "TARGET_FILE=%MODS_DIR%\%JAR_NAME%"

if not exist "%SOURCE_FILE%" (
    echo Error: Source file not found %SOURCE_FILE%
    echo Please run gradlew build first
    pause
    exit /b 1
)

copy /y "%SOURCE_FILE%" "%TARGET_FILE%"
if %errorlevel% equ 0 (
    echo    JAR file copied successfully
) else (
    echo Error: Copy failed
    pause
    exit /b 1
)

echo.
echo [Step 5] Verifying file...
if exist "%TARGET_FILE%" (
    echo    Target file exists
    dir "%TARGET_FILE%" | findstr "%MOD_ID%"
) else (
    echo    Target file does not exist
    pause
    exit /b 1
)

echo.
echo ========================================
echo   Done! Please launch game to test
echo ========================================
pause

endlocal
