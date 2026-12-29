#ifndef NO_JNI
#include <jni.h>
#endif
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <mutex>
#include <atomic>
#include <vector>
#include <string>

#ifdef _WIN32


#include <windows.h>
#endif

#include "fsr3_globals.h"
#include "fsr3_constants.h"
#include "include/FidelityFX/ffx_api.h"
#include "include/FidelityFX/ffx_api_loader.h"
#include "include/FidelityFX/ffx_upscale.h"

#define LOG_TAG "FSR4Official"
#include "fsr_logger.h"

namespace FSR4Official {

static std::atomic<bool> g_initialized{false};
static std::atomic<bool> g_contextCreated{false};
static std::atomic<bool> g_fp8Supported{false};
static std::atomic<bool> g_dllLoaded{false};

static ffxContext g_fsr4Context = nullptr;
static ffxFunctions_t g_ffxFunctions = {};
static HMODULE g_ffxModule = nullptr;

static uint32_t g_fsr4RenderWidth = fsr3::constants::DEFAULT_RENDER_WIDTH;
static uint32_t g_fsr4RenderHeight = fsr3::constants::DEFAULT_RENDER_HEIGHT;
static uint32_t g_fsr4DisplayWidth = fsr3::constants::RESOLUTION_4K_WIDTH;
static uint32_t g_fsr4DisplayHeight = fsr3::constants::RESOLUTION_4K_HEIGHT;

static uint64_t g_fsr4FrameIndex = 0;
static float g_fsr4JitterX = 0.0f;
static float g_fsr4JitterY = 0.0f;

static ffxApiUpscaleQualityMode_t g_fsr4QualityMode = FFX_UPSCALE_QUALITY_MODE_QUALITY;

static float g_fsr4CameraNear = fsr3::constants::DEFAULT_NEAR_PLANE;
static float g_fsr4CameraFar = fsr3::constants::DEFAULT_FAR_PLANE;
static float g_fsr4CameraFov = fsr3::constants::DEFAULT_FOV;
static bool g_fsr4DepthInverted = true;
static bool g_fsr4DepthInfinite = true;

static float g_fsr4Sharpness = 0.5f;

struct GPUInfo {
    uint32_t vendorId;
    uint32_t deviceIdMin;
    uint32_t deviceIdMax;
    const char* name;
    bool supportsFP8;
};

static const GPUInfo SUPPORTED_FP8_GPUS[] = {
    {0x10DE, 0x2684, 0x2684, "RTX 4090", true},
    {0x10DE, 0x2704, 0x2704, "RTX 4080", true},
    {0x10DE, 0x2782, 0x2782, "RTX 4070 Ti", true},
    {0x10DE, 0x2786, 0x2786, "RTX 4070", true},
    {0x10DE, 0x2783, 0x2783, "RTX 4060 Ti", true},
    {0x10DE, 0x2788, 0x2788, "RTX 4060", true},
    {0x10DE, 0x26B1, 0x26B1, "RTX 4050", true},
    {0x10DE, 0x2900, 0x29FF, "RTX 5000 Series", true},
    {0x1002, 0x7550, 0x757F, "RX 9000 Series", true},
};
static const size_t SUPPORTED_FP8_GPU_COUNT = sizeof(SUPPORTED_FP8_GPUS) / sizeof(SUPPORTED_FP8_GPUS[0]);

static const char* FfxErrorToString(ffxReturnCode_t error) {
    switch (error) {
        case FFX_API_RETURN_OK: return "FFX_API_RETURN_OK";
        case FFX_API_RETURN_ERROR: return "FFX_API_RETURN_ERROR";
        case FFX_API_RETURN_ERROR_UNKNOWN_DESCTYPE: return "FFX_API_RETURN_ERROR_UNKNOWN_DESCTYPE";
        case FFX_API_RETURN_ERROR_RUNTIME_ERROR: return "FFX_API_RETURN_ERROR_RUNTIME_ERROR";
        case FFX_API_RETURN_NO_PROVIDER: return "FFX_API_RETURN_NO_PROVIDER";
        case FFX_API_RETURN_ERROR_MEMORY: return "FFX_API_RETURN_ERROR_MEMORY";
        case FFX_API_RETURN_ERROR_PARAMETER: return "FFX_API_RETURN_ERROR_PARAMETER";
        case FFX_API_RETURN_PROVIDER_NO_SUPPORT_NEW_DESCTYPE: return "FFX_API_RETURN_PROVIDER_NO_SUPPORT_NEW_DESCTYPE";
        default: return "UNKNOWN_ERROR";
    }
}

static bool CheckFP8HardwareSupport() {
    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    VkPhysicalDeviceProperties props;
    if (deviceManager.getPhysicalDevice() == VK_NULL_HANDLE) {
        LOGW("Vulkan physical device not set, cannot check FP8 support");
        return false;
    }

    vkGetPhysicalDeviceProperties(deviceManager.getPhysicalDevice(), &props);

    LOGI("GPU: %s", props.deviceName);
    LOG_INFO("Vendor ID: 0x%04X, Device ID: 0x%04X", props.vendorID, props.deviceID);

    for (size_t i = 0; i < SUPPORTED_FP8_GPU_COUNT; i++) {
        const GPUInfo& gpu = SUPPORTED_FP8_GPUS[i];
        if (props.vendorID == gpu.vendorId &&
            props.deviceID >= gpu.deviceIdMin &&
            props.deviceID <= gpu.deviceIdMax) {
            LOG_INFO("GPU %s supports FP8 (AI acceleration)", gpu.name);
            return true;
        }
    }

    if (props.vendorID == 0x10DE) {
        uint32_t extensionCount = 0;
        VkResult result = vkEnumerateDeviceExtensionProperties(deviceManager.getPhysicalDevice(), nullptr, &extensionCount, nullptr);
        if (result == VK_SUCCESS && extensionCount > 0) {
            std::vector<VkExtensionProperties> extensions(extensionCount);
            vkEnumerateDeviceExtensionProperties(deviceManager.getPhysicalDevice(), nullptr, &extensionCount, extensions.data());

            for (const auto& ext : extensions) {
                if (strcmp(ext.extensionName, "VK_NV_tensor_access") == 0 ||
                    strcmp(ext.extensionName, "VK_KHR_cooperative_matrix") == 0 ||
                    strcmp(ext.extensionName, "VK_NV_shader_sm_builtins") == 0) {
                    LOG_INFO("NVIDIA GPU has AI acceleration extensions");
                    if (props.deviceID >= 0x2680) {
                        LOG_INFO("Ada architecture or newer detected, FP8 supported");
                        return true;
                    }
                }
            }
        }
    }

    if (props.vendorID == 0x1002 && props.deviceID >= 0x7550 && props.deviceID <= 0x75FF) {
        LOG_INFO("AMD RDNA 4 GPU detected, FP8 supported");
        return true;
    }

    LOG_WARN("GPU does not support FP8, FSR 4.0 will fall back to FSR 3.0");
    return false;
}

static bool LoadFSR4DLL() {
    if (g_dllLoaded.load()) {
        return true;
    }

    LOG_INFO("Loading AMD FSR4 DLL...");

    const char* dllPaths[] = {
        fsr3::constants::AMD_FIDELITYFX_LOADER_DLL,
        fsr3::constants::AMD_FIDELITYFX_UPSCALER_DLL,
        "native/windows/x64/amd_fidelityfx_loader_dx12.dll",
        "native/windows/x64/amd_fidelityfx_upscaler_dx12.dll",
        nullptr
    };

    for (int i = 0; dllPaths[i] != nullptr; i++) {
        g_ffxModule = LoadLibraryA(dllPaths[i]);
        if (g_ffxModule != nullptr) {
            LOG_INFO("Loaded FSR4 DLL: %s", dllPaths[i]);
            break;
        }
    }

    if (g_ffxModule == nullptr) {
        char currentPath[MAX_PATH];
        GetCurrentDirectoryA(MAX_PATH, currentPath);
        char fullPath[MAX_PATH];

        snprintf(fullPath, MAX_PATH, "%s\\%s", currentPath, fsr3::constants::AMD_FIDELITYFX_LOADER_DLL);
        g_ffxModule = LoadLibraryA(fullPath);

        if (g_ffxModule == nullptr) {
            snprintf(fullPath, MAX_PATH, "%s\\%s", currentPath, fsr3::constants::AMD_FIDELITYFX_UPSCALER_DLL);
            g_ffxModule = LoadLibraryA(fullPath);
        }
    }

    if (g_ffxModule == nullptr) {
        LOGE("Failed to load AMD FSR4 DLL (error: %d)", GetLastError());
        return false;
    }

    ffxLoadFunctions(&g_ffxFunctions, ffxGetDefaultLibraryPath());

    if (g_ffxFunctions.createContext == nullptr ||
        g_ffxFunctions.destroyContext == nullptr ||
        g_ffxFunctions.dispatch == nullptr ||
        g_ffxFunctions.query == nullptr) {
        LOG_ERROR("Failed to get FSR4 function pointers");
        FreeLibrary(g_ffxModule);
        g_ffxModule = nullptr;
        return false;
    }

    LOG_INFO("FSR4 function pointers loaded successfully");
    g_dllLoaded.store(true);
    return true;
}

void UnloadFSR4DLL() {
    if (g_ffxModule != nullptr) {
        FreeLibrary(g_ffxModule);
        g_ffxModule = nullptr;
    }
    memset(&g_ffxFunctions, 0, sizeof(g_ffxFunctions));
    g_dllLoaded.store(false);
}

static float HaltonSequence(int index, int base) {
    float f = 1.0f;
    float r = 0.0f;
    int i = index;
    while (i > 0) {
        f = f / static_cast<float>(base);
        r = r + f * static_cast<float>(i % base);
        i = i / base;
    }
    return r;
}

static void CalculateJitterOffset(uint32_t frameIndex, float& jitterX, float& jitterY) {
    jitterX = (HaltonSequence(frameIndex + 1, 2) - 0.5f) * 2.0f;
    jitterY = (HaltonSequence(frameIndex + 1, 3) - 0.5f) * 2.0f;
}

bool Initialize(void* vkInstance, void* vkPhysicalDevice, void* vkDevice,
                PFN_vkGetDeviceProcAddr vkGetDeviceProcAddr,
                uint32_t renderWidth, uint32_t renderHeight,
                uint32_t displayWidth, uint32_t displayHeight) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (g_initialized.load()) {
        LOG_WARN("FSR4 already initialized");
        return true;
    }

