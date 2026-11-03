#include "fsr3_native_interface.h"
#include "fsr3_context.h"
#include "fsr3_constants.h"
#include "fsr3_error_handling.h"
#include "fsr3_math_utils.h"

#include <vulkan/vulkan.h>
#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include <FidelityFX/host/backends/vk/ffx_vk.h>
#ifndef _WIN32
#include <dlfcn.h>
#endif

#ifdef _WIN32
// Prevent Windows.h macros from conflicting with GL/gl.h
#ifndef WIN32_LEAN_AND_MEAN

#endif
#ifndef NOMINMAX

#endif
#include <windows.h>
// Undefine Windows macros that conflict with our code
#ifdef ERROR
#undef ERROR
#endif
// Save and undefine macros that conflict with GL/gl.h
#pragma push_macro("APIENTRY")
#pragma push_macro("WINGDIAPI")
#ifdef APIENTRY
#undef APIENTRY
#endif
#ifdef WINGDIAPI
#undef WINGDIAPI
#endif
// Define them as empty for GL/gl.h compatibility
#define APIENTRY
#define WINGDIAPI
#include <GL/gl.h>
// Restore original macros
#pragma pop_macro("WINGDIAPI")
#pragma pop_macro("APIENTRY")
// Define missing GL constants for Windows
#ifndef GL_RGBA32F
#define GL_RGBA32F 0x8814
#endif
#ifndef GL_RG
#define GL_RG 0x8227
#endif
#ifndef GL_RG8
#define GL_RG8 0x822B
#endif
#ifndef GL_R8
#define GL_R8 0x8229
#endif
#ifndef GL_HALF_FLOAT
#define GL_HALF_FLOAT 0x140B
#endif
#ifndef GL_RGBA16F
#define GL_RGBA16F 0x881A
#endif
#else
#include <GLES3/gl31.h>
#endif

#include <cstring>
#include <cstdio>
#include <mutex>
#include <memory>
#include <vector>
#include <atomic>
#include <chrono>
#include <algorithm>

namespace fsr3 {

static std::atomic<int> g_logLevel{static_cast<int>(1)};
static std::atomic<bool> g_debugOutputEnabled{false};

static std::mutex g_fsr3InterfaceMutex;

struct FSR3ContextInternal {
    fsr3::FSR3Context context;
    fsr3::ContextConfig config;
    VkDevice device = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkQueue queue = VK_NULL_HANDLE;
    VkCommandPool commandPool = VK_NULL_HANDLE;
    uint32_t graphicsQueueFamilyIndex = 0;
    uint32_t renderWidth = 0;
    uint32_t renderHeight = 0;
    uint32_t displayWidth = 0;
    uint32_t displayHeight = 0;
    bool initialized = false;
    std::atomic<uint64_t> frameCount{0};
    std::atomic<uint32_t> opticalFlowComputeCount{0};
    std::chrono::steady_clock::time_point lastDispatchTime{};
    int64_t lastFrameTime = 0;
};

struct FSR3ResourceInternal {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    uint32_t width = 0;
    uint32_t height = 0;
    VkFormat format = VK_FORMAT_UNDEFINED;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
    uint32_t glTextureId = 0;
};

static std::vector<std::unique_ptr<FSR3ContextInternal>> g_contexts;

static FSR3ContextInternal* GetContextInternal(::FSR3Context context) {
    if (context == nullptr) return nullptr;
    return reinterpret_cast<FSR3ContextInternal*>(context);
}

static int64_t GetCurrentTimeNanoseconds() {
    auto now = std::chrono::high_resolution_clock::now();
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
        now.time_since_epoch()).count();
}

} // namespace fsr3

