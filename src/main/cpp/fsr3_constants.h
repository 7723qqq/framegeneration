#pragma once

// Undef Windows SDK 'constants' macro before defining namespace
// Windows SDK headers define this macro which would cause syntax errors
#ifdef constants
#undef constants
#endif

#include <cstdint>
#include <cstddef>

// FSR3Result is defined in fsr3_native_interface.h
// Do not redefine it here!

namespace fsr3 {
namespace constants {

constexpr const char* MOD_ID = "framegeneration";
constexpr const char* MOD_NAME = "Frame Generation";
constexpr const char* MOD_VERSION = "1.2.1";
constexpr const char* MOD_BUILD_DATE = "2026-09-03";
#ifdef FIDELITYFX_SDK_VERSION_STRING
constexpr const char* FIDELITYFX_SDK_VERSION = FIDELITYFX_SDK_VERSION_STRING;
#endif

constexpr uint32_t DEFAULT_RENDER_WIDTH = 1920;
constexpr uint32_t DEFAULT_RENDER_HEIGHT = 1080;
constexpr uint32_t DEFAULT_DISPLAY_WIDTH = 1920;
constexpr uint32_t DEFAULT_DISPLAY_HEIGHT = 1080;

constexpr uint32_t RESOLUTION_720P_WIDTH = 1280;
constexpr uint32_t RESOLUTION_720P_HEIGHT = 720;
constexpr uint32_t RESOLUTION_1080P_WIDTH = 1920;
constexpr uint32_t RESOLUTION_1080P_HEIGHT = 1080;
constexpr uint32_t RESOLUTION_4K_WIDTH = 3840;
constexpr uint32_t RESOLUTION_4K_HEIGHT = 2160;

constexpr uint32_t MIN_RENDER_WIDTH = 320;
constexpr uint32_t MIN_RENDER_HEIGHT = 180;
constexpr uint32_t MAX_RENDER_WIDTH = 7680;
constexpr uint32_t MAX_RENDER_HEIGHT = 4320;

constexpr float DEFAULT_NEAR_PLANE = 0.1f;
constexpr float DEFAULT_FAR_PLANE = 1000.0f;
constexpr float DEFAULT_FOV = 60.0f;
constexpr float DEFAULT_FOV_RAD = 3.14159265f / 3.0f;
constexpr float DEFAULT_ASPECT_RATIO = 16.0f / 9.0f;
constexpr float DEFAULT_VIEW_SPACE_TO_METERS = 1.0f;

constexpr float SCALE_NATIVE = 1.0f;
constexpr float SCALE_ULTRA_QUALITY = 0.77f;
constexpr float SCALE_QUALITY = 0.67f;
constexpr float SCALE_BALANCED = 0.59f;
constexpr float SCALE_PERFORMANCE = 0.50f;
constexpr float SCALE_ULTRA_PERFORMANCE = 0.33f;

constexpr float DEFAULT_SHARPNESS = 0.8f;
constexpr float MIN_SHARPNESS = 0.0f;
constexpr float MAX_SHARPNESS = 1.0f;

constexpr float MS_PER_SECOND = 1000.0f;
constexpr float DEFAULT_FPS = 60.0f;
constexpr float DEFAULT_DELTA_TIME = 16.67f;
constexpr float FRAME_TIME_60FPS = 16.67f;
constexpr float FRAME_TIME_30FPS = 33.33f;
constexpr float FRAME_TIME_120FPS = 8.33f;

constexpr float FPS_EXCELLENT = 60.0f;
constexpr float FPS_GOOD = 30.0f;
constexpr float FPS_ACCEPTABLE = 20.0f;
constexpr float FPS_POOR = 15.0f;

constexpr float SCENE_CHANGE_THRESHOLD = 0.75f;
constexpr uint32_t SCENE_CHANGE_FRAME_THRESHOLD = 3;
constexpr uint32_t HISTOGRAM_BINS = 64;
constexpr float HISTOGRAM_SIMILARITY_THRESHOLD = 0.70f;
constexpr float DIMENSION_CHANGE_THRESHOLD = 1.5f;

constexpr uint64_t CACHE_VALID_MS = 1000ULL;
constexpr uint32_t MAX_HISTORY_FRAMES = 4;
constexpr uint32_t MAX_FRAME_HISTORY = 120;

constexpr float DEPTH_PRECISION_THRESHOLD = 0.001f;
constexpr float DEPTH_BIAS_SMALL = 0.01f;
constexpr float DEPTH_BIAS_MEDIUM = 0.1f;
constexpr float DEPTH_BIAS_LARGE = 1.0f;

constexpr size_t MIN_VALID_LIBRARY_SIZE = 1024;
constexpr size_t MIN_MAIN_LIBRARY_SIZE = 10ULL * 1024ULL * 1024ULL;

constexpr const char* NATIVE_LIBRARY_WINDOWS = "fsr_native.dll";
constexpr const char* NATIVE_LIBRARY_LINUX = "libfsr3_vulkanmod.so";
constexpr const char* NATIVE_LIBRARY_MACOS = "libfsr3_vulkanmod.dylib";

constexpr const char* AMD_FIDELITYFX_LOADER_DLL = "amd_fidelityfx_loader_dx12.dll";
constexpr const char* AMD_FIDELITYFX_UPSCALER_DLL = "amd_fidelityfx_upscaler_dx12.dll";
constexpr const char* AMD_FIDELITYFX_FRAMEGEN_DLL = "amd_fidelityfx_framegeneration_dx12.dll";
constexpr const char* AMD_FIDELITYFX_DENOISER_DLL = "amd_fidelityfx_denoiser_dx12.dll";
constexpr const char* AMD_FIDELITYFX_RADIANCE_DLL = "amd_fidelityfx_radiancecache_dx12.dll";
constexpr const char* AMD_FIDELITYFX_VK_DLL = "amd_fidelityfx_vk.dll";
constexpr const char* FSR_NATIVE_DLL = "fsr_native.dll";

constexpr const char* NVIDIA_DLSS_DLL = "nvngx_dlss.dll";

constexpr uint32_t FSR3_JITTER_FLAG_SUBPIXEL = 0x00000001;
constexpr uint32_t FSR3_JITTER_FLAG_INVERTED_DEPTH = 0x00000002;
constexpr uint32_t FSR3_JITTER_FLAG_INFINITE_FAR_PLANE = 0x00000004;
constexpr uint32_t FSR3_JITTER_FLAG_JITTERED_PROJECTION = 0x00000008;
constexpr uint32_t FSR3_JITTER_FLAG_AMD_GPU = 0x00000010;
constexpr uint32_t FSR3_JITTER_FLAG_NVIDIA_GPU = 0x00000020;
constexpr uint32_t FSR3_JITTER_FLAG_INTEL_GPU = 0x00000040;
constexpr uint32_t FSR3_JITTER_FLAG_MOTION_VECTORS_VALID = 0x00000080;

/**
 * GPU Performance API Configuration
 * 
 * These constants define the DLL names for AMD's GPUPerfAPI library, which provides
 * access to hardware performance counters on AMD GPUs.
 * 
 * Supported GPUs:
 *   - AMD Radeon RX 5000 series and newer (RDNA architecture)
 *   - Requires GPUPerfAPIVK-x64.dll (Vulkan) or GPUPerfAPIDX12-x64.dll (DirectX 12)
 * 
 * Integration:
 *   - Java layer: com.framegeneration.fsr3.performance.FrameMetrics
 *   - Native layer: gpuperfapi_manager.h/cpp
 * 
 * @see https://gpuopen.com/gpuperfapi/
 */
constexpr const char* GPUPERFAPI_VK_DLL = "GPUPerfAPIVK-x64.dll";
constexpr const char* GPUPERFAPI_DX12_DLL = "GPUPerfAPIDX12-x64.dll";
constexpr const char* GPUPERFAPI_DLL = "GPUPerfAPI-x64.dll";

constexpr const char* SYSTEM32_DIR = "System32";
constexpr const char* SYSWOW64_DIR = "SysWOW64";

constexpr uint32_t MAX_CONSECUTIVE_FAILURES = 3;
constexpr uint64_t FAILURE_COOLDOWN_MS = 5000ULL;
constexpr uint64_t SEMAPHORE_TIMEOUT_MS = 100ULL;
constexpr uint64_t SEMAPHORE_WAIT_TIMEOUT_MS = 5000ULL;

constexpr uint32_t MAX_TEXTURE_UNITS = 32;
constexpr uint32_t MAX_FRAMES_IN_FLIGHT = 3;
constexpr uint32_t JITTER_SAMPLE_COUNT = 16;
constexpr uint32_t RESOLUTION_ALIGNMENT = 2;

constexpr float FSR2_REFERENCE_DIAGONAL_1080P = 2202.907f;
constexpr float FSR2_MIN_ACCUMULATION = 0.1f;
constexpr float FSR2_MAX_ACCUMULATION = 0.5f;
constexpr float FSR2_DEPTH_POWER_MIN = 1.0f;

constexpr size_t FSR4_MODEL_SIZE = 16772 * 4;

constexpr float DEFAULT_INTERPOLATION_FACTOR = 0.5f;
constexpr float MIN_INTERPOLATION_FACTOR = 0.0f;
constexpr float MAX_INTERPOLATION_FACTOR = 1.0f;

constexpr float NDC_TO_PIXEL_SCALE = 0.5f;
constexpr float NDC_MIN = -1.0f;
constexpr float NDC_MAX = 1.0f;

constexpr float IDENTITY_MATRIX_DIAGONAL = 1.0f;
constexpr float IDENTITY_MATRIX_OFF_DIAGONAL = 0.0f;

constexpr float LEAKY_RELU_ALPHA = 0.01f;
constexpr float WEIGHT_SCALE_DEFAULT = 1.0f;
constexpr float WEIGHT_SCALE_SMALL = 0.1f;

constexpr float UI_TRANSPARENCY_DEFAULT = 0.1f;
constexpr float UI_OPACITY_FULL = 1.0f;
constexpr float UI_OPACITY_NONE = 0.0f;

constexpr uint32_t PERFORMANCE_SAMPLE_COUNT = 60;
constexpr float PERFORMANCE_UPDATE_INTERVAL = 0.5f;

constexpr const char* FSR_VERSION_1_STRING = "fsr1";
constexpr const char* FSR_VERSION_2_STRING = "fsr2";
constexpr const char* FSR_VERSION_3_STRING = "fsr3";
constexpr const char* FSR_VERSION_4_STRING = "fsr4";

inline uint32_t calculateRenderWidth(uint32_t displayWidth, float scale) {
    return static_cast<uint32_t>(displayWidth * scale);
}

inline uint32_t calculateRenderHeight(uint32_t displayHeight, float scale) {
    return static_cast<uint32_t>(displayHeight * scale);
}

inline size_t calculatePixelCount(uint32_t width, uint32_t height, uint32_t channels = 4) {
    return static_cast<size_t>(width) * height * channels;
}

inline float calculateFrameTime(float fps) {
    return MS_PER_SECOND / fps;
}

inline float calculateFps(float frameTimeMs) {
    return MS_PER_SECOND / frameTimeMs;
}

}
}