    LOG_INFO("========================================");
    LOG_INFO("Initializing FSR4 Official API (SDK 2.1.1)");
    LOG_INFO("========================================");
    LOG_INFO("Render resolution: %ux%u", renderWidth, renderHeight);
    LOG_INFO("Display resolution: %ux%u", displayWidth, displayHeight);

    SetRenderWidth(renderWidth);
    SetRenderHeight(renderHeight);
    SetDisplayWidth(displayWidth);
    SetDisplayHeight(displayHeight);

    g_fp8Supported.store(CheckFP8HardwareSupport());

    if (!g_fp8Supported.load()) {
        LOG_WARN("FP8 not supported, FSR4 requires RTX 4000+ or RX 9000+");
        LOG_WARN("Falling back to FSR3 mode");
        return false;
    }

    if (!LoadFSR4DLL()) {
        LOG_ERROR("Failed to load FSR4 DLL");
        return false;
    }

    ffxCreateContextDescUpscale_t desc = {};
    desc.header.type = FFX_API_DESCRIPTOR_TYPE_CONFIGURATION;
    desc.header.size = sizeof(desc);
    desc.device = nullptr;
    desc.contextType = FFX_CONTEXT_TYPE_UPSCALE;

    ffxReturnCode_t result = g_ffxFunctions.createContext(&g_fsr4Context, &desc);