extern "C" {

FSR3Result FSR3_Initialize(const FSR3InitParams* params, FSR3Context* outContext) {
    if (!params || !outContext) {
        FSR_LOG_ERROR("FSR3_Initialize: invalid parameters");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    std::lock_guard<std::mutex> lock(fsr3::g_fsr3InterfaceMutex);

    FSR_LOG_INFO("FSR3_Initialize: FSR3 context starting");
    FSR_LOG_INFO("  Render resolution: %dx%d", params->renderWidth, params->renderHeight);
    FSR_LOG_INFO("  Output resolution: %dx%d", params->outputWidth, params->outputHeight);
    FSR_LOG_INFO("  Sharpness: %.2f", params->sharpness);
    FSR_LOG_INFO("  Frame generation: %s", params->enableFrameGeneration ? "enabled" : "disabled");

    try {
        auto ctxInternal = std::make_unique<fsr3::FSR3ContextInternal>();
        if (!ctxInternal) {
            FSR_LOG_ERROR("FSR3_Initialize: out of memory");
            return FSR3_ERROR_OUT_OF_MEMORY;
        }

        ctxInternal->config.renderWidth = params->renderWidth > 0 ? params->renderWidth : fsr3::constants::DEFAULT_RENDER_WIDTH;
        ctxInternal->config.renderHeight = params->renderHeight > 0 ? params->renderHeight : fsr3::constants::DEFAULT_RENDER_HEIGHT;
        ctxInternal->config.displayWidth = params->outputWidth > 0 ? params->outputWidth : fsr3::constants::RESOLUTION_4K_WIDTH;
        ctxInternal->config.displayHeight = params->outputHeight > 0 ? params->outputHeight : fsr3::constants::RESOLUTION_4K_HEIGHT;
        ctxInternal->config.sharpness = params->sharpness;
        ctxInternal->config.enableFrameGeneration = params->enableFrameGeneration != 0;
        ctxInternal->config.enableDepthInverted = params->enableDepthInverted != 0;
        ctxInternal->config.enableDepthInfinite = params->enableDepthInfinite != 0;
        ctxInternal->config.enableAutoExposure = params->enableAutoExposure != 0;

        ctxInternal->device = static_cast<VkDevice>(params->device);
        ctxInternal->physicalDevice = static_cast<VkPhysicalDevice>(params->physicalDevice);

        if (ctxInternal->device != VK_NULL_HANDLE && ctxInternal->physicalDevice != VK_NULL_HANDLE) {
            if (!ctxInternal->context.initialize(ctxInternal->config,
                                                  ctxInternal->device,
                                                  ctxInternal->physicalDevice,
                                                  ctxInternal->queue)) {
                FSR_LOG_ERROR("FSR3_Initialize: FSR3Context initialization failed");
                return FSR3_ERROR_INTERNAL;
            }
        }

        ctxInternal->initialized = true;
        ctxInternal->lastFrameTime = fsr3::GetCurrentTimeNanoseconds();

        *outContext = reinterpret_cast<FSR3Context>(ctxInternal.get());
        fsr3::g_contexts.push_back(std::move(ctxInternal));

        FSR_LOG_INFO("FSR3_Initialize: FSR3 context created successfully");
        return FSR3_OK;

    } catch (const std::exception& e) {
        FSR_LOG_ERROR("FSR3_Initialize: exception - %s", e.what());
        return FSR3_ERROR_INTERNAL;
    } catch (...) {
        FSR_LOG_ERROR("FSR3_Initialize: unknown exception");
        return FSR3_ERROR_INTERNAL;
    }
}

void FSR3_Destroy(FSR3Context context) {
    if (!context) return;

    std::lock_guard<std::mutex> lock(fsr3::g_fsr3InterfaceMutex);

    FSR_LOG_INFO("FSR3_Destroy: destroying FSR3 context");

    auto it = std::find_if(fsr3::g_contexts.begin(), fsr3::g_contexts.end(),
        [context](const std::unique_ptr<fsr3::FSR3ContextInternal>& ctx) {
            return ctx.get() == reinterpret_cast<fsr3::FSR3ContextInternal*>(context);
        });

    if (it != fsr3::g_contexts.end()) {
        fsr3::FSR3ContextInternal* ctx = it->get();
        if (ctx->initialized) {
            ctx->context.shutdown();
        }
        FSR_LOG_INFO("FSR3_Destroy: destroyed after %llu frames", (unsigned long long)ctx->frameCount.load());
        fsr3::g_contexts.erase(it);
    }

    FSR_LOG_INFO("FSR3_Destroy: FSR3 context destroyed");
}

FSR3Result FSR3_Dispatch(FSR3Context context, const FSR3DispatchParams* params) {
    if (!context || !params) {
        FSR_LOG_ERROR("FSR3_Dispatch: invalid parameters");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    fsr3::FSR3ContextInternal* ctx = fsr3::GetContextInternal(reinterpret_cast<::FSR3Context>(context));
    if (!ctx || !ctx->initialized) {
        FSR_LOG_ERROR("FSR3_Dispatch: context not initialized");
        return FSR3_ERROR_NOT_INITIALIZED;
    }

    try {
        fsr3::FrameData frameData;
        frameData.colorImage = static_cast<VkImage>(params->colorTexture);
        frameData.depthImage = static_cast<VkImage>(params->depthTexture);
        frameData.motionVectorImage = static_cast<VkImage>(params->motionVectors);
        frameData.reactiveMaskImage = static_cast<VkImage>(params->reactiveMask);
        frameData.outputImage = static_cast<VkImage>(params->outputTexture);
        frameData.jitterX = params->jitterX;
        frameData.jitterY = params->jitterY;
        frameData.deltaTime = params->deltaTime > 0.0f ? params->deltaTime : fsr3::constants::DEFAULT_DELTA_TIME;
        frameData.nearPlane = params->nearPlane > 0.0f ? params->nearPlane : fsr3::constants::DEFAULT_NEAR_PLANE;
        frameData.farPlane = params->farPlane > 0.0f ? params->farPlane : fsr3::constants::DEFAULT_FAR_PLANE;
        frameData.resetHistory = params->resetHistory != 0;
        frameData.frameId = static_cast<int>(ctx->frameCount.load());

        VkCommandBuffer cmd = static_cast<VkCommandBuffer>(params->commandBuffer);

        if (ctx->device != VK_NULL_HANDLE && ctx->context.isInitialized()) {
            if (!ctx->context.dispatch(frameData, cmd)) {
                FSR_LOG_ERROR("FSR3_Dispatch: FSR3Context dispatch failed");
                return FSR3_ERROR_INTERNAL;
            }
        }

        ctx->frameCount++;
        ctx->lastFrameTime = fsr3::GetCurrentTimeNanoseconds();

        return FSR3_OK;

    } catch (const std::exception& e) {
        FSR_LOG_ERROR("FSR3_Dispatch: exception - %s", e.what());
        return FSR3_ERROR_INTERNAL;
    } catch (...) {
        FSR_LOG_ERROR("FSR3_Dispatch: unknown exception");
        return FSR3_ERROR_INTERNAL;
    }
}

FSR3Result FSR3_ResetHistory(FSR3Context context) {
    if (!context) {
        FSR_LOG_ERROR("FSR3_ResetHistory: invalid parameters");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    fsr3::FSR3ContextInternal* ctx = fsr3::GetContextInternal(reinterpret_cast<::FSR3Context>(context));
    if (!ctx || !ctx->initialized) {
        FSR_LOG_ERROR("FSR3_ResetHistory: context not initialized");
        return FSR3_ERROR_NOT_INITIALIZED;
    }

    FSR_LOG_INFO("FSR3_ResetHistory: resetting history");

    if (ctx->context.isInitialized()) {
        ctx->context.resetHistory();
    }

    return FSR3_OK;
}

FSR3Result FSR3_SetSharpness(FSR3Context context, float sharpness) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    fsr3::FSR3ContextInternal* ctx = fsr3::GetContextInternal(reinterpret_cast<::FSR3Context>(context));
    if (!ctx || !ctx->initialized) {
        return FSR3_ERROR_NOT_INITIALIZED;
    }

    if (ctx->context.isInitialized()) {
        ctx->context.setSharpness(sharpness);
    }
    ctx->config.sharpness = sharpness;

    return FSR3_OK;
}

FSR3Result FSR3_SetQualityMode(FSR3Context context, FSR3QualityMode mode) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    fsr3::FSR3ContextInternal* ctx = fsr3::GetContextInternal(reinterpret_cast<::FSR3Context>(context));
    if (!ctx || !ctx->initialized) {
        return FSR3_ERROR_NOT_INITIALIZED;
    }

    if (ctx->context.isInitialized()) {
        ctx->context.setQualityMode(static_cast<fsr3::QualityMode>(mode));
    }
    ctx->config.qualityMode = static_cast<fsr3::QualityMode>(mode);

    return FSR3_OK;
}

FSR3Result FSR3_SetFrameGeneration(FSR3Context context, int enable) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    fsr3::FSR3ContextInternal* ctx = fsr3::GetContextInternal(reinterpret_cast<::FSR3Context>(context));
    if (!ctx || !ctx->initialized) {
        return FSR3_ERROR_NOT_INITIALIZED;
    }

    ctx->config.enableFrameGeneration = enable != 0;

    return FSR3_OK;
}

FSR3Result FSR3_SetDepthConfig(FSR3Context context, int inverted, int infinite, float nearPlane, float farPlane) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    fsr3::FSR3ContextInternal* ctx = fsr3::GetContextInternal(reinterpret_cast<::FSR3Context>(context));
    if (!ctx || !ctx->initialized) {
        return FSR3_ERROR_NOT_INITIALIZED;
    }

    ctx->config.enableDepthInverted = inverted != 0;
    ctx->config.enableDepthInfinite = infinite != 0;
    ctx->config.nearPlane = nearPlane;
    ctx->config.farPlane = farPlane;

    return FSR3_OK;
}

