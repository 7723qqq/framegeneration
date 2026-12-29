#include <jni.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <mutex>
#ifdef FSR4_VULKAN_BACKEND
#include "../fsr3_zerocopy_impl.h"
#endif
#include "fsr4_context.h"

#ifdef FSR4_VULKAN_BACKEND
#include <vulkan/vulkan.h>
#include "fsr4_vulkan_adapter.h"
#include "fsr4_vulkan_backend.h"
#include "fsr4_hardware_detection.h"
#include "fsr4_inference_profiler.h"
#endif

#define LOG_ERROR(fmt, ...) printf("[FSR4 JNI ERROR] " fmt "\n", ##__VA_ARGS__)
#define LOG_INFO(fmt, ...) printf("[FSR4 JNI INFO] " fmt "\n", ##__VA_ARGS__)

static fsr4::FSR4Context* g_legacyFsr4Context = nullptr;
static fsr4::FSR4Context* g_fsr4VulkanContext = nullptr;
static std::mutex g_fsr4Mutex;

#ifdef FSR4_VULKAN_BACKEND
static std::unique_ptr<fsr4::vulkan::VulkanBackendImpl> g_vulkanBackend;
static std::unique_ptr<fsr4::vulkan::FSRInferenceProfiler> g_inferenceProfiler;
#endif

namespace fsr4 {
bool DispatchIntegratedVulkanContext(const DispatchParams& params) {
#ifdef FSR4_VULKAN_BACKEND
    std::lock_guard<std::mutex> lock(g_fsr4Mutex);
    if (g_fsr4VulkanContext == nullptr) {
        LOG_ERROR("[DispatchIntegratedVulkanContext] FSR4 context is not initialized");
        return false;
    }
    return g_fsr4VulkanContext->dispatch(params);
#else
    (void)params;
    return false;
#endif
}
}

#ifdef FSR4_VULKAN_BACKEND
static bool InitializeIntegratedFSR4(uint32_t renderWidth, uint32_t renderHeight,
        uint32_t displayWidth, uint32_t displayHeight) {
    std::lock_guard<std::mutex> lock(g_fsr4Mutex);
    if (g_fsr4VulkanContext != nullptr && g_vulkanBackend != nullptr) {
        return true;
    }

    auto& resources = framegen::zerocopy::GetZeroCopyResources();
    if (!resources.initialized || resources.device == VK_NULL_HANDLE
            || resources.physicalDevice == VK_NULL_HANDLE || resources.queue == VK_NULL_HANDLE
            || resources.commandPool == VK_NULL_HANDLE) {
        LOG_ERROR("[InitializeIntegratedFSR4] Zero-copy Vulkan resources are not ready");
        return false;
    }

    if (g_fsr4VulkanContext != nullptr) {
        fsr4::FSR4Factory::destroyContext(g_fsr4VulkanContext);
        g_fsr4VulkanContext = nullptr;
    }
    if (g_vulkanBackend != nullptr) {
        g_vulkanBackend->shutdown();
        g_vulkanBackend.reset();
    }

    g_vulkanBackend = std::make_unique<fsr4::vulkan::VulkanBackendImpl>();
    if (!g_vulkanBackend->initializeRaw(resources.device, resources.physicalDevice,
            resources.queue, resources.queueFamilyIndex, resources.commandPool)) {
        LOG_ERROR("[InitializeIntegratedFSR4] Vulkan backend initialization failed");
        g_vulkanBackend.reset();
        return false;
    }
    if (!g_vulkanBackend->loadShaders(g_vulkanBackend->useFP8Model, 1)
            || !g_vulkanBackend->createPipelines()
            || g_vulkanBackend->m_mlSrPipeline == VK_NULL_HANDLE) {
        LOG_ERROR("[InitializeIntegratedFSR4] FSR4 shader/pipeline initialization failed");
        g_vulkanBackend->shutdown();
        g_vulkanBackend.reset();
        return false;
    }

    fsr4::CreateParams params = {};
    params.maxRenderWidth = renderWidth;
    params.maxRenderHeight = renderHeight;
    params.displayWidth = displayWidth;
    params.displayHeight = displayHeight;
    params.vkDevice = resources.device;
    params.vkPhysicalDevice = resources.physicalDevice;
    params.vkQueue = resources.queue;
    params.vkQueueFamilyIndex = resources.queueFamilyIndex;
    params.vkCommandPool = resources.commandPool;
    params.vkBackend = g_vulkanBackend.get();
    g_fsr4VulkanContext = fsr4::FSR4Factory::createContext(params);
    if (g_fsr4VulkanContext == nullptr) {
        LOG_ERROR("[InitializeIntegratedFSR4] FSR4 context creation failed");
        g_vulkanBackend->shutdown();
        g_vulkanBackend.reset();
        return false;
    }
    LOG_INFO("[InitializeIntegratedFSR4] FSR4 zero-copy context ready: %ux%u -> %ux%u",
             renderWidth, renderHeight, displayWidth, displayHeight);
    return true;
}