    if (result != FFX_API_RETURN_OK) {
        LOG_ERROR("Failed to create FSR4 context: %s (%d)", FfxErrorToString(result), result);
        UnloadFSR4DLL();
        return false;
    }

    g_contextCreated.store(true);
    g_initialized.store(true);

    LOG_INFO("FSR4 Official API initialized successfully");
    LOG_INFO("  FP8 Support: Yes");
    LOG_INFO("  AI Model: Embedded in DLL");
    LOG_INFO("  Version: 4.0.3");

    return true;
}

void Destroy() {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (!g_initialized.load()) {
        return;
    }

    LOG_INFO("Destroying FSR4 context...");

    if (g_contextCreated.load() && g_fsr4Context != nullptr) {
        g_ffxFunctions.destroyContext(g_fsr4Context);
        g_fsr4Context = nullptr;
        g_contextCreated.store(false);
    }

    UnloadFSR4DLL();

    g_initialized.store(false);
    g_fp8Supported.store(false);

    LOG_INFO("FSR4 context destroyed");
}

bool IsInitialized() {
    return g_initialized.load();
}

bool IsFP8Supported() {
    return g_fp8Supported.load();
}

bool IsAvailable() {
    return g_initialized.load() && g_fp8Supported.load();
}

void SetQualityMode(int qualityMode) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    switch (qualityMode) {
        case 0:
            g_fsr4QualityMode = FFX_UPSCALE_QUALITY_MODE_QUALITY;
            LOG_INFO("Quality mode set to: Quality (1.5x)");
            break;
        case 1:
            g_fsr4QualityMode = FFX_UPSCALE_QUALITY_MODE_BALANCED;
            LOG_INFO("Quality mode set to: Balanced (1.7x)");
            break;
        case 2:
            g_fsr4QualityMode = FFX_UPSCALE_QUALITY_MODE_PERFORMANCE;
            LOG_INFO("Quality mode set to: Performance (2.0x)");
            break;
        case 3:
            g_fsr4QualityMode = FFX_UPSCALE_QUALITY_MODE_ULTRA_PERFORMANCE;
            LOG_INFO("Quality mode set to: Ultra Performance (3.0x)");
            break;
        case 4:
            g_fsr4QualityMode = FFX_UPSCALE_QUALITY_MODE_NATIVEAA;
            LOG_INFO("Quality mode set to: Native AA (1.0x)");
            break;
        default:
            g_fsr4QualityMode = FFX_UPSCALE_QUALITY_MODE_QUALITY;
            LOG_INFO("Quality mode set to: Quality (default)");
            break;
    }
}