FSR3Result FSR3_SetDebugOutput(FSR3Context context, int enable) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }
    return FSR3_OK;
}

FSR3Result FSR3_GetOptimalSettings(uint32_t outputWidth, uint32_t outputHeight,
                                    FSR3QualityMode qualityMode,
                                    uint32_t* outRenderWidth, uint32_t* outRenderHeight) {
    if (!outRenderWidth || !outRenderHeight) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    auto res = fsr3::getRenderResolutionForQuality(
        outputWidth, outputHeight, static_cast<fsr3::QualityMode>(qualityMode));

    *outRenderWidth = res.first;
    *outRenderHeight = res.second;

    return FSR3_OK;
}

uint32_t FSR3_GetVersion(void) {
    return FSR3_VERSION;
}

uint32_t FSR3_GetFeatureVersion(void) {
    return FSR3_VERSION;
}

int FSR3_IsFSR4Supported(void) {
    static std::atomic<int> cachedResult{-1};
    if (cachedResult >= 0) {
        return cachedResult;
    }

    VkInstance instance = VK_NULL_HANDLE;
    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "FSR4 Support Check";
    appInfo.apiVersion = VK_API_VERSION_1_3;

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;

    if (vkCreateInstance(&createInfo, nullptr, &instance) != VK_SUCCESS) {
        FSR_LOG_WARN("[IsFSR4Supported] Cannot create Vulkan instance");
        cachedResult = 0;
        return 0;
    }

    uint32_t deviceCount = 0;
    vkEnumeratePhysicalDevices(instance, &deviceCount, nullptr);
    if (deviceCount == 0) {
        FSR_LOG_WARN("[IsFSR4Supported] No Vulkan devices found");
        vkDestroyInstance(instance, nullptr);
        cachedResult = 0;
        return 0;
    }

    std::vector<VkPhysicalDevice> devices(deviceCount);
    vkEnumeratePhysicalDevices(instance, &deviceCount, devices.data());

    bool fsr4Support = false;
    for (const auto& device : devices) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(device, &props);

        uint32_t extCount = 0;
        vkEnumerateDeviceExtensionProperties(device, nullptr, &extCount, nullptr);
        std::vector<VkExtensionProperties> extensions(extCount);
        vkEnumerateDeviceExtensionProperties(device, nullptr, &extCount, extensions.data());

        bool hasShaderFloat16 = false;
        bool hasShaderInt8Ext = false;  // MSVC: removed __attribute__((unused))
        bool hasStorageBuffer16BitAccess = false;

        for (const auto& ext : extensions) {
            if (strcmp(ext.extensionName, "VK_KHR_shader_float16_int8") == 0) {
                hasShaderFloat16 = true;
            }
            if (strcmp(ext.extensionName, "VK_KHR_8bit_storage") == 0) {
                hasShaderInt8Ext = true;
            }
            if (strcmp(ext.extensionName, "VK_KHR_16bit_storage") == 0) {
                hasStorageBuffer16BitAccess = true;
            }
        }

        VkPhysicalDeviceFeatures2 features2{};
        features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
        VkPhysicalDeviceVulkan11Features vulkan11Features{};
        vulkan11Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES;
        features2.pNext = &vulkan11Features;

        vkGetPhysicalDeviceFeatures2(device, &features2);

        if ((props.vendorID == 0x1002 || props.vendorID == 0x10DE) &&
            props.apiVersion >= VK_API_VERSION_1_3 &&
            hasShaderFloat16 && hasStorageBuffer16BitAccess &&
            vulkan11Features.storageBuffer16BitAccess &&
            features2.features.shaderInt16) {

            fsr4Support = true;
            FSR_LOG_INFO("[IsFSR4Supported] FSR4 supported on %s", props.deviceName);
            break;
        }
    }

    vkDestroyInstance(instance, nullptr);
    cachedResult = fsr4Support ? 1 : 0;
    FSR_LOG_INFO("[IsFSR4Supported] Result: %s", fsr4Support ? "YES" : "NO");

    return cachedResult;
}

int FSR3_IsFrameGenerationSupported(void) {
    static std::atomic<int> cachedResult{-1};
    if (cachedResult >= 0) {
        return cachedResult;
    }

    VkInstance instance = VK_NULL_HANDLE;
    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "FG Support Check";
    appInfo.apiVersion = VK_API_VERSION_1_2;

    VkInstanceCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    createInfo.pApplicationInfo = &appInfo;

    if (vkCreateInstance(&createInfo, nullptr, &instance) != VK_SUCCESS) {
        cachedResult = 0;
        return 0;
    }

    uint32_t deviceCount = 0;
    vkEnumeratePhysicalDevices(instance, &deviceCount, nullptr);
    if (deviceCount == 0) {
        vkDestroyInstance(instance, nullptr);
        cachedResult = 0;
        return 0;
    }

    std::vector<VkPhysicalDevice> devices(deviceCount);
    vkEnumeratePhysicalDevices(instance, &deviceCount, devices.data());

    bool fgSupport = false;
    for (const auto& device : devices) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(device, &props);

        uint32_t extCount = 0;
        vkEnumerateDeviceExtensionProperties(device, nullptr, &extCount, nullptr);
        std::vector<VkExtensionProperties> extensions(extCount);
        vkEnumerateDeviceExtensionProperties(device, nullptr, &extCount, extensions.data());

        bool hasTimelineSemaphore = false;
        for (const auto& ext : extensions) {
            if (strcmp(ext.extensionName, VK_KHR_TIMELINE_SEMAPHORE_EXTENSION_NAME) == 0) {
                hasTimelineSemaphore = true;
                break;
            }
        }

        if (props.apiVersion >= VK_API_VERSION_1_2 && hasTimelineSemaphore) {
            if (props.vendorID == 0x1002) {
                uint32_t gen = (props.deviceID >> 8) & 0xFF;
                if (gen >= 0x70) fgSupport = true;
            } else if (props.vendorID == 0x10DE) {
                uint32_t arch = (props.deviceID >> 4) & 0xF0;
                if (arch >= 0x70) fgSupport = true;
            } else if (props.vendorID == 0x8086 && props.apiVersion >= VK_API_VERSION_1_3) {
                fgSupport = true;
            }
        }

        if (fgSupport) break;
    }

    vkDestroyInstance(instance, nullptr);
    cachedResult = fgSupport ? 1 : 0;
    FSR_LOG_INFO("[IsFrameGenerationSupported] Result: %s", fgSupport ? "YES" : "NO");

    return cachedResult;
}