static bool CleanupIntegratedFSR4() {
    std::lock_guard<std::mutex> lock(g_fsr4Mutex);
    if (g_fsr4VulkanContext != nullptr) {
        fsr4::FSR4Factory::destroyContext(g_fsr4VulkanContext);
        g_fsr4VulkanContext = nullptr;
    }
    if (g_vulkanBackend != nullptr) {
        g_vulkanBackend->shutdown();
        g_vulkanBackend.reset();
    }
    return g_fsr4VulkanContext == nullptr && g_vulkanBackend == nullptr;
}
#endif

extern "C" {

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr4_FSR4Context_nativeCreateContext(
    JNIEnv* env, jobject thiz,
    jint maxRenderWidth, jint maxRenderHeight,
    jint displayWidth, jint displayHeight,
    jint flags, jlong devicePtr)
{
    if (!env) return 0;
    std::lock_guard<std::mutex> lock(g_fsr4Mutex);
    constexpr jint MAX_DIMENSION = 16384;
    if (maxRenderWidth <= 0 || maxRenderHeight <= 0 || displayWidth <= 0 || displayHeight <= 0 ||
        maxRenderWidth > MAX_DIMENSION || maxRenderHeight > MAX_DIMENSION ||
        displayWidth > MAX_DIMENSION || displayHeight > MAX_DIMENSION) {
        LOG_ERROR("[nativeCreateContext] Invalid dimensions: maxRender=%dx%d, display=%dx%d (max=%d)",
                  maxRenderWidth, maxRenderHeight, displayWidth, displayHeight, MAX_DIMENSION);
        return 0;
    }

    fsr4::CreateParams params;
    params.maxRenderWidth = static_cast<uint32_t>(maxRenderWidth);
    params.maxRenderHeight = static_cast<uint32_t>(maxRenderHeight);
    params.displayWidth = static_cast<uint32_t>(displayWidth);
    params.displayHeight = static_cast<uint32_t>(displayHeight);
    params.flags = static_cast<fsr4::Flags>(flags);
    params.device = reinterpret_cast<void*>(devicePtr);

    fsr4::FSR4Context* context = fsr4::FSR4Factory::createContext(params);
    if (!context) {
        LOG_ERROR("[nativeCreateContext] Failed to create FSR4 context");
        return 0;
    }

    return reinterpret_cast<jlong>(context);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr4_FSR4Context_nativeDestroyContext(
    JNIEnv* env, jobject thiz, jlong contextPtr)
{
    if (!env) return;
    std::lock_guard<std::mutex> lock(g_fsr4Mutex);
    if (contextPtr == 0) return;

    fsr4::FSR4Context* context = reinterpret_cast<fsr4::FSR4Context*>(contextPtr);
    if (context == g_legacyFsr4Context) {
        g_legacyFsr4Context = nullptr;
    }
    if (context == g_fsr4VulkanContext) {
        g_fsr4VulkanContext = nullptr;
    }
    fsr4::FSR4Factory::destroyContext(context);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr4_FSR4Context_nativeDispatch(
    JNIEnv* env, jobject thiz, jlong contextPtr,
    jlong commandList,
    jlong colorTexture, jlong depthTexture,
    jlong motionVectorsTexture, jlong exposureTexture,
    jlong reactiveMaskTexture, jlong transparencyMaskTexture,
    jlong outputTexture,
    jfloat jitterX, jfloat jitterY,
    jfloat motionVectorScaleX, jfloat motionVectorScaleY,
    jint renderWidth, jint renderHeight,
    jboolean enableSharpening, jfloat sharpness,
    jfloat frameTimeDelta, jfloat preExposure, jboolean reset,
    jfloat cameraNear, jfloat cameraFar, jfloat cameraFovVertical,
    jfloat viewSpaceToMetersFactor, jint flags)
{
    if (!env) return JNI_FALSE;
    std::lock_guard<std::mutex> lock(g_fsr4Mutex);
    if (contextPtr == 0) return JNI_FALSE;

    constexpr jint MAX_DIMENSION = 16384;
    if (renderWidth <= 0 || renderHeight <= 0 || renderWidth > MAX_DIMENSION || renderHeight > MAX_DIMENSION) {
        LOG_ERROR("[nativeDispatch] Invalid render dimensions: %dx%d (max=%d)", renderWidth, renderHeight, MAX_DIMENSION);
        return JNI_FALSE;
    }

    fsr4::FSR4Context* context = reinterpret_cast<fsr4::FSR4Context*>(contextPtr);

    fsr4::DispatchParams params;
    params.commandList = reinterpret_cast<void*>(commandList);
    params.colorTexture = reinterpret_cast<void*>(colorTexture);
    params.depthTexture = reinterpret_cast<void*>(depthTexture);
    params.motionVectorsTexture = reinterpret_cast<void*>(motionVectorsTexture);
    params.exposureTexture = reinterpret_cast<void*>(exposureTexture);
    params.reactiveMaskTexture = reinterpret_cast<void*>(reactiveMaskTexture);
    params.transparencyMaskTexture = reinterpret_cast<void*>(transparencyMaskTexture);
    params.outputTexture = reinterpret_cast<void*>(outputTexture);
    params.jitterX = jitterX;
    params.jitterY = jitterY;
    params.motionVectorScaleX = motionVectorScaleX;
    params.motionVectorScaleY = motionVectorScaleY;
    params.renderWidth = static_cast<uint32_t>(renderWidth);
    params.renderHeight = static_cast<uint32_t>(renderHeight);
    params.enableSharpening = enableSharpening == JNI_TRUE;
    params.sharpness = sharpness;
    params.frameTimeDelta = frameTimeDelta;
    params.preExposure = preExposure;
    params.reset = reset == JNI_TRUE;
    params.cameraNear = cameraNear;
    params.cameraFar = cameraFar;
    params.cameraFovVertical = cameraFovVertical;
    params.viewSpaceToMetersFactor = viewSpaceToMetersFactor;
    params.flags = static_cast<fsr4::Flags>(flags);

    return context->dispatch(params) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr4_FSR4Context_nativeLoadModel(
    JNIEnv* env, jobject thiz, jlong contextPtr, jstring modelPath)
{
    if (!env) return JNI_FALSE;
    std::lock_guard<std::mutex> lock(g_fsr4Mutex);
    if (contextPtr == 0 || modelPath == nullptr) return JNI_FALSE;

    if (env->ExceptionCheck()) {
        LOG_ERROR("[nativeLoadModel] Pending exception on entry, returning false");
        return JNI_FALSE;
    }

    fsr4::FSR4Context* context = reinterpret_cast<fsr4::FSR4Context*>(contextPtr);
    const char* path = env->GetStringUTFChars(modelPath, nullptr);
    
    if (env->ExceptionCheck() || !path) {
        LOG_ERROR("[nativeLoadModel] Failed to get model path string");
        if (path) env->ReleaseStringUTFChars(modelPath, path);
        return JNI_FALSE;
    }
    
    bool result = context->loadModel(path);
    
    env->ReleaseStringUTFChars(modelPath, path);
    return result ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr4_FSR4Context_nativeGetJitterOffset(
    JNIEnv* env, jobject thiz, jlong contextPtr, jint index)
{
    if (!env) return nullptr;
    float jitter[2] = {0.0f, 0.0f};

    if (contextPtr != 0) {
        fsr4::FSR4Context* context = reinterpret_cast<fsr4::FSR4Context*>(contextPtr);
        uint32_t renderWidth = context->getRenderWidth();
        uint32_t displayWidth = context->getDisplayWidth();
        if (renderWidth == 0) renderWidth = 1920;
        if (displayWidth == 0) displayWidth = 3840;
        int32_t phaseCount = fsr4::FSR4Context::getJitterPhaseCount(renderWidth, displayWidth);
        fsr4::FSR4Context::getJitterOffset(jitter[0], jitter[1], index, phaseCount);
    }

    jfloatArray result = env->NewFloatArray(2);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        LOG_ERROR("nativeGetJitterOffset: NewFloatArray exception");
        return nullptr;
    }
    if (result != nullptr) {
        env->SetFloatArrayRegion(result, 0, 2, jitter);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            LOG_ERROR("nativeGetJitterOffset: SetFloatArrayRegion exception");
            return nullptr;
        }
    }
    return result;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr4_FSR4Context_nativeIsSupported(
    JNIEnv* env, jclass clazz)
{
    if (!env) return JNI_FALSE;
    return fsr4::FSR4Context::isSupported(nullptr) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr4_FSR4Context_nativeGetVersionString(
    JNIEnv* env, jclass clazz)
{
    if (!env) return nullptr;
    const char* version = fsr4::FSR4Context::getVersionString();
    jstring result = env->NewStringUTF(version != nullptr ? version : "FSR 4.1.0");
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        LOG_ERROR("nativeGetVersionString: NewStringUTF exception");
        return nullptr;
    }
    if (!result) {
        LOG_ERROR("nativeGetVersionString: NewStringUTF failed");
        return nullptr;
    }
    return result;
}

JNIEXPORT jfloat JNICALL Java_com_framegeneration_fsr4_FSR4Context_nativeGetUpscaleRatio(
    JNIEnv* env, jclass clazz, jint qualityMode)
{
    if (!env) return 1.0f;
    return fsr4::FSR4Context::getUpscaleRatio(static_cast<fsr4::QualityMode>(qualityMode));
}

JNIEXPORT jintArray JNICALL Java_com_framegeneration_fsr4_FSR4Context_nativeGetRenderResolution(
    JNIEnv* env, jclass clazz, jint displayWidth, jint displayHeight, jint qualityMode)
{
    if (!env) return nullptr;
    uint32_t renderWidth = 0;
    uint32_t renderHeight = 0;

    fsr4::FSR4Context::getRenderResolution(renderWidth, renderHeight,
                                            static_cast<uint32_t>(displayWidth),
                                            static_cast<uint32_t>(displayHeight),
                                            static_cast<fsr4::QualityMode>(qualityMode));

    jint resolution[2] = {static_cast<jint>(renderWidth), static_cast<jint>(renderHeight)};
    jintArray result = env->NewIntArray(2);
    if (env->ExceptionCheck()) {
        env->ExceptionClear();
        LOG_ERROR("nativeGetRenderResolution: NewIntArray exception");
        return nullptr;
    }
    if (result != nullptr) {
        env->SetIntArrayRegion(result, 0, 2, resolution);
        if (env->ExceptionCheck()) {
            env->ExceptionClear();
            LOG_ERROR("nativeGetRenderResolution: SetIntArrayRegion exception");
            return nullptr;
        }
    }
    return result;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr4_FSR4Context_nativeGetJitterPhaseCount(
    JNIEnv* env, jclass clazz, jint renderWidth, jint displayWidth)
{
    if (!env) return 0;
    return fsr4::FSR4Context::getJitterPhaseCount(renderWidth, displayWidth);
}

#ifdef FSR4_VULKAN_BACKEND

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr4_FSR4Context_nativeCreateVulkanContext(
    JNIEnv* env, jobject thiz,
    jint maxRenderWidth, jint maxRenderHeight,
    jint displayWidth, jint displayHeight,
    jint flags,
    jlong vkDevice, jlong vkPhysicalDevice,
    jlong vkQueue, jint vkQueueFamilyIndex,
    jlong vkCommandPool)
{
    if (!env) return 0;
    std::lock_guard<std::mutex> lock(g_fsr4Mutex);
    VkDevice device = reinterpret_cast<VkDevice>(static_cast<uintptr_t>(vkDevice));
    VkPhysicalDevice physicalDevice = reinterpret_cast<VkPhysicalDevice>(static_cast<uintptr_t>(vkPhysicalDevice));
    VkQueue queue = reinterpret_cast<VkQueue>(static_cast<uintptr_t>(vkQueue));
    VkCommandPool commandPool = reinterpret_cast<VkCommandPool>(static_cast<uintptr_t>(vkCommandPool));

    if (device == VK_NULL_HANDLE || physicalDevice == VK_NULL_HANDLE) {
        LOG_ERROR("[nativeCreateVulkanContext] Invalid Vulkan device handles");
        return 0;
    }

    if (queue == VK_NULL_HANDLE) {
        LOG_ERROR("[nativeCreateVulkanContext] Invalid Vulkan queue");
        return 0;
    }

    constexpr jint MAX_DIMENSION = 16384;
    if (maxRenderWidth <= 0 || maxRenderHeight <= 0 || displayWidth <= 0 || displayHeight <= 0 ||
        maxRenderWidth > MAX_DIMENSION || maxRenderHeight > MAX_DIMENSION ||
        displayWidth > MAX_DIMENSION || displayHeight > MAX_DIMENSION) {
        LOG_ERROR("[nativeCreateVulkanContext] Invalid dimensions: maxRender=%dx%d, display=%dx%d (max=%d)",
                  maxRenderWidth, maxRenderHeight, displayWidth, displayHeight, MAX_DIMENSION);
        return 0;
    }

    fsr4::CreateParams params;
    params.maxRenderWidth = static_cast<uint32_t>(maxRenderWidth);
    params.maxRenderHeight = static_cast<uint32_t>(maxRenderHeight);
    params.displayWidth = static_cast<uint32_t>(displayWidth);
    params.displayHeight = static_cast<uint32_t>(displayHeight);
    params.flags = static_cast<fsr4::Flags>(flags);
    params.vkDevice = device;
    params.vkPhysicalDevice = physicalDevice;
    params.vkQueue = queue;
    params.vkQueueFamilyIndex = static_cast<uint32_t>(vkQueueFamilyIndex);
    params.vkCommandPool = commandPool;
    params.vkBackend = g_vulkanBackend.get();

    fsr4::FSR4Context* context = fsr4::FSR4Factory::createContext(params);
    if (!context) {
        LOG_ERROR("[nativeCreateVulkanContext] Failed to create Vulkan FSR4 context");
        return 0;
    }

    LOG_INFO("[nativeCreateVulkanContext] Vulkan FSR4 context created: %ux%u -> %ux%u",
             maxRenderWidth, maxRenderHeight, displayWidth, displayHeight);

    return reinterpret_cast<jlong>(context);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr4_FSR4Context_nativeDispatchVulkan(
    JNIEnv* env, jobject thiz, jlong contextPtr,
    jlong vkCommandBuffer,
    jlong vkColorImage, jlong vkDepthImage,
    jlong vkMotionVectorImage,
    jlong vkOutputImage,
    jfloat jitterX, jfloat jitterY,
    jfloat motionVectorScaleX, jfloat motionVectorScaleY,
    jint renderWidth, jint renderHeight,
    jboolean enableSharpening, jfloat sharpness,
    jfloat frameTimeDelta, jfloat preExposure, jboolean reset,
    jfloat cameraNear, jfloat cameraFar, jfloat cameraFovVertical,
    jfloat viewSpaceToMetersFactor, jint flags)
{
    if (!env) return JNI_FALSE;
    std::lock_guard<std::mutex> lock(g_fsr4Mutex);
    if (contextPtr == 0) return JNI_FALSE;

    constexpr jint MAX_DIMENSION = 16384;
    if (renderWidth <= 0 || renderHeight <= 0 || renderWidth > MAX_DIMENSION || renderHeight > MAX_DIMENSION) {
        LOG_ERROR("[nativeDispatchVulkan] Invalid render dimensions: %dx%d (max=%d)", renderWidth, renderHeight, MAX_DIMENSION);
        return JNI_FALSE;
    }

    fsr4::FSR4Context* context = reinterpret_cast<fsr4::FSR4Context*>(contextPtr);

    fsr4::DispatchParams params;
    params.vkCommandBuffer = reinterpret_cast<VkCommandBuffer>(static_cast<uintptr_t>(vkCommandBuffer));
    params.vkColorImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(vkColorImage));
    params.vkDepthImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(vkDepthImage));
    params.vkMotionVectorImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(vkMotionVectorImage));
    params.vkOutputImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(vkOutputImage));
    params.jitterX = jitterX;
    params.jitterY = jitterY;
    params.motionVectorScaleX = motionVectorScaleX;
    params.motionVectorScaleY = motionVectorScaleY;
    params.renderWidth = static_cast<uint32_t>(renderWidth);
    params.renderHeight = static_cast<uint32_t>(renderHeight);
    params.enableSharpening = enableSharpening == JNI_TRUE;
    params.sharpness = sharpness;
    params.frameTimeDelta = frameTimeDelta;
    params.preExposure = preExposure;
    params.reset = reset == JNI_TRUE;
    params.cameraNear = cameraNear;
    params.cameraFar = cameraFar;
    params.cameraFovVertical = cameraFovVertical;
    params.viewSpaceToMetersFactor = viewSpaceToMetersFactor;
    params.flags = static_cast<fsr4::Flags>(flags);

    return context->dispatch(params) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInit__JJ(
    JNIEnv* env, jclass clazz,
    jlong vkDevice, jlong vkPhysicalDevice,
    jlong vkQueue, jint vkQueueFamilyIndex,
    jlong vkCommandPool)
{
    if (!env) return JNI_FALSE;
    std::lock_guard<std::mutex> lock(g_fsr4Mutex);
    VkDevice device = reinterpret_cast<VkDevice>(static_cast<uintptr_t>(vkDevice));
    VkPhysicalDevice physicalDevice = reinterpret_cast<VkPhysicalDevice>(static_cast<uintptr_t>(vkPhysicalDevice));
    VkQueue queue = reinterpret_cast<VkQueue>(static_cast<uintptr_t>(vkQueue));
    VkCommandPool commandPool = reinterpret_cast<VkCommandPool>(static_cast<uintptr_t>(vkCommandPool));

    if (device == VK_NULL_HANDLE || physicalDevice == VK_NULL_HANDLE) {
        LOG_ERROR("[nativeInitializeVulkanBackend] Invalid device handles");
        return JNI_FALSE;
    }

    if (g_vulkanBackend) {
        g_vulkanBackend->shutdown();
        g_vulkanBackend.reset();
    }

    g_vulkanBackend = std::make_unique<fsr4::vulkan::VulkanBackendImpl>();
    if (!g_vulkanBackend->initializeRaw(device, physicalDevice, queue,
                                         static_cast<uint32_t>(vkQueueFamilyIndex),
                                         commandPool)) {
        LOG_ERROR("[nativeInitializeVulkanBackend] Failed to initialize Vulkan backend");
        g_vulkanBackend.reset();
        return JNI_FALSE;
    }

    if (g_inferenceProfiler) {
        g_inferenceProfiler.reset();
    }
    g_inferenceProfiler = std::make_unique<fsr4::vulkan::FSRInferenceProfiler>();
    if (!g_inferenceProfiler->initialize(device, physicalDevice, 2)) {
        LOG_ERROR("[nativeInitializeVulkanBackend] Failed to initialize inference profiler");
        g_inferenceProfiler.reset();
    }

    LOG_INFO("[nativeInitializeVulkanBackend] Vulkan backend initialized successfully");
    return JNI_TRUE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr4_FSR4Context_nativeDestroyVulkanBackend(
    JNIEnv* env, jclass clazz)
{
    if (!env) return;
    std::lock_guard<std::mutex> lock(g_fsr4Mutex);
    if (g_inferenceProfiler) {
        g_inferenceProfiler.reset();
    }

    if (g_vulkanBackend) {
        g_vulkanBackend->shutdown();
        g_vulkanBackend.reset();
    }

    LOG_INFO("[nativeDestroyVulkanBackend] Vulkan backend destroyed");
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDetectHardware__(
    JNIEnv* env, jclass clazz, jlong vkPhysicalDevice)
{
    if (!env) return static_cast<jint>(fsr4::vulkan::FSRHardwareTier::FALLBACK);
    std::lock_guard<std::mutex> lock(g_fsr4Mutex);
    VkPhysicalDevice physicalDevice = reinterpret_cast<VkPhysicalDevice>(static_cast<uintptr_t>(vkPhysicalDevice));
    if (physicalDevice == VK_NULL_HANDLE) {
        return static_cast<jint>(fsr4::vulkan::FSRHardwareTier::FALLBACK);
    }

    fsr4::vulkan::FSRHardwareInfo info = fsr4::vulkan::detectFSR4Support(physicalDevice);
    return static_cast<jint>(info.tier);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInitializeFSR4ZeroCopy(
    JNIEnv* env, jclass clazz, jint renderWidth, jint renderHeight,
    jint displayWidth, jint displayHeight) {
    (void)clazz;
    if (!env || env->ExceptionCheck()) return JNI_FALSE;
    if (renderWidth <= 0 || renderHeight <= 0 || displayWidth <= 0 || displayHeight <= 0) {
        LOG_ERROR("[nativeInitializeFSR4ZeroCopy] Invalid dimensions");
        return JNI_FALSE;
    }
    bool result = InitializeIntegratedFSR4(
        static_cast<uint32_t>(renderWidth), static_cast<uint32_t>(renderHeight),
        static_cast<uint32_t>(displayWidth), static_cast<uint32_t>(displayHeight));
    return env->ExceptionCheck() ? JNI_FALSE : (result ? JNI_TRUE : JNI_FALSE);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCleanupFSR4ZeroCopy(
    JNIEnv* env, jclass clazz) {
    (void)clazz;
    if (!env || env->ExceptionCheck()) return JNI_FALSE;
    bool result = CleanupIntegratedFSR4();
    return env->ExceptionCheck() ? JNI_FALSE : (result ? JNI_TRUE : JNI_FALSE);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR4ZeroCopy(
    JNIEnv* env, jclass clazz,
    jlong colorTex, jlong depthTex, jlong motionTex, jlong reactiveTex,
    jlong transparencyTex, jlong outputTex, jint reactiveGlTexture,
    jint transparencyGlTexture, jfloat jitterX, jfloat jitterY,
    jfloat motionScaleX, jfloat motionScaleY, jfloat sharpness,
    jfloat deltaTimeMs, jboolean reset, jfloat preExposure,
    jfloat cameraNear, jfloat cameraFar, jfloat cameraFovRadians,
    jlong frameIndex) {
    (void)clazz;
    if (!env || env->ExceptionCheck()) return JNI_FALSE;
    if (colorTex == 0 || depthTex == 0 || motionTex == 0 || reactiveTex == 0
            || transparencyTex == 0 || outputTex == 0 || motionScaleX == 0.0f
            || motionScaleY == 0.0f || deltaTimeMs < 0.0f || preExposure <= 0.0f
            || cameraNear <= 0.0f || cameraFar <= cameraNear
            || cameraFovRadians <= 0.0f || cameraFovRadians >= 3.14159265358979323846f
            || frameIndex < 0) {
        LOG_ERROR("[dispatchFSR4ZeroCopy] Invalid frame description");
        return JNI_FALSE;
    }

    auto& resources = framegen::zerocopy::GetZeroCopyResources();
    auto toVkImage = [](jlong handle) {
        return reinterpret_cast<VkImage>(static_cast<uintptr_t>(handle));
    };
    framegen::zerocopy::FSR4ZeroCopyDispatch fsr4Dispatch = {};
    fsr4Dispatch.frameIndex = static_cast<uint32_t>(frameIndex);
    fsr4Dispatch.preExposure = preExposure;
    fsr4Dispatch.motionVectorScaleX = motionScaleX;
    fsr4Dispatch.motionVectorScaleY = motionScaleY;
    bool result = framegen::zerocopy::ExecuteZeroCopyFSRPipelineEx(
        static_cast<GLuint>(colorTex), static_cast<GLuint>(outputTex),
        resources.inputVkImage, resources.outputVkImage,
        resources.renderWidth, resources.renderHeight,
        resources.displayWidth, resources.displayHeight,
        jitterX, jitterY, deltaTimeMs, sharpness, reset == JNI_TRUE,
        toVkImage(depthTex), toVkImage(motionTex), toVkImage(reactiveTex),
        toVkImage(transparencyTex), static_cast<GLuint>(reactiveGlTexture),
        static_cast<GLuint>(transparencyGlTexture), cameraNear, cameraFar,
        cameraFovRadians, VK_NULL_HANDLE, VK_NULL_HANDLE, &fsr4Dispatch);
    return env->ExceptionCheck() ? JNI_FALSE : (result ? JNI_TRUE : JNI_FALSE);
}

#endif

}