int GetQualityMode() {
    return static_cast<int>(g_fsr4QualityMode);
}

float GetUpscaleRatio() {
    switch (g_fsr4QualityMode) {
        case FFX_UPSCALE_QUALITY_MODE_QUALITY:
            return 1.5f;
        case FFX_UPSCALE_QUALITY_MODE_BALANCED:
            return 1.7f;
        case FFX_UPSCALE_QUALITY_MODE_PERFORMANCE:
            return 2.0f;
        case FFX_UPSCALE_QUALITY_MODE_ULTRA_PERFORMANCE:
            return 3.0f;
        case FFX_UPSCALE_QUALITY_MODE_NATIVEAA:
            return 1.0f;
        default:
            return 1.0f;
    }
}

void GetRenderResolution(uint32_t& width, uint32_t& height) {
    float ratio = GetUpscaleRatio();
    width = static_cast<uint32_t>(GetDisplayWidth() / ratio);
    height = static_cast<uint32_t>(GetDisplayHeight() / ratio);
}

void GetDisplayResolution(uint32_t& width, uint32_t& height) {
    width = GetDisplayWidth();
    height = GetDisplayHeight();
}

void SetCameraParams(float nearPlane, float farPlane, float fov) {
    g_cameraNear = nearPlane;
    g_cameraFar = farPlane;
    g_fsr4CameraFov = fov;
}

void SetDepthInverted(bool inverted) {
    g_fsr4DepthInverted = inverted;
}

void SetDepthInfinite(bool infinite) {
    g_depthInfinite = infinite;
}

void SetSharpness(float sharpness) {
    g_fsr4Sharpness = std::max(0.0f, std::min(1.0f, sharpness));
}

float GetSharpness() {
    return g_fsr4Sharpness;
}

void GetJitterOffset(float& jitterX, float& jitterY) {
    CalculateJitterOffset(GetFrameIndex(), jitterX, jitterY);
    g_fsr4JitterX = jitterX;
    g_fsr4JitterY = jitterY;
}

void* GetContext() {
    return g_fsr4Context;
}

const char* GetSDKVersion() {
    return "AMD FSR4 SDK 2.1.1 (Official API)";
}