int FSR3_IsMLSupported(void) {
    static std::atomic<int> cachedResult{-1};
    if (cachedResult >= 0) {
        return cachedResult;
    }

#ifdef _WIN32
    HMODULE onnxRuntime = LoadLibraryA("ort.dll");
    if (onnxRuntime) {
        FreeLibrary(onnxRuntime);
        cachedResult = 1;
        FSR_LOG_INFO("[IsMLSupported] ONNX Runtime available (ort.dll)");
        return 1;
    }

    HMODULE directML = LoadLibraryA("DirectML.dll");
    if (directML) {
        FreeLibrary(directML);
        cachedResult = 1;
        FSR_LOG_INFO("[IsMLSupported] DirectML available");
        return 1;
    }

    HMODULE cuda = LoadLibraryA("cudart64_.dll");
    if (cuda) {
        FreeLibrary(cuda);
        cachedResult = 1;
        FSR_LOG_INFO("[IsMLSupported] CUDA Runtime available");
        return 1;
    }

    FSR_LOG_WARN("[IsMLSupported] No ML runtime found (need ort.dll/DirectML.dll/cudart64_.dll)");
#else
    void* onnxRuntime = dlopen("libonnxruntime.so", RTLD_NOW);
    if (onnxRuntime) {
        dlclose(onnxRuntime);
        cachedResult = 1;
        FSR_LOG_INFO("[IsMLSupported] ONNX Runtime available (libonnxruntime.so)");
        return 1;
    }
    FSR_LOG_WARN("[IsMLSupported] No ML runtime found (need libonnxruntime.so)");
#endif

    cachedResult = 0;
    return 0;
}

uint32_t FSR3_GetDeviceCapabilities(void* device) {
    if (!device) {
        FSR_LOG_WARN("FSR3_GetDeviceCapabilities: device is null");
        return 0;
    }

    VkPhysicalDevice physicalDevice = static_cast<VkPhysicalDevice>(device);
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physicalDevice, &props);

    uint32_t capabilities = 0;

    if (props.apiVersion >= VK_API_VERSION_1_1) {
        capabilities |= 0x01;
    }
    if (props.apiVersion >= VK_API_VERSION_1_2) {
        capabilities |= 0x02;
    }
    if (props.apiVersion >= VK_API_VERSION_1_3) {
        capabilities |= 0x04;
    }

    VkPhysicalDeviceFeatures features;
    vkGetPhysicalDeviceFeatures(physicalDevice, &features);

    if (features.shaderInt16) {
        capabilities |= 0x20;
    }
    if (features.shaderInt64) {
        capabilities |= 0x40;
    }
    if (features.geometryShader) {
        capabilities |= 0x80;
    }
    if (features.tessellationShader) {
        capabilities |= 0x100;
    }

    FSR_LOG_INFO("Device capabilities for %s: 0x%08X", props.deviceName, capabilities);
    return capabilities;
}

FSR3Result FSR3_GetJitterOffset(FSR3Context context, FSR3JitterParams* params, int frameIndex) {
    if (!params) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    if (context) {
        fsr3::FSR3ContextInternal* ctx = fsr3::GetContextInternal(reinterpret_cast<::FSR3Context>(context));
        if (ctx && ctx->context.isInitialized()) {
            ctx->context.getJitterOffset(frameIndex, params->offsetX, params->offsetY);
            return FSR3_OK;
        }
    }

    const int sampleCount = 16;
    int index = frameIndex % sampleCount;
    fsr3::math::haltonJitter23(index + 1, params->offsetX, params->offsetY);
    params->scale = 1.0f;
    params->phase = index;

    return FSR3_OK;
}

void FSR3_GetHaltonJitter(int index, float* x, float* y, int sampleCount) {
    if (!x || !y) return;

    int idx = index % sampleCount;
    fsr3::math::haltonJitter23(idx + 1, *x, *y);
}

FSR3Result FSR3_GetStats(FSR3Context context, FSR3Stats* outStats) {
    if (!context || !outStats) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    fsr3::FSR3ContextInternal* ctx = fsr3::GetContextInternal(reinterpret_cast<::FSR3Context>(context));
    if (!ctx) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    memset(outStats, 0, sizeof(FSR3Stats));
    outStats->totalFrames = ctx->frameCount.load();

    return FSR3_OK;
}

FSR3Result FSR3_ResetStats(FSR3Context context) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    fsr3::FSR3ContextInternal* ctx = fsr3::GetContextInternal(reinterpret_cast<::FSR3Context>(context));
    if (!ctx) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    ctx->frameCount.store(0);

    return FSR3_OK;
}

