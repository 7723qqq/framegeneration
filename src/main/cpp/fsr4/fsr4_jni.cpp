#include <jni.h>
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <mutex>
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

static fsr4::FSR4Context* g_fsr4Context = nullptr;
static fsr4::FSR4Context* g_fsr4VulkanContext = nullptr;
static std::mutex g_fsr4Mutex;

#ifdef FSR4_VULKAN_BACKEND
static std::unique_ptr<fsr4::vulkan::VulkanBackendImpl> g_vulkanBackend;
static std::unique_ptr<fsr4::vulkan::FSRInferenceProfiler> g_inferenceProfiler;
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
    if (context == g_fsr4Context) {
        g_fsr4Context = nullptr;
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

#endif

}