bool DispatchUpscale(void* commandList,
                     void* colorResource,
                     void* depthResource,
                     void* motionVectorResource,
                     void* outputResource,
                     float jitterX, float jitterY,
                     uint32_t renderWidth, uint32_t renderHeight,
                     uint32_t outputWidth, uint32_t outputHeight,
                     float frameTimeDelta,
                     bool resetHistory) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (!g_initialized.load() || g_fsr4Context == nullptr) {
        LOG_ERROR("FSR4 not initialized");
        return false;
    }

    if (!g_fp8Supported.load()) {
        LOG_ERROR("FP8 not supported, cannot dispatch FSR4");
        return false;
    }

    ffxDispatchDescUpscale_t dispatchDesc = {};
    dispatchDesc.header.type = FFX_API_DESCRIPTOR_TYPE_DISPATCH;
    dispatchDesc.header.version = 0;
    dispatchDesc.header.size = sizeof(dispatchDesc);

    if (colorResource != nullptr) {
        dispatchDesc.color.resource = colorResource;
    }

    if (depthResource != nullptr) {
        dispatchDesc.depth.resource = depthResource;
    }

    if (motionVectorResource != nullptr) {
        dispatchDesc.motionVectors.resource = motionVectorResource;
    }

    if (outputResource != nullptr) {
        dispatchDesc.output.resource = outputResource;
    }

    dispatchDesc.jitterX = jitterX;
    dispatchDesc.jitterY = jitterY;

    dispatchDesc.motionVectorScaleX = static_cast<float>(renderWidth);
    dispatchDesc.motionVectorScaleY = static_cast<float>(renderHeight);

    dispatchDesc.frameTimeDelta = frameTimeDelta;
    dispatchDesc.reset = resetHistory;

    dispatchDesc.cameraNear = g_fsr4CameraNear;
    dispatchDesc.cameraFar = g_fsr4CameraFar;
    dispatchDesc.cameraFov = g_fsr4CameraFov * 3.14159265f / 180.0f;

    dispatchDesc.depthInverted = g_fsr4DepthInverted;
    dispatchDesc.frameIndex = g_fsr4FrameIndex;

    ffxReturnCode_t result = g_ffxFunctions.dispatch(g_fsr4Context, &dispatchDesc);

    if (result != FFX_API_RETURN_OK) {
        LOG_ERROR("FSR4 dispatch failed: %s (%d)", FfxErrorToString(result), result);
        return false;
    }

    g_fsr4FrameIndex++;

    return true;
}

bool GetJitterPhaseCount(uint32_t renderWidth, uint32_t displayWidth, int32_t* phaseCount) {
    if (g_ffxFunctions.query == nullptr || phaseCount == nullptr) {
        return false;
    }

    ffxQueryDescUpscale_t queryDesc = {};
    queryDesc.header.type = FFX_API_DESCRIPTOR_TYPE_CONFIGURATION;
    queryDesc.header.version = 0;
    queryDesc.header.size = sizeof(queryDesc);
    queryDesc.queryId = FFX_API_QUERY_ID_UPSCALE_GET_JITTER_OFFSET;
    queryDesc.pOutData = phaseCount;
    queryDesc.outDataSize = sizeof(int32_t);

    ffxReturnCode_t result = g_ffxFunctions.query(g_fsr4Context, &queryDesc);
    return result == FFX_API_RETURN_OK;
}

bool GetUpscaleRatioFromQualityMode(uint32_t qualityMode, float* upscaleRatio) {
    if (upscaleRatio == nullptr) {
        LOG_ERROR("GetUpscaleRatioFromQualityMode: upscaleRatio pointer is null");
        return false;
    }

    if (qualityMode > FFX_UPSCALE_QUALITY_MODE_ULTRA_PERFORMANCE) {
        LOG_WARN("GetUpscaleRatioFromQualityMode: invalid quality mode %u, using default", qualityMode);
        *upscaleRatio = 1.5f;
        return true;
    }

    static constexpr float UPSCALE_RATIOS[] = {
        1.0f,
        1.5f,
        1.7f,
        2.0f,
        3.0f
    };

    *upscaleRatio = UPSCALE_RATIOS[qualityMode];

    return true;
}

