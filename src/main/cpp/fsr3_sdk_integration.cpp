#include "fsr3_sdk_integration.h"
#include "fsr3_constants.h"
#include "fsr3_globals.h"
#include "fsr3_contracts.h"
#include <iostream>
#include <mutex>
#include <cstring>
#include <vector>

#include <FidelityFX/host/ffx_fsr3.h>
#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include <FidelityFX/host/backends/vk/ffx_vk.h>

namespace framegen {
namespace fsr3 {

// FidelityFX SDK's ffxGetResourceVK takes wchar_t* (non-const) for the name
// parameter. This is a design flaw in the SDK — string literals are const
// by nature. We use this wrapper to safely cast away const for the SDK call
// only, with a clear contract that the SDK must not modify the string.
inline wchar_t* FsrResourceName(const wchar_t* name) {
    // Contract: SDK must not modify the name string — it's used read-only
    return const_cast<wchar_t*>(name);
}

static bool g_sdkInitialized = false;
FfxFsr3Context g_fsr3Context = {};
static FfxInterface g_backendInterface = {};
static std::vector<uint8_t> g_scratchBuffer;
static size_t g_scratchBufferSize = 0;
static VkDeviceContext g_vkDeviceContext = {};
static bool g_frameGenerationConfigured = false;

struct FSR3ContextConfig {
    int renderWidth = ::fsr3::constants::RESOLUTION_720P_WIDTH;
    int renderHeight = ::fsr3::constants::RESOLUTION_720P_HEIGHT;
    int displayWidth = ::fsr3::constants::DEFAULT_DISPLAY_WIDTH;
    int displayHeight = ::fsr3::constants::DEFAULT_DISPLAY_HEIGHT;
    int qualityPreset = 1;
    bool frameGenerationEnabled = true;
    bool depthInverted = true;
    bool depthInfinite = true;
    bool autoExposure = false;
    bool dynamicResolution = false;

    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkInstance instance = VK_NULL_HANDLE;
};

static FSR3ContextConfig g_contextConfig;

static FfxErrorCode SwapChainConfigureFrameGenerationVK(FfxFrameGenerationConfig const* config) {
    if (!config) {
        std::cerr << "[FSR3] [ERROR] SwapChainConfigureFrameGeneration called with null config" << std::endl;
        return FFX_ERROR_INVALID_ARGUMENT;
    }
    g_frameGenerationConfigured = config->frameGenerationEnabled;
    std::cout << "[FSR3] Frame generation configured: " << (config->frameGenerationEnabled ? "enabled" : "disabled") << std::endl;
    return FFX_OK;
}

}
}

extern "C" {

// FidelityFX SDK's ffxGetResourceVK takes wchar_t* (non-const) for the name
// parameter. This wrapper safely casts away const for the SDK call only,
// with a clear contract that the SDK must not modify the string.
inline wchar_t* FsrResourceName(const wchar_t* name) {
    return const_cast<wchar_t*>(name);
}

bool InitializeFSR3SDK(VkDevice device, VkPhysicalDevice physicalDevice, VkInstance instance) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (framegen::fsr3::g_sdkInitialized) {
        std::cout << "[FSR3] FSR3 SDK " << std::endl;
        return true;
    }

    std::cout << "[FSR3] Initializing FSR3 SDK ..." << std::endl;

    if (device == VK_NULL_HANDLE || physicalDevice == VK_NULL_HANDLE) {
        std::cerr << "[FSR3] [ERROR] Invalid Vulkan device" << std::endl;
        return false;
    }

    framegen::fsr3::g_vkDeviceContext.vkDevice = device;
    framegen::fsr3::g_vkDeviceContext.vkPhysicalDevice = physicalDevice;
    framegen::fsr3::g_vkDeviceContext.vkDeviceProcAddr = vkGetDeviceProcAddr;

    FfxDevice ffxDevice = ffxGetDeviceVK(&framegen::fsr3::g_vkDeviceContext);
    if (ffxDevice == nullptr) {
        std::cerr << "[FSR3] [ERROR] ffxGetDeviceVK failed" << std::endl;
        return false;
    }

    static constexpr size_t MAX_FSR_CONTEXTS = 1;
    framegen::fsr3::g_scratchBufferSize = ffxGetScratchMemorySizeVK(physicalDevice, MAX_FSR_CONTEXTS);
    if (framegen::fsr3::g_scratchBufferSize == 0) {
        std::cerr << "[FSR3] [ERROR] Failed to get scratch buffer size" << std::endl;
        return false;
    }

    std::cout << "[FSR3] Scratch buffer: " << framegen::fsr3::g_scratchBufferSize << " bytes" << std::endl;

    framegen::fsr3::g_scratchBuffer.resize(framegen::fsr3::g_scratchBufferSize, 0);
    if (framegen::fsr3::g_scratchBuffer.empty()) {
        std::cerr << "[FSR3] [ERROR] Failed to allocate scratch buffer" << std::endl;
        return false;
    }

    FfxErrorCode errorCode = ffxGetInterfaceVK(
        &framegen::fsr3::g_backendInterface,
        ffxDevice,
        framegen::fsr3::g_scratchBuffer.data(),
        framegen::fsr3::g_scratchBuffer.size(),
        MAX_FSR_CONTEXTS
    );

    if (errorCode != FFX_OK) {
        std::cerr << "[FSR3] [ERROR] ffxGetInterfaceVK failed: " << errorCode << std::endl;
        framegen::fsr3::g_scratchBuffer.clear();
        return false;
    }

    framegen::fsr3::g_backendInterface.fpSwapChainConfigureFrameGeneration =
        framegen::fsr3::SwapChainConfigureFrameGenerationVK;

    framegen::fsr3::g_contextConfig.device = device;
    framegen::fsr3::g_contextConfig.physicalDevice = physicalDevice;
    framegen::fsr3::g_contextConfig.instance = instance;

    framegen::fsr3::g_sdkInitialized = true;
    std::cout << "[FSR3] [OK] FSR3 SDK initialized" << std::endl;

    return true;
}

