#pragma once

#define FIDELITYFX_SDK_VERSION_MAJOR 2
#define FIDELITYFX_SDK_VERSION_MINOR 2
#define FIDELITYFX_SDK_VERSION_PATCH 0
#define FIDELITYFX_SDK_VERSION_STRING "2.2.0"
#define FIDELITYFX_SDK_RELEASE_DATE "2026-03-15"
#define FIDELITYFX_SDK_GITHUB "GPUOpen-LibrariesAndSDKs/FidelityFX-SDK"
#define FIDELITYFX_SDK_RELEASE_URL "https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/releases"

#define OPTISCALER_VERSION_MAJOR 0
#define OPTISCALER_VERSION_MINOR 9
#define OPTISCALER_VERSION_PATCH 0
#define OPTISCALER_VERSION_STRING "0.9.0"
#define OPTISCALER_RELEASE_DATE "2026-04-01"
#define OPTISCALER_GITHUB "optiscaler/OptiScaler"
#define OPTISCALER_RELEASE_URL "https://github.com/optiscaler/OptiScaler/releases/tag/v0.9"
#define OPTISCALER_WIKI_URL "https://github.com/optiscaler/OptiScaler/wiki"

#define XESS_SDK_VERSION_MAJOR 3
#define XESS_SDK_VERSION_MINOR 0
#define XESS_SDK_VERSION_PATCH 0
#define XESS_SDK_VERSION_STRING "3.0.0"

#define FSR4_UPSCALER_VERSION_MAJOR 4
#define FSR4_UPSCALER_VERSION_MINOR 1
#define FSR4_UPSCALER_VERSION_PATCH 0
#define FSR4_UPSCALER_VERSION_STRING "4.1.0"

#define FSR4_FG_VERSION_MAJOR 4
#define FSR4_FG_VERSION_MINOR 0
#define FSR4_FG_VERSION_PATCH 0
#define FSR4_FG_VERSION_STRING "4.0.0"

#define FSR3_FG_VERSION_MAJOR 3
#define FSR3_FG_VERSION_MINOR 1
#define FSR3_FG_VERSION_PATCH 0
#define FSR3_FG_VERSION_STRING "3.1.0"

#define FSR4_INT8_MODEL_VERSION "v07"
#define FSR4_FP8_MODEL_VERSION "v07"

#define FSR4_MODEL_PRESET_NATIVE_AA 0
#define FSR4_MODEL_PRESET_QUALITY 1
#define FSR4_MODEL_PRESET_BALANCED 2
#define FSR4_MODEL_PRESET_PERFORMANCE 3
#define FSR4_MODEL_PRESET_ULTRA_PERFORMANCE 4
#define FSR4_MODEL_PRESET_DRS 5

#define FSR4_MODEL_PRESET_NAMES { "NativeAA", "Quality", "Balanced", "Performance", "UltraPerformance", "DRS" }

#ifndef FRAMEGENERATION_MOD_VERSION
#define FRAMEGENERATION_MOD_VERSION "1.2.1"
#endif
#ifndef FRAMEGENERATION_MOD_BUILD_DATE
#define FRAMEGENERATION_MOD_BUILD_DATE "2026-09-03"
#endif

#define FSR4_FEATURE_FLAGS \
    "FSR 4.1 Upscaler (RDNA4 Native FP8 + INT8 Fallback)\n" \
    "FSR 4.0 ML-FG (RDNA4 Only)\n" \
    "FSR 3.1 FG (Cross-GPU)\n" \
    "XeSS 3.0 / XeFG Support\n" \
    "Vulkan w/DX12 Interop Support\n" \
    "Linux Proton Support (Mesa 25.2+ for FSR4)"

#define FSR4_HARDWARE_REQUIREMENTS \
    "RDNA4 Native: RX 9000 Series (FP8, Driver-Embedded Model)\n" \
    "INT8 Fallback: RX 6000/7000 Series, NVIDIA RTX 20+\n" \
    "FSR 3.1 Fallback: All Vulkan 1.2+ GPUs\n" \
    "Linux: Proton with VKD3D FFX 2.2 Support, Mesa 25.2+ for FSR4-FG"

#define FSR4_LINUX_REQUIREMENTS \
    "Latest Proton with VKD3D FFX 2.2 Support\n" \
    "Mesa 25.2+ for FSR4-FG\n" \
    "Wine Prefix set to Windows 11"
