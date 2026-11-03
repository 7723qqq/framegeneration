# Visual Studio Developer Environment Setup

Write-Host "====================================================================" -ForegroundColor Cyan
Write-Host "Visual Studio 2022 Developer Environment Setup" -ForegroundColor Cyan
Write-Host "====================================================================" -ForegroundColor Cyan
Write-Host ""

# Find Visual Studio installation path
$vsInstallPath = Get-ChildItem "C:\Program Files\Microsoft Visual Studio" -Directory | 
    Where-Object { $_.Name -match "^2022" -or $_.Name -match "^Enterprise" -or $_.Name -Match "^Community" } |
    Sort-Object Name -Descending |
    Select-Object -First 1

if ($vsInstallPath) {
    Write-Host "Found Visual Studio: $($vsInstallPath.FullName)" -ForegroundColor Green
    Write-Host ""
    
    # Find vswhere
    $vswherePath = Join-Path $vsInstallPath.FullName "Common7\Tools\vswhere.exe"
    
    if (Test-Path $vswherePath) {
        Write-Host "vswhere found: $vswherePath" -ForegroundColor Green
        Write-Host ""
        
        # Get latest installation path
        $vsInfo = & $vswherePath -latest -products * -requires Microsoft.VisualStudio.Workload.NativeDesktop -format json
        $vsJson = $vsInfo | ConvertFrom-Json
        
        if ($vsJson installations) {
            $installPath = $vsJson installations[0].installationPath
            Write-Host "Installation Path: $installPath" -ForegroundColor Green
            Write-Host ""
            
            # Set up environment
            $vsDevCmd = Join-Path $installPath "Common7\Tools\VsDevCmd.bat"
            
            if (Test-Path $vsDevCmd) {
                Write-Host "Setting up Visual Studio environment..." -ForegroundColor Yellow
                & $vsDevCmd -arch x64
                Write-Host ""
                
                # Check if DXC is available now
                Write-Host "Checking for DXC..." -ForegroundColor Yellow
                $dxcExe = Get-Command dxc.exe -ErrorAction SilentlyContinue
                if ($dxcExe) {
                    Write-Host "✅ DXC found: $($dxcExe.Source)" -ForegroundColor Green
                } else {
                    Write-Host "⚠️ DXC not found in environment" -ForegroundColor Yellow
                }
                
                # Check for cl.exe
                Write-Host ""
                Write-Host "Checking for MSVC compiler..." -ForegroundColor Yellow
                $clExe = Get-Command cl.exe -ErrorAction SilentlyContinue
                if ($clExe) {
                    Write-Host "✅ MSVC Compiler found: $($clExe.Source)" -ForegroundColor Green
                } else {
                    Write-Host "⚠️ MSVC Compiler not found" -ForegroundColor Yellow
                }
            } else {
                Write-Host "⚠️ VsDevCmd.bat not found at: $vsDevCmd" -ForegroundColor Red
            }
        } else {
            Write-Host "⚠️ No Visual Studio installation with Native Desktop workload found" -ForegroundColor Yellow
        }
    } else {
        Write-Host "⚠️ vswhere.exe not found" -ForegroundColor Red
    }
} else {
    Write-Host "⚠️ Visual Studio installation not found" -ForegroundColor Red
}

Write-Host ""
Write-Host "====================================================================" -ForegroundColor Cyan