bool CreateFSR3Context(
    int renderWidth,
    int renderHeight,
    int displayWidth,
    int displayHeight,
    int qualityPreset,
    bool frameGenerationEnabled,
    bool depthInverted,
    bool depthInfinite,
    bool autoExposure,
    bool dynamicResolution,
    VkSurfaceFormatKHR surfaceFormat
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (!framegen::fsr3::g_sdkInitialized) {
        std::cerr << "[FSR3] [ERROR] FSR3 SDK not initialized" << std::endl;
        return false;
    }

    if (framegen::fsr3::g_fsr3Context.data[0] != 0) {
        std::cout << "[FSR3] [WARN] FSR3 context already created" << std::endl;
        return true;
    }

    std::cout << "[FSR3] Creating FSR3 context ..." << std::endl;

    framegen::fsr3::g_contextConfig.renderWidth = renderWidth;
    framegen::fsr3::g_contextConfig.renderHeight = renderHeight;
    framegen::fsr3::g_contextConfig.displayWidth = displayWidth;
    framegen::fsr3::g_contextConfig.displayHeight = displayHeight;
    framegen::fsr3::g_contextConfig.qualityPreset = qualityPreset;
    framegen::fsr3::g_contextConfig.frameGenerationEnabled = frameGenerationEnabled;
    framegen::fsr3::g_contextConfig.depthInverted = depthInverted;
    framegen::fsr3::g_contextConfig.depthInfinite = depthInfinite;
    framegen::fsr3::g_contextConfig.autoExposure = autoExposure;
    framegen::fsr3::g_contextConfig.dynamicResolution = dynamicResolution;

    FfxFsr3ContextDescription contextDesc = {};

    contextDesc.flags = 0;
    if (depthInverted) {
        contextDesc.flags |= FFX_FSR3_ENABLE_DEPTH_INVERTED;
    }
    if (depthInfinite) {
        contextDesc.flags |= FFX_FSR3_ENABLE_DEPTH_INFINITE;
    }
    if (autoExposure) {
        contextDesc.flags |= FFX_FSR3_ENABLE_AUTO_EXPOSURE;
    }
    if (dynamicResolution) {
        contextDesc.flags |= FFX_FSR3_ENABLE_DYNAMIC_RESOLUTION;
    }

    contextDesc.maxRenderSize.width = renderWidth;
    contextDesc.maxRenderSize.height = renderHeight;
    contextDesc.maxUpscaleSize.width = displayWidth;
    contextDesc.maxUpscaleSize.height = displayHeight;
    contextDesc.displaySize.width = displayWidth;
    contextDesc.displaySize.height = displayHeight;

    contextDesc.backendInterfaceSharedResources = framegen::fsr3::g_backendInterface;
    contextDesc.backendInterfaceUpscaling = framegen::fsr3::g_backendInterface;
    contextDesc.backendInterfaceFrameInterpolation = framegen::fsr3::g_backendInterface;

    contextDesc.backBufferFormat = FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
    if (surfaceFormat.format == VK_FORMAT_R16G16B16A16_SFLOAT) {
        contextDesc.backBufferFormat = FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT;
    } else if (surfaceFormat.format == VK_FORMAT_A2B10G10R10_UNORM_PACK32) {
        contextDesc.backBufferFormat = FFX_SURFACE_FORMAT_R10G10B10A2_UNORM;
    }

    FfxErrorCode errorCode = ffxFsr3ContextCreate(&framegen::fsr3::g_fsr3Context, &contextDesc);
    if (errorCode != FFX_OK) {
        std::cerr << "[FSR3] [ERROR] FSR3 context creation failed: " << errorCode << std::endl;
        return false;
    }

    if (frameGenerationEnabled) {
        FfxFrameGenerationConfig fgConfig = {};
        fgConfig.frameGenerationEnabled = true;
        fgConfig.allowAsyncWorkloads = false;
        fgConfig.flags = 0;
        fgConfig.presentCallback = nullptr;
        fgConfig.frameGenerationCallback = nullptr;

        FfxErrorCode fgResult = ffxFsr3ConfigureFrameGeneration(&framegen::fsr3::g_fsr3Context, &fgConfig);
        if (fgResult != FFX_OK) {
            std::cerr << "[FSR3] [WARN] Frame generation configuration failed: " << fgResult << std::endl;
        } else {
            std::cout << "[FSR3] [OK] Frame generation configured" << std::endl;
        }
    }

    std::cout << "[FSR3] [OK] FSR3 context created" << std::endl;
    std::cout << "[FSR3]   Render: " << renderWidth << "x" << renderHeight << std::endl;
    std::cout << "[FSR3]   Display: " << displayWidth << "x" << displayHeight << std::endl;
    std::cout << "[FSR3]   Quality: " << qualityPreset << std::endl;
    std::cout << "[FSR3]   FrameGen: " << (frameGenerationEnabled ? "enabled" : "disabled") << std::endl;
    std::cout << "[FSR3]   DepthInverted: " << (depthInverted ? "yes" : "no") << std::endl;
    std::cout << "[FSR3]   AutoExposure: " << (autoExposure ? "enabled" : "disabled") << std::endl;

    return true;
}