bool GetRenderResolutionFromQualityMode(uint32_t displayWidth, uint32_t displayHeight,
                                         uint32_t qualityMode,
                                         uint32_t* renderWidth, uint32_t* renderHeight) {
    if (renderWidth == nullptr || renderHeight == nullptr) {
        LOG_ERROR("GetRenderResolutionFromQualityMode: output pointer is null");
        return false;
    }

    if (displayWidth == 0 || displayHeight == 0) {
        LOG_ERROR("GetRenderResolutionFromQualityMode: invalid display resolution %ux%u", 
                  displayWidth, displayHeight);
        return false;
    }

    static constexpr float RENDER_SCALE_FACTORS[] = {
        1.0f,
        0.67f,
        0.59f,
        0.50f,
        0.33f
    };

    float scaleFactor;
    if (qualityMode <= FFX_UPSCALE_QUALITY_MODE_ULTRA_PERFORMANCE) {
        scaleFactor = RENDER_SCALE_FACTORS[qualityMode];
    } else {
        LOG_WARN("GetRenderResolutionFromQualityMode: invalid quality mode %u, using Quality", qualityMode);
        scaleFactor = RENDER_SCALE_FACTORS[FFX_UPSCALE_QUALITY_MODE_QUALITY];
    }

    float exactWidth = static_cast<float>(displayWidth) * scaleFactor;
    float exactHeight = static_cast<float>(displayHeight) * scaleFactor;

    uint32_t calculatedWidth = static_cast<uint32_t>(std::round(exactWidth));
    uint32_t calculatedHeight = static_cast<uint32_t>(std::round(exactHeight));

    if (calculatedWidth < fsr3::constants::MIN_RENDER_WIDTH) {
        calculatedWidth = fsr3::constants::MIN_RENDER_WIDTH;
        LOG_WARN("GetRenderResolutionFromQualityMode: clamped width to minimum %u", calculatedWidth);
    }
    if (calculatedHeight < fsr3::constants::MIN_RENDER_HEIGHT) {
        calculatedHeight = fsr3::constants::MIN_RENDER_HEIGHT;
        LOG_WARN("GetRenderResolutionFromQualityMode: clamped height to minimum %u", calculatedHeight);
    }

    if (calculatedWidth > displayWidth) {
        calculatedWidth = displayWidth;
        LOG_WARN("GetRenderResolutionFromQualityMode: clamped width to display width %u", calculatedWidth);
    }
    if (calculatedHeight > displayHeight) {
        calculatedHeight = displayHeight;
        LOG_WARN("GetRenderResolutionFromQualityMode: clamped height to display height %u", calculatedHeight);
    }

    if ((calculatedWidth & 1) != 0) {
        calculatedWidth &= ~1u;
    }
    if ((calculatedHeight & 1) != 0) {
        calculatedHeight &= ~1u;
    }

    if (calculatedWidth < fsr3::constants::MIN_RENDER_WIDTH) {
        calculatedWidth = fsr3::constants::MIN_RENDER_WIDTH;
    }
    if (calculatedHeight < fsr3::constants::MIN_RENDER_HEIGHT) {
        calculatedHeight = fsr3::constants::MIN_RENDER_HEIGHT;
    }

    *renderWidth = calculatedWidth;
    *renderHeight = calculatedHeight;

    return true;
}

void ResetFrameIndex() {
    g_fsr4FrameIndex = 0;
}

uint32_t GetFrameIndex() {
    return static_cast<uint32_t>(g_fsr4FrameIndex);
}

const char* GetGPUName() {
    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (deviceManager.getPhysicalDevice() == VK_NULL_HANDLE) {
        return "Unknown";
    }

    static thread_local char s_gpuName[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE];
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(deviceManager.getPhysicalDevice(), &props);
    strncpy(s_gpuName, props.deviceName, VK_MAX_PHYSICAL_DEVICE_NAME_SIZE - 1);
    s_gpuName[VK_MAX_PHYSICAL_DEVICE_NAME_SIZE - 1] = '\0';
    return s_gpuName;
}

uint32_t GetGPUVendorID() {
    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (deviceManager.getPhysicalDevice() == VK_NULL_HANDLE) {
        return 0;
    }

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(deviceManager.getPhysicalDevice(), &props);
    return props.vendorID;
}

uint32_t GetGPUDeviceID() {
    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (deviceManager.getPhysicalDevice() == VK_NULL_HANDLE) {
        return 0;
    }

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(deviceManager.getPhysicalDevice(), &props);
    return props.deviceID;
}

}

// REMOVED: 18 PascalCase JNI wrapper functions (InitializeFSR4Official, DestroyFSR4Official,
// IsFSR4Available, IsFP8Supported, SetFSR4QualityMode, GetFSR4QualityMode, GetFSR4UpscaleRatio,
// SetFSR4Sharpness, GetFSR4Sharpness, GetFSR4JitterOffset, GetFSR4SDKVersion, GetFSR4GPUInfo,
// DispatchFSR4Upscale, ResetFSR4FrameIndex, GetFSR4FrameIndex, SetFSR4CameraParams,
// SetFSR4DepthConfig, and the #ifndef NO_JNI guard).
//
// These were dead code: Java's FSR3Native declares native methods using camelCase
// (e.g., "initializeFSR4Official" not "InitializeFSR4Official"). The JVM resolves
// JNI symbols by exact name match, so these PascalCase exports could never be linked.
// Furthermore, Java-side isFSR4Available() and isFP8Supported() are implemented as
// pure-Java methods in FSR3NativeCompat (querying FSRHardwareManager), not as native calls.
//
// The FSR4Official:: C++ class implementation above is retained — it is used by
// fsr_jni_native_stubs.cpp and fsr_jni_fsr4.cpp for FSR4Official::UnloadFSR4DLL().