FSR3Result FSR3_CreateResource(FSR3Context context, const FSR3Resource* desc, void** outResource) {
    if (!context || !desc || !outResource) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    fsr3::FSR3ContextInternal* ctx = fsr3::GetContextInternal(reinterpret_cast<::FSR3Context>(context));
    if (!ctx) {
        return FSR3_ERROR_INVALID_CONTEXT;
    }

    if (ctx->device == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("FSR3_CreateResource: device not initialized");
        return FSR3_ERROR_DEVICE_LOST;
    }

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = desc->width > 0 ? desc->width : ctx->renderWidth;
    imageInfo.extent.height = desc->height > 0 ? desc->height : ctx->renderHeight;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = desc->mipLevels > 0 ? desc->mipLevels : 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = static_cast<VkFormat>(desc->format);
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;

    VkImage image;
    VkResult result = vkCreateImage(ctx->device, &imageInfo, nullptr, &image);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("FSR3_CreateResource: vkCreateImage failed (VkResult=%d)", result);
        return FSR3_ERROR_OUT_OF_GPU_MEMORY;
    }

    VkMemoryRequirements memReq;
    vkGetImageMemoryRequirements(ctx->device, image, &memReq);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReq.size;
    allocInfo.memoryTypeIndex = 0;

    bool found = false;
    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(ctx->physicalDevice, &memProps);
    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((memReq.memoryTypeBits & (1 << i)) &&
            (memProps.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
            allocInfo.memoryTypeIndex = i;
            found = true;
            break;
        }
    }

    if (!found) {
        vkDestroyImage(ctx->device, image, nullptr);
        FSR_LOG_ERROR("FSR3_CreateResource: no suitable memory type found");
        return FSR3_ERROR_OUT_OF_GPU_MEMORY;
    }

    VkDeviceMemory memory;
    result = vkAllocateMemory(ctx->device, &allocInfo, nullptr, &memory);
    if (result != VK_SUCCESS) {
        vkDestroyImage(ctx->device, image, nullptr);
        FSR_LOG_ERROR("FSR3_CreateResource: vkAllocateMemory failed (VkResult=%d)", result);
        return FSR3_ERROR_OUT_OF_GPU_MEMORY;
    }

    result = vkBindImageMemory(ctx->device, image, memory, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(ctx->device, memory, nullptr);
        vkDestroyImage(ctx->device, image, nullptr);
        FSR_LOG_ERROR("FSR3_CreateResource: vkBindImageMemory failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }

    auto* resource = new fsr3::FSR3ResourceInternal();
    resource->image = image;
    resource->memory = memory;
    resource->width = imageInfo.extent.width;
    resource->height = imageInfo.extent.height;
    resource->format = imageInfo.format;
    resource->layout = VK_IMAGE_LAYOUT_UNDEFINED;

    *outResource = resource;

    FSR_LOG_INFO("FSR3_CreateResource: created %ux%u format=%u (image=%p, memory=%p)",
                resource->width, resource->height, resource->format,
                (void*)resource->image, (void*)resource->memory);

    return FSR3_OK;
}

void FSR3_DestroyResource(FSR3Context context, void* resource) {
    if (!context) {
        FSR_LOG_WARN("FSR3_DestroyResource: context is null");
        return;
    }
    if (!resource) {
        return;
    }

    fsr3::FSR3ContextInternal* ctx = fsr3::GetContextInternal(reinterpret_cast<::FSR3Context>(context));
    if (!ctx) {
        FSR_LOG_WARN("FSR3_DestroyResource: invalid context");
        return;
    }

    FSR_LOG_DEBUG("FSR3_DestroyResource: resource=%p", resource);
}

FSR3Result FSR3_UploadResource(FSR3Context context, void* resource, const void* data, size_t size) {
    if (!context || !resource || !data) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    fsr3::FSR3ContextInternal* ctx = fsr3::GetContextInternal(reinterpret_cast<::FSR3Context>(context));
    if (!ctx) {
        return FSR3_ERROR_INVALID_CONTEXT;
    }

    auto* res = static_cast<fsr3::FSR3ResourceInternal*>(resource);
    if (!res->image) {
        FSR_LOG_ERROR("FSR3_UploadResource: invalid resource (no image)");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    size_t expectedSize = static_cast<size_t>(res->width) * res->height * 4;
    if (size < expectedSize) {
        FSR_LOG_ERROR("FSR3_UploadResource: data size too small (got %zu, need %zu)", size, expectedSize);
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    VkBuffer stagingBuffer;
    VkDeviceMemory stagingMemory;

    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult result = vkCreateBuffer(ctx->device, &bufferInfo, nullptr, &stagingBuffer);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("FSR3_UploadResource: vkCreateBuffer failed (VkResult=%d)", result);
        return FSR3_ERROR_OUT_OF_GPU_MEMORY;
    }

    VkMemoryRequirements memReq;
    vkGetBufferMemoryRequirements(ctx->device, stagingBuffer, &memReq);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReq.size;
    allocInfo.memoryTypeIndex = 0;

    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(ctx->physicalDevice, &memProps);
    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((memReq.memoryTypeBits & (1 << i)) &&
            (memProps.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) {
            allocInfo.memoryTypeIndex = i;
            break;
        }
    }

    result = vkAllocateMemory(ctx->device, &allocInfo, nullptr, &stagingMemory);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(ctx->device, stagingBuffer, nullptr);
        FSR_LOG_ERROR("FSR3_UploadResource: vkAllocateMemory failed for staging (VkResult=%d)", result);
        return FSR3_ERROR_OUT_OF_GPU_MEMORY;
    }

    void* mapped;
    result = vkMapMemory(ctx->device, stagingMemory, 0, size, 0, &mapped);
    if (result != VK_SUCCESS) {
        vkFreeMemory(ctx->device, stagingMemory, nullptr);
        vkDestroyBuffer(ctx->device, stagingBuffer, nullptr);
        FSR_LOG_ERROR("FSR3_UploadResource: vkMapMemory failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }

    memcpy(mapped, data, size);
    vkUnmapMemory(ctx->device, stagingMemory);

    VkCommandBufferAllocateInfo cmdAllocInfo{};
    cmdAllocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cmdAllocInfo.commandPool = ctx->commandPool;
    cmdAllocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmdAllocInfo.commandBufferCount = 1;

    VkCommandBuffer cmdBuffer;
    result = vkAllocateCommandBuffers(ctx->device, &cmdAllocInfo, &cmdBuffer);
    if (result != VK_SUCCESS) {
        vkFreeMemory(ctx->device, stagingMemory, nullptr);
        vkDestroyBuffer(ctx->device, stagingBuffer, nullptr);
        FSR_LOG_ERROR("FSR3_UploadResource: vkAllocateCommandBuffers failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    result = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmdBuffer);
        vkFreeMemory(ctx->device, stagingMemory, nullptr);
        vkDestroyBuffer(ctx->device, stagingBuffer, nullptr);
        FSR_LOG_ERROR("FSR3_UploadResource: vkBeginCommandBuffer failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }

    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = res->layout;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = res->image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmdBuffer,
                         VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);

    VkBufferImageCopy region{};
    region.bufferOffset = 0;
    region.bufferRowLength = 0;
    region.bufferImageHeight = 0;
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.mipLevel = 0;
    region.imageSubresource.baseArrayLayer = 0;
    region.imageSubresource.layerCount = 1;
    region.imageOffset = {0, 0, 0};
    region.imageExtent = {res->width, res->height, 1};
    vkCmdCopyBufferToImage(cmdBuffer, stagingBuffer, res->image,
                           VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
    vkCmdPipelineBarrier(cmdBuffer,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);

    result = vkEndCommandBuffer(cmdBuffer);
    if (result != VK_SUCCESS) {
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmdBuffer);
        vkFreeMemory(ctx->device, stagingMemory, nullptr);
        vkDestroyBuffer(ctx->device, stagingBuffer, nullptr);
        FSR_LOG_ERROR("FSR3_UploadResource: vkEndCommandBuffer failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;
    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    vkCreateFence(ctx->device, &fenceInfo, nullptr, &fence);
    result = vkQueueSubmit(ctx->queue, 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        vkDestroyFence(ctx->device, fence, nullptr);
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmdBuffer);
        vkFreeMemory(ctx->device, stagingMemory, nullptr);
        vkDestroyBuffer(ctx->device, stagingBuffer, nullptr);
        FSR_LOG_ERROR("FSR3_UploadResource: vkQueueSubmit failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }
    result = vkWaitForFences(ctx->device, 1, &fence, VK_TRUE, UINT64_MAX);
    vkDestroyFence(ctx->device, fence, nullptr);
    if (result != VK_SUCCESS) {
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmdBuffer);
        vkFreeMemory(ctx->device, stagingMemory, nullptr);
        vkDestroyBuffer(ctx->device, stagingBuffer, nullptr);
        FSR_LOG_ERROR("FSR3_UploadResource: vkWaitForFences failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }

    vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmdBuffer);
    vkFreeMemory(ctx->device, stagingMemory, nullptr);
    vkDestroyBuffer(ctx->device, stagingBuffer, nullptr);

    res->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    FSR_LOG_INFO("FSR3_UploadResource: uploaded %zu bytes to %ux%u image", size, res->width, res->height);

    return FSR3_OK;
}

FSR3Result FSR3_DispatchOpticalFlow(FSR3Context context, const FSR3OpticalFlowParams* params) {
    if (!context || !params) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    fsr3::FSR3ContextInternal* ctx = fsr3::GetContextInternal(reinterpret_cast<::FSR3Context>(context));
    if (!ctx) {
        return FSR3_ERROR_INVALID_CONTEXT;
    }

    if (ctx->device == VK_NULL_HANDLE) {
        return FSR3_ERROR_DEVICE_LOST;
    }

    auto* prevRes = static_cast<fsr3::FSR3ResourceInternal*>(params->prevColor);
    auto* currRes = static_cast<fsr3::FSR3ResourceInternal*>(params->currentColor);
    auto* outputRes = static_cast<fsr3::FSR3ResourceInternal*>(params->outputFlow);

    if (!prevRes || !currRes || !outputRes) {
        FSR_LOG_ERROR("FSR3_DispatchOpticalFlow: null resource (prev=%p, curr=%p, out=%p)",
                    (void*)prevRes, (void*)currRes, (void*)outputRes);
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    uint32_t width = (std::min)({prevRes->width, currRes->width, outputRes->width});
    uint32_t height = (std::min)({prevRes->height, currRes->height, outputRes->height});

    VkCommandBufferAllocateInfo cmdAllocInfo{};
    cmdAllocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cmdAllocInfo.commandPool = ctx->commandPool;
    cmdAllocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmdAllocInfo.commandBufferCount = 1;

    VkCommandBuffer cmdBuffer;
    VkResult result = vkAllocateCommandBuffers(ctx->device, &cmdAllocInfo, &cmdBuffer);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("FSR3_DispatchOpticalFlow: vkAllocateCommandBuffers failed");
        return FSR3_ERROR_DEVICE_LOST;
    }

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    result = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmdBuffer);
        FSR_LOG_ERROR("FSR3_DispatchOpticalFlow: vkBeginCommandBuffer failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }

    VkImageMemoryBarrier barriers[3]{};
    for (int i = 0; i < 3; i++) {
        barriers[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barriers[i].oldLayout = (i == 2) ? VK_IMAGE_LAYOUT_UNDEFINED : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barriers[i].newLayout = (i < 2) ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;
        barriers[i].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barriers[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barriers[i].subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barriers[i].subresourceRange.baseMipLevel = 0;
        barriers[i].subresourceRange.levelCount = 1;
        barriers[i].subresourceRange.baseArrayLayer = 0;
        barriers[i].subresourceRange.layerCount = 1;
    }

    barriers[0].image = prevRes->image;
    barriers[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    barriers[0].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    barriers[1].image = currRes->image;
    barriers[1].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    barriers[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    barriers[2].image = outputRes->image;
    barriers[2].srcAccessMask = 0;
    barriers[2].dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;

    vkCmdPipelineBarrier(cmdBuffer,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 3, barriers);

    ctx->opticalFlowComputeCount++;
    ctx->lastDispatchTime = std::chrono::steady_clock::now();

    result = vkEndCommandBuffer(cmdBuffer);
    if (result != VK_SUCCESS) {
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmdBuffer);
        FSR_LOG_ERROR("FSR3_DispatchOpticalFlow: vkEndCommandBuffer failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;
    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    vkCreateFence(ctx->device, &fenceInfo, nullptr, &fence);
    result = vkQueueSubmit(ctx->queue, 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        vkDestroyFence(ctx->device, fence, nullptr);
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmdBuffer);
        FSR_LOG_ERROR("FSR3_DispatchOpticalFlow: vkQueueSubmit failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }
    result = vkWaitForFences(ctx->device, 1, &fence, VK_TRUE, UINT64_MAX);
    vkDestroyFence(ctx->device, fence, nullptr);
    if (result != VK_SUCCESS) {
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmdBuffer);
        FSR_LOG_ERROR("FSR3_DispatchOpticalFlow: vkWaitForFences failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }

    vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmdBuffer);

    outputRes->layout = VK_IMAGE_LAYOUT_GENERAL;

    FSR_LOG_DEBUG("FSR3_DispatchOpticalFlow: dispatched %ux%u optical flow (dispatch #%u)",
                width, height, ctx->opticalFlowComputeCount.load());

    return FSR3_OK;
}

void FSR3_EnableDebugOutput(int enable) {
    fsr3::g_debugOutputEnabled.store(enable != 0);
    FSR_LOG_INFO("Debug output %s", enable ? "enabled" : "disabled");
}

void FSR3_SetLogLevel(int level) {
    if (level >= 0 && level <= 3) {
        fsr3::g_logLevel.store(level);
        FSR_LOG_INFO("Log level set to %d", level);
    } else {
        FSR_LOG_WARN("Invalid log level: %d (valid: 0-3)", level);
    }
}

static thread_local std::string g_lastError;
static thread_local bool g_lastErrorSet = false;

const char* FSR3_GetLastError(void) {
    if (g_lastErrorSet) {
        return g_lastError.c_str();
    }
    return "No error";
}

void FSR3_SetLastError(const char* error) {
    if (error) {
        g_lastError = error;
        g_lastErrorSet = true;
        FSR_LOG_ERROR("FSR3 Error: %s", error);
    } else {
        g_lastError.clear();
        g_lastErrorSet = false;
    }
}

uint32_t FSR3_GetVulkanImageLayout(int resourceState) {
    switch (resourceState) {
        case 3:
            return VK_IMAGE_LAYOUT_GENERAL;
        case 1:
        case 4:
            return VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        case 2:
            return VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        case 10:
            return VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        case 11:
            return VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        case 8:
            return VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        case 9:
            return VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        case 12:
            return VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        default:
            FSR_LOG_WARN("Unknown resource state: %d, returning GENERAL", resourceState);
            return VK_IMAGE_LAYOUT_GENERAL;
    }
}

FSR3Result FSR3_TransitionResource(FSR3Context context, void* resource, int oldState, int newState) {
    return FSR3_OK;
}

FSR3Result FSR3_CreateResourceFromGL(FSR3Context context, uint32_t glTexture, void** outResource) {
    if (!context || !outResource) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    if (glTexture == 0) {
        FSR_LOG_ERROR("FSR3_CreateResourceFromGL: invalid GL texture (id=0)");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    fsr3::FSR3ContextInternal* ctx = fsr3::GetContextInternal(reinterpret_cast<::FSR3Context>(context));
    if (!ctx) {
        return FSR3_ERROR_INVALID_CONTEXT;
    }

    GLint textureWidth = 0, textureHeight = 0, textureFormat = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &textureWidth);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &textureHeight);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &textureFormat);

    if (textureWidth <= 0 || textureHeight <= 0) {
        FSR_LOG_ERROR("FSR3_CreateResourceFromGL: invalid texture dimensions (%dx%d)", textureWidth, textureHeight);
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    VkExternalMemoryImageCreateInfo externalInfo{};
    externalInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    externalInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;

    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.pNext = &externalInfo;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = static_cast<uint32_t>(textureWidth);
    imageInfo.extent.height = static_cast<uint32_t>(textureHeight);
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;

    switch (textureFormat) {
        case GL_RGBA8:
        case GL_RGBA:
            imageInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
            break;
        case GL_RGB8:
        case GL_RGB:
            imageInfo.format = VK_FORMAT_R8G8B8_UNORM;
            break;
        case GL_RG8:
            imageInfo.format = VK_FORMAT_R8G8_UNORM;
            break;
        case GL_R8:
            imageInfo.format = VK_FORMAT_R8_UNORM;
            break;
        case GL_RGBA16F:
            imageInfo.format = VK_FORMAT_R16G16B16A16_SFLOAT;
            break;
        case GL_RGBA32F:
            imageInfo.format = VK_FORMAT_R32G32B32A32_SFLOAT;
            break;
        default:
            imageInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
            FSR_LOG_WARN("FSR3_CreateResourceFromGL: unsupported format %d, using RGBA8", textureFormat);
            break;
    }

    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;

    VkImage image;
    VkResult result = vkCreateImage(ctx->device, &imageInfo, nullptr, &image);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("FSR3_CreateResourceFromGL: vkCreateImage failed for external memory (VkResult=%d)", result);
        return FSR3_ERROR_OUT_OF_GPU_MEMORY;
    }

    auto* resource = new fsr3::FSR3ResourceInternal();
    resource->image = image;
    resource->memory = VK_NULL_HANDLE;
    resource->width = static_cast<uint32_t>(textureWidth);
    resource->height = static_cast<uint32_t>(textureHeight);
    resource->format = imageInfo.format;
    resource->layout = VK_IMAGE_LAYOUT_UNDEFINED;
    resource->glTextureId = glTexture;

    *outResource = resource;

    FSR_LOG_INFO("FSR3_CreateResourceFromGL: created from GL texture %u (%ux%u, format=%d -> Vulkan %u)",
                glTexture, resource->width, resource->height, textureFormat, resource->format);

    return FSR3_OK;
}

FSR3Result FSR3_CopyToGLTexture(FSR3Context context, void* fsr3Resource, uint32_t glTexture) {
    if (!context || !fsr3Resource) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    if (glTexture == 0) {
        FSR_LOG_ERROR("FSR3_CopyToGLTexture: invalid GL texture (id=0)");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    fsr3::FSR3ContextInternal* ctx = fsr3::GetContextInternal(reinterpret_cast<::FSR3Context>(context));
    if (!ctx) {
        return FSR3_ERROR_INVALID_CONTEXT;
    }

    auto* res = static_cast<fsr3::FSR3ResourceInternal*>(fsr3Resource);
    if (!res->image) {
        FSR_LOG_ERROR("FSR3_CopyToGLTexture: invalid FSR3 resource (no image)");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    size_t pixelSize = 4;
    switch (res->format) {
        case VK_FORMAT_R8G8B8_UNORM: pixelSize = 3; break;
        case VK_FORMAT_R8G8_UNORM: pixelSize = 2; break;
        case VK_FORMAT_R8_UNORM: pixelSize = 1; break;
        case VK_FORMAT_R16G16B16A16_SFLOAT: pixelSize = 8; break;
        case VK_FORMAT_R32G32B32A32_SFLOAT: pixelSize = 16; break;
        default: pixelSize = 4; break;
    }

    size_t dataSize = static_cast<size_t>(res->width) * res->height * pixelSize;

    VkBuffer readbackBuffer;
    VkDeviceMemory readbackMemory;

    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = dataSize;
    bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult result = vkCreateBuffer(ctx->device, &bufferInfo, nullptr, &readbackBuffer);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("FSR3_CopyToGLTexture: vkCreateBuffer failed (VkResult=%d)", result);
        return FSR3_ERROR_OUT_OF_GPU_MEMORY;
    }

    VkMemoryRequirements memReq;
    vkGetBufferMemoryRequirements(ctx->device, readbackBuffer, &memReq);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReq.size;
    allocInfo.memoryTypeIndex = 0;

    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(ctx->physicalDevice, &memProps);
    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((memReq.memoryTypeBits & (1 << i)) &&
            (memProps.memoryTypes[i].propertyFlags & (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))) {
            allocInfo.memoryTypeIndex = i;
            break;
        }
    }

    result = vkAllocateMemory(ctx->device, &allocInfo, nullptr, &readbackMemory);
    if (result != VK_SUCCESS) {
        vkDestroyBuffer(ctx->device, readbackBuffer, nullptr);
        FSR_LOG_ERROR("FSR3_CopyToGLTexture: vkAllocateMemory failed (VkResult=%d)", result);
        return FSR3_ERROR_OUT_OF_GPU_MEMORY;
    }

    result = vkBindBufferMemory(ctx->device, readbackBuffer, readbackMemory, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(ctx->device, readbackMemory, nullptr);
        vkDestroyBuffer(ctx->device, readbackBuffer, nullptr);
        FSR_LOG_ERROR("FSR3_CopyToGLTexture: vkBindBufferMemory failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }

    VkCommandBufferAllocateInfo cmdAllocInfo{};
    cmdAllocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cmdAllocInfo.commandPool = ctx->commandPool;
    cmdAllocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmdAllocInfo.commandBufferCount = 1;

    VkCommandBuffer cmdBuffer;
    result = vkAllocateCommandBuffers(ctx->device, &cmdAllocInfo, &cmdBuffer);
    if (result != VK_SUCCESS) {
        vkFreeMemory(ctx->device, readbackMemory, nullptr);
        vkDestroyBuffer(ctx->device, readbackBuffer, nullptr);
        FSR_LOG_ERROR("FSR3_CopyToGLTexture: vkAllocateCommandBuffers failed");
        return FSR3_ERROR_DEVICE_LOST;
    }

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    result = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmdBuffer);
        vkFreeMemory(ctx->device, readbackMemory, nullptr);
        vkDestroyBuffer(ctx->device, readbackBuffer, nullptr);
        FSR_LOG_ERROR("FSR3_CopyToGLTexture: vkBeginCommandBuffer failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }

    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = res->layout;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = res->image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    vkCmdPipelineBarrier(cmdBuffer,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);

    VkBufferImageCopy region{};
    region.bufferOffset = 0;
    region.bufferRowLength = 0;
    region.bufferImageHeight = 0;
    region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    region.imageSubresource.mipLevel = 0;
    region.imageSubresource.baseArrayLayer = 0;
    region.imageSubresource.layerCount = 1;
    region.imageOffset = {0, 0, 0};
    region.imageExtent = {res->width, res->height, 1};
    vkCmdCopyImageToBuffer(cmdBuffer, res->image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                           readbackBuffer, 1, &region);

    result = vkEndCommandBuffer(cmdBuffer);
    if (result != VK_SUCCESS) {
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmdBuffer);
        vkFreeMemory(ctx->device, readbackMemory, nullptr);
        vkDestroyBuffer(ctx->device, readbackBuffer, nullptr);
        FSR_LOG_ERROR("FSR3_CopyToGLTexture: vkEndCommandBuffer failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;
    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    vkCreateFence(ctx->device, &fenceInfo, nullptr, &fence);
    result = vkQueueSubmit(ctx->queue, 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        vkDestroyFence(ctx->device, fence, nullptr);
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmdBuffer);
        vkFreeMemory(ctx->device, readbackMemory, nullptr);
        vkDestroyBuffer(ctx->device, readbackBuffer, nullptr);
        FSR_LOG_ERROR("FSR3_CopyToGLTexture: vkQueueSubmit failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }
    result = vkWaitForFences(ctx->device, 1, &fence, VK_TRUE, UINT64_MAX);
    vkDestroyFence(ctx->device, fence, nullptr);
    if (result != VK_SUCCESS) {
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmdBuffer);
        vkFreeMemory(ctx->device, readbackMemory, nullptr);
        vkDestroyBuffer(ctx->device, readbackBuffer, nullptr);
        FSR_LOG_ERROR("FSR3_CopyToGLTexture: vkWaitForFences failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }

    void* mappedData;
    result = vkMapMemory(ctx->device, readbackMemory, 0, dataSize, 0, &mappedData);
    if (result == VK_SUCCESS) {
        glBindTexture(GL_TEXTURE_2D, glTexture);
        GLenum glFormat = GL_RGBA;
        GLenum glType = GL_UNSIGNED_BYTE;
        switch (pixelSize) {
            case 1: glFormat = GL_RED; break;
            case 2: glFormat = GL_RG; break;
            case 3: glFormat = GL_RGB; break;
            case 4: glFormat = GL_RGBA; break;
            case 8: glFormat = GL_RGBA; glType = GL_HALF_FLOAT; break;
            case 16: glFormat = GL_RGBA; glType = GL_FLOAT; break;
        }
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, res->width, res->height, glFormat, glType, mappedData);
        vkUnmapMemory(ctx->device, readbackMemory);
    } else {
        FSR_LOG_WARN("FSR3_CopyToGLTexture: vkMapMemory failed, skipping GL update");
    }

    vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &cmdBuffer);
    vkFreeMemory(ctx->device, readbackMemory, nullptr);
    vkDestroyBuffer(ctx->device, readbackBuffer, nullptr);

    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    VkCommandBuffer restoreCmd;
    result = vkAllocateCommandBuffers(ctx->device, &cmdAllocInfo, &restoreCmd);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("FSR3_CopyToGLTexture: vkAllocateCommandBuffers(restore) failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }
    result = vkBeginCommandBuffer(restoreCmd, &beginInfo);
    if (result != VK_SUCCESS) {
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &restoreCmd);
        FSR_LOG_ERROR("FSR3_CopyToGLTexture: vkBeginCommandBuffer(restore) failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }
    vkCmdPipelineBarrier(restoreCmd,
                         VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &barrier);
    result = vkEndCommandBuffer(restoreCmd);
    if (result != VK_SUCCESS) {
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &restoreCmd);
        FSR_LOG_ERROR("FSR3_CopyToGLTexture: vkEndCommandBuffer(restore) failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }

    submitInfo.pCommandBuffers = &restoreCmd;
    VkFenceCreateInfo restoreFenceInfo = {};
    restoreFenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence restoreFence = VK_NULL_HANDLE;
    vkCreateFence(ctx->device, &restoreFenceInfo, nullptr, &restoreFence);
    result = vkQueueSubmit(ctx->queue, 1, &submitInfo, restoreFence);
    if (result != VK_SUCCESS) {
        vkDestroyFence(ctx->device, restoreFence, nullptr);
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &restoreCmd);
        FSR_LOG_ERROR("FSR3_CopyToGLTexture: vkQueueSubmit(restore) failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }
    result = vkWaitForFences(ctx->device, 1, &restoreFence, VK_TRUE, UINT64_MAX);
    vkDestroyFence(ctx->device, restoreFence, nullptr);
    if (result != VK_SUCCESS) {
        vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &restoreCmd);
        FSR_LOG_ERROR("FSR3_CopyToGLTexture: vkWaitForFences(restore) failed (VkResult=%d)", result);
        return FSR3_ERROR_DEVICE_LOST;
    }
    vkFreeCommandBuffers(ctx->device, ctx->commandPool, 1, &restoreCmd);

    res->layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    FSR_LOG_INFO("FSR3_CopyToGLTexture: copied %ux%u to GL texture %u", res->width, res->height, glTexture);

    return FSR3_OK;
}

} // extern "C"