bool DispatchFSR3Frame(
    void* commandList,
    void* color,
    void* depth,
    void* motionVectors,
    void* upscaleOutput,
    float frameTimeDelta,
    uint64_t frameIndex,
    float jitterX,
    float jitterY,
    float cameraNear,
    float cameraFar,
    float cameraFovY,
    float viewSpaceToMetersFactor,
    bool reset
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (framegen::fsr3::g_fsr3Context.data[0] == 0) {
        std::cerr << "[FSR3] [ERROR] FSR3 context not created" << std::endl;
        return false;
    }

    FfxFsr3DispatchUpscaleDescription dispatchDesc = {};

    dispatchDesc.commandList = ffxGetCommandListVK(reinterpret_cast<VkCommandBuffer>(commandList));

    auto makeResDesc = [](FfxSurfaceFormat fmt, uint32_t w, uint32_t h) -> FfxResourceDescription {
        FfxResourceDescription desc = {};
        desc.type = FFX_RESOURCE_TYPE_TEXTURE2D;
        desc.format = fmt;
        desc.width = w;
        desc.height = h;
        desc.depth = 1;
        desc.mipCount = 1;
        desc.flags = FFX_RESOURCE_FLAGS_NONE;
        desc.usage = FFX_RESOURCE_USAGE_READ_ONLY;
        return desc;
    };

    dispatchDesc.color = ffxGetResourceVK(color,
        makeResDesc(FFX_SURFACE_FORMAT_R8G8B8A8_UNORM,
            static_cast<uint32_t>(framegen::fsr3::g_contextConfig.renderWidth),
            static_cast<uint32_t>(framegen::fsr3::g_contextConfig.renderHeight)),
        FsrResourceName(L"color"), FFX_RESOURCE_STATE_COMPUTE_READ);
    dispatchDesc.depth = ffxGetResourceVK(depth,
        makeResDesc(FFX_SURFACE_FORMAT_R32_FLOAT,
            static_cast<uint32_t>(framegen::fsr3::g_contextConfig.renderWidth),
            static_cast<uint32_t>(framegen::fsr3::g_contextConfig.renderHeight)),
        FsrResourceName(L"depth"), FFX_RESOURCE_STATE_COMPUTE_READ);
    dispatchDesc.motionVectors = ffxGetResourceVK(motionVectors,
        makeResDesc(FFX_SURFACE_FORMAT_R16G16_FLOAT,
            static_cast<uint32_t>(framegen::fsr3::g_contextConfig.renderWidth),
            static_cast<uint32_t>(framegen::fsr3::g_contextConfig.renderHeight)),
        FsrResourceName(L"motionVectors"), FFX_RESOURCE_STATE_COMPUTE_READ);
    dispatchDesc.upscaleOutput = ffxGetResourceVK(upscaleOutput,
        makeResDesc(FFX_SURFACE_FORMAT_R8G8B8A8_UNORM,
            static_cast<uint32_t>(framegen::fsr3::g_contextConfig.displayWidth),
            static_cast<uint32_t>(framegen::fsr3::g_contextConfig.displayHeight)),
        FsrResourceName(L"upscaleOutput"), FFX_RESOURCE_STATE_UNORDERED_ACCESS);

    dispatchDesc.jitterOffset.x = jitterX;
    dispatchDesc.jitterOffset.y = jitterY;
    dispatchDesc.motionVectorScale.x = static_cast<float>(framegen::fsr3::g_contextConfig.renderWidth);
    dispatchDesc.motionVectorScale.y = static_cast<float>(framegen::fsr3::g_contextConfig.renderHeight);

    dispatchDesc.renderSize.width = framegen::fsr3::g_contextConfig.renderWidth;
    dispatchDesc.renderSize.height = framegen::fsr3::g_contextConfig.renderHeight;

    dispatchDesc.enableSharpening = true;
    dispatchDesc.sharpness = 0.2f;
    dispatchDesc.frameTimeDelta = frameTimeDelta;
    dispatchDesc.preExposure = 1.0f;
    dispatchDesc.reset = reset;

    dispatchDesc.cameraNear = cameraNear;
    dispatchDesc.cameraFar = cameraFar;
    dispatchDesc.cameraFovAngleVertical = cameraFovY;
    dispatchDesc.viewSpaceToMetersFactor = viewSpaceToMetersFactor;

    FfxErrorCode errorCode = ffxFsr3ContextDispatchUpscale(&framegen::fsr3::g_fsr3Context, &dispatchDesc);
    if (errorCode != FFX_OK) {
        std::cerr << "[FSR3] [ERROR] FSR3 dispatch failed: " << errorCode << std::endl;
        return false;
    }

    return true;
}

