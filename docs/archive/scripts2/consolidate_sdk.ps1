# SDK 整合脚本 - 从各 SDK 副本复制所需文件到统一目录
param(
    [string]$SdkRoot = "D:\mc\mod\framegeneration\amdsdk\amdsdk",
    [string]$Dest = "D:\mc\mod\framegeneration\amdsdk\fsr-sdk"
)

Write-Host "=== 复制 SDK 1.x 头文件 ===" 

# SDK 1.x host headers
Copy-Item "$SdkRoot\FidelityFX-SDK-release-FSR3-3.0.4\sdk\include\FidelityFX\host\*.h" "$Dest\sdk_1.x\include\FidelityFX\host\" -Force
Write-Host "  host/*.h -> sdk_1.x/include/FidelityFX/host/"

# SDK 1.x Vulkan backend
Copy-Item "$SdkRoot\FidelityFX-SDK-release-FSR3-3.0.4\sdk\include\FidelityFX\host\backends\vk\*.h" "$Dest\sdk_1.x\include\FidelityFX\host\backends\vk\" -Force
Write-Host "  host/backends/vk/*.h -> sdk_1.x/include/FidelityFX/host/backends/vk/"

# SDK 1.x GPU headers (所有功能子目录 - blur/cacao/cas/classifier/denoiser/dof/frameinterpolation/fsr1/fsr2/fsr3/fsr3upscaler/lens/lpm/opticalflow/parallelsort/spd/sssr/vrs)
Remove-Item "$Dest\sdk_1.x\include\FidelityFX\gpu" -Recurse -Force -ErrorAction SilentlyContinue
Copy-Item "$SdkRoot\FidelityFX-SDK-release-FSR3-3.0.4\sdk\include\FidelityFX\gpu" "$Dest\sdk_1.x\include\FidelityFX\" -Recurse -Force
Write-Host "  gpu/ (full) -> sdk_1.x/include/FidelityFX/gpu/"

Write-Host "`n=== 复制 SDK 2.x 头文件 ==="

# ============================================================
# SDK 2.2.0 — 匹配 api/ 目录布局（ffx_sdk22 CMake target 所需）
# ============================================================
$sdk22 = "$SdkRoot\FidelityFX-SDK-2.2.0\Kits\FidelityFX"
$sdk22Dest = "$Dest\sdk_2.x"

# 清空重建
Remove-Item "$sdk22Dest\api" -Recurse -Force -ErrorAction SilentlyContinue
Remove-Item "$sdk22Dest\upscalers" -Recurse -Force -ErrorAction SilentlyContinue

# Public API headers → api/include/
New-Item -ItemType Directory -Force "$sdk22Dest\api\include\dx12" | Out-Null
Copy-Item "$sdk22\api\include\*.h"   "$sdk22Dest\api\include\" -Force
Copy-Item "$sdk22\api\include\*.hpp" "$sdk22Dest\api\include\" -Force
Copy-Item "$sdk22\api\include\dx12\*.h"   "$sdk22Dest\api\include\dx12\" -Force
Copy-Item "$sdk22\api\include\dx12\*.hpp" "$sdk22Dest\api\include\dx12\" -Force
Write-Host "  api/include/ -> $sdk22Dest/api/include/"

# Internal headers → api/internal/
New-Item -ItemType Directory -Force "$sdk22Dest\api\internal\gpu" | Out-Null
Copy-Item "$sdk22\api\internal\*.h"   "$sdk22Dest\api\internal\" -Force
Copy-Item "$sdk22\api\internal\*.cpp" "$sdk22Dest\api\internal\" -Force
Copy-Item "$sdk22\api\internal\gpu\*.h" "$sdk22Dest\api\internal\gpu\" -Force
Write-Host "  api/internal/ -> $sdk22Dest/api/internal/"

# Upscalers headers → upscalers/include/
New-Item -ItemType Directory -Force "$sdk22Dest\upscalers\include" | Out-Null
Copy-Item "$sdk22\upscalers\include\*.h" "$sdk22Dest\upscalers\include\" -Force
Write-Host "  upscalers/include/ -> $sdk22Dest/upscalers/include/"

Write-Host "`n=== 复制 FSR4 GPU 着色器头文件 ==="

# FSR4 GPU headers (from FSR4-SOURCE-CODE)
$fsr4Gpu = "$SdkRoot\FidelityFX-SDK-FSR4-SOURCE-CODE\Kits\FidelityFX\upscalers\fsr4\include\gpu"
Copy-Item "$fsr4Gpu\fsr1\*.h" "$Dest\fsr4-gpu\gpu\fsr1\" -Force
Copy-Item "$fsr4Gpu\fsr4\*.h" "$Dest\fsr4-gpu\gpu\fsr4\" -Force
Copy-Item "$fsr4Gpu\fsr4\*.hlsli" "$Dest\fsr4-gpu\gpu\fsr4\" -Force
Copy-Item "$fsr4Gpu\spd\*.h" "$Dest\fsr4-gpu\gpu\spd\" -Force
Write-Host "  gpu/fsr4/* -> fsr4-gpu/gpu/fsr4/"
Write-Host "  gpu/fsr1/* -> fsr4-gpu/gpu/fsr1/"
Write-Host "  gpu/spd/* -> fsr4-gpu/gpu/spd/"

Write-Host "`n=== 所有文件复制完成 ==="
