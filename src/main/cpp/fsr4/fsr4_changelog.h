#pragma once

#include "fsr4_version_info.h"

namespace fsr4 {

namespace changelog {

constexpr const char* OPTISCALER_V09_HIGHLIGHTS[] = {
    "FG settings major rewrite - added XeFG (+XeLL), Redstone FSR4-FG",
    "Updated to FFX 2.2 SDK - FSR 4.1 upscaler, FSR-FG 4.0.0 (ML-FG)",
    "Updated to XeSS 3.0 SDK with MFG support (Arc only)",
    "FSR4 Vulkan w/DX12 support enabled",
    "FSR4 INT8 upscaler (4.0.2) for non-RDNA4 GPUs",
    "Switching between FSR3-FG and FSR4-FG while FG active",
    "Fixed model selection on FSR 4.0.3 and FSR 4.1",
    "Added FSR4 Debug options - Debug view, Watermark",
    "Added RCAS and Output Scaling to Vulkan upscalers",
    "Added separate Non-Linear Color Space option for FSR4",
    "XeFG UI Composition option for transparent HUDs",
    "FG Sources and Outputs separation",
    "DLSSG via Streamline inputs support",
    "OptiFG now supports XeFG in addition to FSR3/4-FG",
    "FrameTime input selection from DLSSG/FSR-FG",
    "VRR FPS limit calculator",
    "Process Filter option and DLL blacklisting",
    "Significant compilation speed boost",
    "Linux Proton support with VKD3D FFX 2.2",
};

constexpr const char* FSR4_FEATURES[] = {
    "FSR 4.1 Upscaler - ML-based super resolution",
    "FSR 4.0 ML-FG - Machine Learning Frame Generation (RDNA4 only)",
    "FSR 3.1 FG - Traditional Frame Generation (cross-GPU)",
    "INT8 Model Fallback - For RX 6000/7000 and NVIDIA GPUs",
    "FP8 Native Mode - RDNA4 hardware acceleration",
    "Vulkan w/DX12 Interop - FSR4 on Vulkan games",
    "Linux Proton Support - Via VKD3D and Mesa 25.2+",
};

constexpr const char* XEFG_FEATURES[] = {
    "XeSS 3.0 SDK Integration",
    "XeFG Frame Generation",
    "MFG Support (Multi-Frame Generation, Arc only)",
    "2x/3x/4x Interpolated Frame Count",
    "XeFG UI Composition Option",
    "Borderless Windowed Required",
};

constexpr const char* FG_SOURCES[] = {
    "DLSSG via Streamline (Recommended)",
    "FSR 3.1/3.0 FG",
    "OptiFG/Upscaler",
};

constexpr const char* FG_OUTPUTS[] = {
    "FSR 3.1 FG",
    "FSR 4.0 FG (RDNA4)",
    "XeFG",
};

constexpr size_t OPTISCALER_V09_HIGHLIGHTS_COUNT = sizeof(OPTISCALER_V09_HIGHLIGHTS) / sizeof(OPTISCALER_V09_HIGHLIGHTS[0]);
constexpr size_t FSR4_FEATURES_COUNT = sizeof(FSR4_FEATURES) / sizeof(FSR4_FEATURES[0]);
constexpr size_t XEFG_FEATURES_COUNT = sizeof(XEFG_FEATURES) / sizeof(XEFG_FEATURES[0]);
constexpr size_t FG_SOURCES_COUNT = sizeof(FG_SOURCES) / sizeof(FG_SOURCES[0]);
constexpr size_t FG_OUTPUTS_COUNT = sizeof(FG_OUTPUTS) / sizeof(FG_OUTPUTS[0]);

}

}