bool GenerateFSR3Frame(
    void* commandList,
    void* presentColor,
    void* output0,
    void* output1,
    uint32_t numInterpolatedFrames,
    bool reset,
    int transferFunction,
    float minLuminance,
    float maxLuminance
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (framegen::fsr3::g_fsr3Context.data[0] == 0) {
        std::cerr << "[FSR3] [ERROR] FSR3 context not created" << std::endl;
        return false;
    }

    if (!framegen::fsr3::g_contextConfig.frameGenerationEnabled) {
        return true;
    }

    FfxFrameGenerationDispatchDescription fgDesc = {};

    fgDesc.commandList = ffxGetCommandListVK(reinterpret_cast<VkCommandBuffer>(commandList));

    auto makeResDesc = [](FfxSurfaceFormat fmt, uint32_t w, uint32_t h) -> FfxResourceDescription {
        FfxResourceDescription desc = {};
        desc.type = FFX_RESOURCE_TYPE_TEXTURE2D;
        desc.format = fmt;
        desc.width = w;
        desc.height = h;
        desc.depth = 1;
        desc.mipCount = 1;
        desc.flags = FFX_RESOURCE_FLAGS_NONE;
        desc.usage = FFX_RESOURCE_USAGE_READ_ONLY;
        return desc;
    };

    fgDesc.presentColor = ffxGetResourceVK(presentColor,
        makeResDesc(FFX_SURFACE_FORMAT_R8G8B8A8_UNORM,
            static_cast<uint32_t>(framegen::fsr3::g_contextConfig.displayWidth),
            static_cast<uint32_t>(framegen::fsr3::g_contextConfig.displayHeight)),
        FsrResourceName(L"presentColor"), FFX_RESOURCE_STATE_COMPUTE_READ);
    fgDesc.outputs[0] = ffxGetResourceVK(output0,
        makeResDesc(FFX_SURFACE_FORMAT_R8G8B8A8_UNORM,
            static_cast<uint32_t>(framegen::fsr3::g_contextConfig.displayWidth),
            static_cast<uint32_t>(framegen::fsr3::g_contextConfig.displayHeight)),
        FsrResourceName(L"output0"), FFX_RESOURCE_STATE_UNORDERED_ACCESS);
    fgDesc.outputs[1] = ffxGetResourceVK(output1,
        makeResDesc(FFX_SURFACE_FORMAT_R8G8B8A8_UNORM,
            static_cast<uint32_t>(framegen::fsr3::g_contextConfig.displayWidth),
            static_cast<uint32_t>(framegen::fsr3::g_contextConfig.displayHeight)),
        FsrResourceName(L"output1"), FFX_RESOURCE_STATE_UNORDERED_ACCESS);
    fgDesc.numInterpolatedFrames = numInterpolatedFrames;
    fgDesc.reset = reset;
    fgDesc.backBufferTransferFunction = static_cast<FfxBackbufferTransferFunction>(transferFunction);
    fgDesc.minMaxLuminance[0] = minLuminance;
    fgDesc.minMaxLuminance[1] = maxLuminance;

    FfxErrorCode errorCode = ffxFsr3DispatchFrameGeneration(&fgDesc);
    if (errorCode != FFX_OK) {
        std::cerr << "[FSR3] [ERROR] Frame generation failed: " << errorCode << std::endl;
        return false;
    }

    return true;
}

