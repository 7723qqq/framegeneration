$url = 'https://raw.githubusercontent.com/microsoft/DirectX-Headers/main/include/directx/d3d12.h'
$out = Join-Path $PSScriptRoot 'src\main\cpp\fidelityfx-official\include\FidelityFX\host\backends\dx12\d3d12.h'
Write-Host "Downloading d3d12.h..."
try {
    Invoke-WebRequest -Uri $url -OutFile $out -UseBasicParsing -TimeoutSec 60
    $size = (Get-Item $out).Length
    Write-Host "Success: $size bytes"
} catch {
    Write-Host "Failed: $_"
}