void DestroyFSR3Context() {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (framegen::fsr3::g_fsr3Context.data[0] == 0) {
        return;
    }

    std::cout << "[FSR3] Destroying FSR3 context ..." << std::endl;

    ffxFsr3ContextDestroy(&framegen::fsr3::g_fsr3Context);

    memset(&framegen::fsr3::g_fsr3Context, 0, sizeof(framegen::fsr3::g_fsr3Context));

    std::cout << "[FSR3] [OK] FSR3 context destroyed" << std::endl;
}

void CleanupFSR3SDK() {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (framegen::fsr3::g_fsr3Context.data[0] != 0) {
        DestroyFSR3Context();
    }

    if (framegen::fsr3::g_sdkInitialized) {
        std::cout << "[FSR3] Cleaning up FSR3 SDK..." << std::endl;

        memset(&framegen::fsr3::g_backendInterface, 0, sizeof(framegen::fsr3::g_backendInterface));

        framegen::fsr3::g_scratchBuffer.clear();
        framegen::fsr3::g_scratchBuffer.shrink_to_fit();
        framegen::fsr3::g_scratchBufferSize = 0;

        framegen::fsr3::g_sdkInitialized = false;

        std::cout << "[FSR3] [OK] FSR3 SDK cleaned up" << std::endl;
    }
}

bool ValidateFSR3SDK() {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    std::cout << "[FSR3] Validating FSR3 SDK..." << std::endl;

    if (!framegen::fsr3::g_sdkInitialized) {
        std::cerr << "[FSR3] [ERROR] SDK not initialized" << std::endl;
        return false;
    }

    if (framegen::fsr3::g_backendInterface.fpCreateResource == nullptr ||
        framegen::fsr3::g_backendInterface.fpDestroyResource == nullptr ||
        framegen::fsr3::g_backendInterface.fpRegisterResource == nullptr ||
        framegen::fsr3::g_backendInterface.fpUnregisterResources == nullptr) {
        std::cerr << "[FSR3] [ERROR] Backend interface functions missing" << std::endl;
        return false;
    }

    if (framegen::fsr3::g_scratchBuffer.empty() || framegen::fsr3::g_scratchBufferSize == 0) {
        std::cerr << "[FSR3] [ERROR] Scratch buffer invalid" << std::endl;
        return false;
    }

    if (framegen::fsr3::g_vkDeviceContext.vkDevice == VK_NULL_HANDLE ||
        framegen::fsr3::g_vkDeviceContext.vkPhysicalDevice == VK_NULL_HANDLE) {
        std::cerr << "[FSR3] [ERROR] Vulkan device invalid" << std::endl;
        return false;
    }

    std::cout << "[FSR3] [OK] FSR3 SDK validated" << std::endl;
    std::cout << "[FSR3]   SDK Init: " << (framegen::fsr3::g_sdkInitialized ? "yes" : "no") << std::endl;
    std::cout << "[FSR3]   Buffer: " << framegen::fsr3::g_scratchBufferSize << " bytes" << std::endl;
    std::cout << "[FSR3]   Vulkan Device: " << (framegen::fsr3::g_vkDeviceContext.vkDevice != VK_NULL_HANDLE ? "valid" : "invalid") << std::endl;

    return true;
}

}
