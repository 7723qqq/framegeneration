// Extracted from fsr_jni_impl.cpp (Round 6 - extended cluster)
// Query/Support (extended)
// 30 JNI functions

#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr_jni_shared_globals.h"

// Camera jitter globals (defined in fsr_jni_impl.cpp)
extern std::atomic<int> g_jitterWidth;
extern std::atomic<int> g_jitterHeight;
extern std::atomic<int> g_jitterPhase;
extern std::atomic<float> g_currentJitterX;
extern std::atomic<float> g_currentJitterY;
extern std::atomic<bool> g_cameraJitterInitialized;

// executeFSR4AIUpscale is defined in fsr_jni_fsr4_ai_v2.cpp.
extern "C" jboolean Java_com_framegeneration_fsr3_FSR3Native_executeFSR4AIUpscale(
    JNIEnv* env, jclass clazz,
    jlong colorTexture, jlong depthTexture, jlong motionTexture, jlong exposureTexture,
    jlong reactiveTexture, jlong transparencyTexture, jlong outputTexture,
    jint srcWidth, jint srcHeight, jint dstWidth, jint dstHeight,
    jfloat jitterX, jfloat jitterY, jfloat motionScaleX, jfloat motionScaleY,
    jlong frameIndex, jfloat deltaTimeMs, jfloat exposureValue, jboolean reset,
    jfloat cameraNear, jfloat cameraFar, jfloat cameraFovRadians,
    jfloat cameraPosX, jfloat cameraPosY, jfloat cameraPosZ,
    jfloat cameraUpX, jfloat cameraUpY, jfloat cameraUpZ,
    jfloat cameraRightX, jfloat cameraRightY, jfloat cameraRightZ,
    jfloat cameraForwardX, jfloat cameraForwardY, jfloat cameraForwardZ,
    jboolean enableEdgeEnhancement, jboolean enableColorCorrection);

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_getJitterOffset__F(
    JNIEnv* env, jclass clazz, jfloat frameIndex) {
    FSR_JNI_ENV_CHECK(env, nullptr);

    const int sampleCount = 16;
    int index = static_cast<int>(frameIndex) % sampleCount;
    float jitterX, jitterY;
    fsr3::math::haltonJitter23(index + 1, jitterX, jitterY);

    jfloatArray result = env->NewFloatArray(2);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (!result) {
        LOGE("[getJitterOffset] Failed to allocate float array");
        return nullptr;
    }

    jfloat values[2] = {jitterX, jitterY};
    env->SetFloatArrayRegion(result, 0, 2, values);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);

    return result;
}

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_getStats__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    LOGD("[getStats__] Called (no context handle, returning zero-filled stats)");

    // P1-02 Fix: Instead of returning nullptr (which causes NPE in Java), return a zero-filled array.
    // This is a fallback for callers that don't provide a context handle.
    jfloatArray result = env->NewFloatArray(4);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (!result) {
        LOGE("[getStats__] Failed to allocate float array");
        return nullptr;
    }

    jfloat values[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    env->SetFloatArrayRegion(result, 0, 4, values);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);

    return result;
}

// P0-01 Fix: Implement getStats__J — retrieve real stats from FSRJniContext by handle.
// Returns a float array: [totalFrames, averageFrameTime, fps, frameGenFrames]
JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_getStats__J(
    JNIEnv* env, jclass clazz, jlong contextHandle) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    LOGD("[getStats__J] Called with handle=0x%llX", (unsigned long long)contextHandle);

    if (contextHandle == 0) {
        LOGW("[getStats__J] Null context handle, returning zero-filled stats");
        jfloatArray result = env->NewFloatArray(4);
        if (!result) return nullptr;
        jfloat values[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        env->SetFloatArrayRegion(result, 0, 4, values);
        return result;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    auto it = g_jniContexts.find(contextHandle);
    if (it == g_jniContexts.end()) {
        LOGW("[getStats__J] Context handle %lld not found", (long long)contextHandle);
        jfloatArray result = env->NewFloatArray(4);
        if (!result) return nullptr;
        jfloat values[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        env->SetFloatArrayRegion(result, 0, 4, values);
        return result;
    }

    FSRJniContext* ctx = it->second.get();
    if (!ctx) {
        jfloatArray result = env->NewFloatArray(4);
        if (!result) return nullptr;
        jfloat values[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        env->SetFloatArrayRegion(result, 0, 4, values);
        return result;
    }

    // Extract stats from context
    uint64_t totalFrames = ctx->totalFrames.load();
    float avgFrameTime = ctx->averageFrameTime.load();
    float fps = (avgFrameTime > 0.0f) ? (1000.0f / avgFrameTime) : 0.0f;
    uint64_t frameGenFrames = ctx->frameGenFrames.load();

    jfloatArray result = env->NewFloatArray(4);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (!result) {
        LOGE("[getStats__J] Failed to allocate float array");
        return nullptr;
    }

    jfloat values[4] = {
        static_cast<jfloat>(static_cast<double>(totalFrames)),
        avgFrameTime,
        fps,
        static_cast<jfloat>(static_cast<double>(frameGenFrames))
    };
    env->SetFloatArrayRegion(result, 0, 4, values);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);

    LOGD("[getStats__J] Stats: totalFrames=%llu, avgFrameTime=%.2f, fps=%.1f, frameGenFrames=%llu",
         (unsigned long long)totalFrames, avgFrameTime, fps, (unsigned long long)frameGenFrames);

    return result;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isFrameGenerationSupported__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    if (!g_fsrLibraryInitialized.load()) {
        LOGW("isFrameGenerationSupported: FSR library not initialized");
        return JNI_FALSE;
    }

    if (g_officialFSRInitialized.load()) {
        LOGD("isFrameGenerationSupported: Official FSR initialized, returning true");
        return JNI_TRUE;
    }

    if (IsFSR4Initialized()) {
        LOGD("isFrameGenerationSupported: FSR4 initialized, returning true");
        return JNI_TRUE;
    }

#ifdef _WIN32
    PFNWGLSWAPINTERVALEXTPROC wglSwapIntervalEXT = (PFNWGLSWAPINTERVALEXTPROC)wglGetProcAddress("wglSwapIntervalEXT");
    if (!wglSwapIntervalEXT) {
        LOGW("isFrameGenerationSupported: wglSwapIntervalEXT not available");
    }

    PFNWGLGETSWAPINTERVALEXTPROC wglGetSwapIntervalEXT = (PFNWGLGETSWAPINTERVALEXTPROC)wglGetProcAddress("wglGetSwapIntervalEXT");
    if (!wglGetSwapIntervalEXT) {
        LOGW("isFrameGenerationSupported: wglGetSwapIntervalEXT not available");
    }
#endif

    GLint majorVersion = 0;
    GLint minorVersion = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &majorVersion);
    glGetIntegerv(GL_MINOR_VERSION, &minorVersion);

    if (majorVersion < 3 || (majorVersion == 3 && minorVersion < 2)) {
        LOGW("isFrameGenerationSupported: OpenGL 3.2+ required, current: %d.%d", majorVersion, minorVersion);
        return JNI_FALSE;
    }

    bool hasMultithreaded = glGetString(GL_EXTENSIONS) != nullptr;
    if (!hasMultithreaded) {
        LOGW("isFrameGenerationSupported: Cannot retrieve OpenGL extensions");
        return JNI_FALSE;
    }

    const char* extensions = (const char*)glGetString(GL_EXTENSIONS);
    if (extensions == nullptr) {
        LOGW("isFrameGenerationSupported: glGetString(GL_EXTENSIONS) returned null");
        return JNI_FALSE;
    }
    bool hasFramebuffer = strstr(extensions, "GL_EXT_framebuffer_object") != nullptr;
    bool hasTextureBGRA = strstr(extensions, "GL_EXT_bgra") != nullptr;

    if (!hasFramebuffer) {
        LOGW("isFrameGenerationSupported: GL_EXT_framebuffer_object not available");
        return JNI_FALSE;
    }

    LOGI("isFrameGenerationSupported: frame generation supported (GL %d.%d, fbo=%d, bgra=%d)",
         majorVersion, minorVersion, hasFramebuffer, hasTextureBGRA);
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isUpscaleSupported(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    if (!g_fsrLibraryInitialized.load()) {
        LOGW("isUpscaleSupported: FSR library not initialized");
        return JNI_FALSE;
    }

    if (g_officialFSRInitialized.load()) {
        LOGD("isUpscaleSupported: Official FSR initialized, returning true");
        return JNI_TRUE;
    }

    if (IsFSR4Initialized()) {
        LOGD("isUpscaleSupported: FSR4 initialized, returning true");
        return JNI_TRUE;
    }

    PFN_vkEnumerateInstanceVersion vkEnumerateInstanceVersion =
        (PFN_vkEnumerateInstanceVersion)vkGetInstanceProcAddr(nullptr, "vkEnumerateInstanceVersion");
    if (!vkEnumerateInstanceVersion) {
        LOGW("isUpscaleSupported: Vulkan not available");
        return JNI_FALSE;
    }

    uint32_t instanceVersion = 0;
    VkResult versionResult = vkEnumerateInstanceVersion(&instanceVersion);
    if (versionResult != VK_SUCCESS) {
        LOGW("isUpscaleSupported: Cannot retrieve Vulkan version");
        return JNI_FALSE;
    }

    uint32_t major = VK_VERSION_MAJOR(instanceVersion);
    uint32_t minor = VK_VERSION_MINOR(instanceVersion);

    if (major < 1 || (major == 1 && minor < 2)) {
        LOGW("isUpscaleSupported: Vulkan 1.2+ required, current: %d.%d", major, minor);
        return JNI_FALSE;
    }

    const char* extensions = (const char*)glGetString(GL_EXTENSIONS);
    if (extensions == nullptr) {
        LOGW("isUpscaleSupported: glGetString(GL_EXTENSIONS) returned null");
        return JNI_FALSE;
    }
    bool hasMemoryObject = strstr(extensions, "GL_EXT_memory_object") != nullptr;
    bool hasSemaphore = strstr(extensions, "GL_EXT_semaphore") != nullptr;
    bool hasMemoryWin32 = strstr(extensions, "GL_EXT_memory_object_win32") != nullptr;

    if (!hasMemoryObject || !hasSemaphore) {
        LOGW("isUpscaleSupported: Missing critical extensions (memory_object=%d, semaphore=%d)",
             hasMemoryObject, hasSemaphore);
        return JNI_FALSE;
    }

    LOGI("isUpscaleSupported: Upscaling supported (Vulkan %d.%d, memory_obj=%d, semaphore=%d, win32=%d)",
         major, minor, hasMemoryObject, hasSemaphore, hasMemoryWin32);
    return JNI_TRUE;
}

JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_getFallbackReason(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    if (g_fallbackReason.empty()) {
        g_fallbackReason = "No fallback active";
    }
    jstring result = env->NewStringUTF(g_fallbackReason.c_str());
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (!result) {
        LOGE("getFallbackReason: NewStringUTF failed");
        return nullptr;
    }
    return result;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDispatchUpscale__JJJJJJFFFFZ(
    JNIEnv* env, jclass clazz, jint colorTexture, jint depthTexture, jint motionTexture, jint outputTexture, jfloat jitterX, jfloat jitterY, jint frameId) {
FSR_JNI_ENV_CHECK(env, JNI_FALSE);

    auto& res = framegen::zerocopy::GetZeroCopyResources();
    bool success = framegen::zerocopy::ExecuteZeroCopyFSRPipeline(
        static_cast<GLuint>(colorTexture),
        static_cast<GLuint>(outputTexture),
        res.inputVkImage,
        res.outputVkImage,
        0, 0, 0, 0,
        jitterX, jitterY, 16.67f, GetSharpness(), false);
    if (!success) {
        LOGW("[dispatchUpscale] ExecuteZeroCopyFSRPipeline failed (frameId=%d)", frameId);
    }
    return success ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_getLastLoadedPath(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    jstring result = env->NewStringUTF("");
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (!result) {
        LOGE("getLastLoadedPath: NewStringUTF failed");
        return nullptr;
    }
    return result;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isFeatureSupported(
    JNIEnv* env, jclass clazz, jstring feature) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    jboolean isCopy;
    const char* featureStr = env->GetStringUTFChars(feature, &isCopy);
    if (featureStr == nullptr) {
        if (env->ExceptionCheck()) {
            env->ExceptionDescribe();
            env->ExceptionClear();
        }
        LOGE("isFeatureSupported: GetStringUTFChars failed");
        return JNI_FALSE;
    }
    
    bool supported = (strcmp(featureStr, "frame_generation") == 0 ||
                     strcmp(featureStr, "fsr3") == 0 ||
                     strcmp(featureStr, "upscaling") == 0);
    
    env->ReleaseStringUTFChars(feature, featureStr);
    
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        LOGE("isFeatureSupported: JNI exception after string operations");
        return JNI_FALSE;
    }

    return supported ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_waitDeviceIdle(
    JNIEnv* env, jclass clazz, jlong device) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    VkDevice vkDevice = reinterpret_cast<VkDevice>(static_cast<uintptr_t>(device));
    if (vkDevice == VK_NULL_HANDLE && fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() != VK_NULL_HANDLE) {
        vkDevice = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
    }

    if (vkDevice == VK_NULL_HANDLE) {
        LOGW("[waitDeviceIdle] No Vulkan device to wait on");
        return JNI_FALSE;
    }

    // Wait for queue to be idle first
    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue() != VK_NULL_HANDLE) {
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VkFence fence = VK_NULL_HANDLE;
        vkCreateFence(vkDevice, &fenceInfo, nullptr, &fence);
        vkQueueSubmit(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue(), 0, nullptr, fence);
        VkResult queueResult = vkWaitForFences(vkDevice, 1, &fence, VK_TRUE, UINT64_MAX);
        vkDestroyFence(vkDevice, fence, nullptr);
        if (queueResult != VK_SUCCESS) {
            LOGW("[waitDeviceIdle] vkWaitForFences returned: %d", queueResult);
        }
    }

    // Then wait for entire device to be idle
    VkResult result = vkDeviceWaitIdle(vkDevice);
    if (result != VK_SUCCESS) {
        LOGE("[waitDeviceIdle] vkDeviceWaitIdle failed: %d", result);
        return JNI_FALSE;
    }

    LOGD("[waitDeviceIdle] Device idle achieved");
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3SDKManager_nativeInitialize__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    VkDevice vkDevice = VK_NULL_HANDLE;
    VkPhysicalDevice vkPhysicalDevice = VK_NULL_HANDLE;
    VkInstance vkInstance = VK_NULL_HANDLE;

    bool result = InitializeFSR3SDK(vkDevice, vkPhysicalDevice, vkInstance);
    if (!result) {
        LOGE("[FSR3SDKManager] Failed to initialize FSR3 SDK");
        return JNI_FALSE;
    }
    LOGI("[FSR3SDKManager] FSR3 SDK initialized successfully");
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3SDKManager_nativeCreateContext(
    JNIEnv* env, jclass clazz,
    jlong vulkanDevice, jlong vulkanPhysicalDevice, jlong vulkanInstance,
    jint renderWidth, jint renderHeight, jint displayWidth, jint displayHeight,
    jint qualityPreset, jboolean frameGenerationEnabled,
    jboolean depthInverted, jboolean depthInfinite) {
FSR_JNI_ENV_CHECK(env, JNI_FALSE);

    VkSurfaceFormatKHR surfaceFormat = {};
    surfaceFormat.format = VK_FORMAT_R8G8B8A8_UNORM;  // VK_FORMAT_R8G8B8A8_UNORM
    surfaceFormat.colorSpace = VK_COLOR_SPACE_SRGB_NONLINEAR_KHR;

    bool fgEnabled = (frameGenerationEnabled != JNI_FALSE);
    bool depthInv = (depthInverted != JNI_FALSE);
    bool depthInf = (depthInfinite != JNI_FALSE);

    bool result = CreateFSR3Context(
        static_cast<int>(renderWidth),
        static_cast<int>(renderHeight),
        static_cast<int>(displayWidth),
        static_cast<int>(displayHeight),
        static_cast<int>(qualityPreset),
        fgEnabled,
        depthInv,
        depthInf,
        false,
        false,
        surfaceFormat);

    if (!result) {
        LOGE("[FSR3SDKManager] Failed to create FSR3 context");
        return JNI_FALSE;
    }
    LOGI("[FSR3SDKManager] FSR3 context created: %dx%d -> %dx%d, quality=%d, fg=%s",
          renderWidth, renderHeight, displayWidth, displayHeight,
          qualityPreset, fgEnabled ? "on" : "off");
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3SDKManager_nativeDispatchFrame(
    JNIEnv* env, jclass clazz,
    jint colorTextureId, jint depthTextureId, jint motionVectorTextureId,
    jfloat frameTimeDelta, jlong frameIndex,
    jfloat jitterX, jfloat jitterY) {
FSR_JNI_ENV_CHECK(env, JNI_FALSE);

    void* cmdList = nullptr;
    void* color = reinterpret_cast<void*>(static_cast<uintptr_t>(colorTextureId));
    void* depth = reinterpret_cast<void*>(static_cast<uintptr_t>(depthTextureId));
    void* motionVectors = reinterpret_cast<void*>(static_cast<uintptr_t>(motionVectorTextureId));
    void* upscaleOutput = nullptr;

    bool result = DispatchFSR3Frame(
        cmdList,
        color,
        depth,
        motionVectors,
        upscaleOutput,
        static_cast<float>(frameTimeDelta),
        static_cast<uint64_t>(frameIndex),
        static_cast<float>(jitterX),
        static_cast<float>(jitterY),
        0.1f,
        1000.0f,
        1.0472f,
        1.0f,
        false);

    if (!result) {
        LOGE("[FSR3SDKManager] Dispatch frame failed");
        return JNI_FALSE;
    }
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3SDKManager_nativeGenerateFrame(
    JNIEnv* env, jclass clazz, jlong frameIndex) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    void* cmdList = nullptr;
    void* presentColor = nullptr;
    void* output0 = nullptr;
    void* output1 = nullptr;

    bool result = GenerateFSR3Frame(
        cmdList,
        presentColor,
        output0,
        output1,
        1,
        false,
        0,
        1.0f,
        10000.0f);

    if (!result) {
        LOGE("[FSR3SDKManager] Generate frame failed for frame %lld", frameIndex);
        return JNI_FALSE;
    }
    return JNI_TRUE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3SDKManager_nativeCleanup__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    CleanupFSR3SDK();
    LOGI("[FSR3SDKManager] FSR3 SDK cleaned up");
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3GLVulkanInterop_nativeGetInputImageView(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    auto& res = framegen::zerocopy::GetZeroCopyResources();
    if (res.inputVkImage == VK_NULL_HANDLE) {
        LOGW("[nativeGetInputImageView] Input image not available");
        return 0;
    }

    if (res.inputVkImageView != VK_NULL_HANDLE) {
        return reinterpret_cast<jlong>(res.inputVkImageView);
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGW("[nativeGetInputImageView] Vulkan device not initialized");
        return 0;
    }

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = res.inputVkImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R8G8B8A8_UNORM;  // VK_FORMAT_R8G8B8A8_UNORM
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    VkImageView imageView = VK_NULL_HANDLE;
    VkResult result = vkCreateImageView(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &viewInfo, nullptr, &imageView);
    if (result != VK_SUCCESS) {
        LOGE("[nativeGetInputImageView] vkCreateImageView failed: %d", result);
        return 0;
    }

    res.inputVkImageView = imageView;
    jlong handle = reinterpret_cast<jlong>(imageView);
    LOGD("[nativeGetInputImageView] Created input image view: 0x%llX", (unsigned long long)handle);
    return handle;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3GLVulkanInterop_nativeGetOutputImageView(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    auto& res = framegen::zerocopy::GetZeroCopyResources();
    if (res.outputVkImage == VK_NULL_HANDLE) {
        LOGW("[nativeGetOutputImageView] Output image not available");
        return 0;
    }

    if (res.outputVkImageView != VK_NULL_HANDLE) {
        return reinterpret_cast<jlong>(res.outputVkImageView);
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGW("[nativeGetOutputImageView] Vulkan device not initialized");
        return 0;
    }

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = res.outputVkImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = VK_FORMAT_R8G8B8A8_UNORM;  // VK_FORMAT_R8G8B8A8_UNORM
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    VkImageView imageView = VK_NULL_HANDLE;
    VkResult result = vkCreateImageView(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &viewInfo, nullptr, &imageView);
    if (result != VK_SUCCESS) {
        LOGE("[nativeGetOutputImageView] vkCreateImageView failed: %d", result);
        return 0;
    }

    res.outputVkImageView = imageView;
    jlong handle = reinterpret_cast<jlong>(imageView);
    LOGD("[nativeGetOutputImageView] Created output image view: 0x%llX", (unsigned long long)handle);
    return handle;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isFallbackActive(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    return g_fallbackReason.empty() ? JNI_FALSE : JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isVulkanBackendInitialized__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    
    bool initialized = (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() != VK_NULL_HANDLE) &&
                       (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice() != VK_NULL_HANDLE) &&
                       (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getInstance() != VK_NULL_HANDLE);
    
    LOGD("[isVulkanBackendInitialized] Vulkan backend %s, device=0x%llX, physDev=0x%llX, instance=0x%llX",
         initialized ? "initialized" : "not initialized",
         (unsigned long long)fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(),
         (unsigned long long)fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(),
         (unsigned long long)fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getInstance());
    
    return initialized ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_checkDeviceExtensionSupport(
    JNIEnv* env, jclass clazz, jstring extensionName) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    if (extensionName == nullptr) {
        LOGE("[checkDeviceExtensionSupport] Extension name is null");
        return JNI_FALSE;
    }
    
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    
    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice() == VK_NULL_HANDLE) {
        LOGW("[checkDeviceExtensionSupport] Physical device not initialized");
        return JNI_FALSE;
    }
    
    uint32_t extensionCount = 0;
    VkResult result = vkEnumerateDeviceExtensionProperties(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), nullptr, &extensionCount, nullptr);
    if (result != VK_SUCCESS) {
        LOGE("[checkDeviceExtensionSupport] vkEnumerateDeviceExtensionProperties failed: %d", result);
        return JNI_FALSE;
    }
    
    if (extensionCount == 0) {
        LOGW("[checkDeviceExtensionSupport] No extensions found");
        return JNI_FALSE;
    }
    
    std::vector<VkExtensionProperties> availableExtensions(extensionCount);
    result = vkEnumerateDeviceExtensionProperties(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), nullptr, &extensionCount, availableExtensions.data());
    if (result != VK_SUCCESS) {
        LOGE("[checkDeviceExtensionSupport] vkEnumerateDeviceExtensionProperties (2nd call) failed: %d", result);
        return JNI_FALSE;
    }
    
    const char* targetExtension = env->GetStringUTFChars(extensionName, nullptr);
    if (targetExtension == nullptr) {
        LOGE("[checkDeviceExtensionSupport] Failed to get extension name string");
        return JNI_FALSE;
    }
    
    bool found = false;
    for (const auto& ext : availableExtensions) {
        if (strcmp(ext.extensionName, targetExtension) == 0) {
            found = true;
            break;
        }
    }
    
    LOGD("[checkDeviceExtensionSupport] Extension '%s' %s found",
         targetExtension, found ? "" : "");
    
    env->ReleaseStringUTFChars(extensionName, targetExtension);
    
    return found ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr_provides_nativeCheckVulkanSupport(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getInstance() == VK_NULL_HANDLE) {
        LOGW("[nativeCheckVulkanSupport] Vulkan instance not initialized");
        return JNI_FALSE;
    }

    uint32_t extensionCount = 0;
    VkResult result = vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, nullptr);
    if (result != VK_SUCCESS) {
        LOGE("[nativeCheckVulkanSupport] Failed to enumerate extensions: %d", result);
        return JNI_FALSE;
    }

    LOGI("[nativeCheckVulkanSupport] Vulkan support confirmed, %u extensions available", extensionCount);
    return JNI_TRUE;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr_provides_nativeDetectBestVersion(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    int bestVersion = 1;

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() != VK_NULL_HANDLE && fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice() != VK_NULL_HANDLE) {
        VkPhysicalDeviceProperties props;
        vkGetPhysicalDeviceProperties(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), &props);

        uint32_t major = VK_VERSION_MAJOR(props.apiVersion);
        uint32_t minor = VK_VERSION_MINOR(props.apiVersion);

        // major > 1 (future Vulkan 2.x) is treated as at least 1.3; the old
        // condition (major >= 1 && minor >= 3) returned FSR1 for a future
        // 2.0 driver.
        if (major > 1 || (major == 1 && minor >= 3)) {
            bestVersion = 4;
        } else if (major == 1 && minor >= 2) {
            bestVersion = 3;
        } else if (major == 1 && minor >= 1) {
            bestVersion = 2;
        }

        LOGI("[nativeDetectBestVersion] Vulkan %u.%u detected, best FSR version: %d",
             major, minor, bestVersion);
    } else {
        LOGW("[nativeDetectBestVersion] Vulkan not initialized, defaulting to FSR1");
    }

    return static_cast<jint>(bestVersion);
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr_provides_nativeGetRecommendedQuality(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice() == VK_NULL_HANDLE) {
        LOGW("[nativeGetRecommendedQuality] Physical device not initialized, returning balanced");
        return 1;
    }

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), &props);

    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), &memProps);

    VkDeviceSize totalMemory = 0;
    for (uint32_t i = 0; i < memProps.memoryHeapCount; i++) {
        if (memProps.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) {
            totalMemory += memProps.memoryHeaps[i].size;
        }
    }

    int recommendedQuality;
    if (totalMemory > 8ULL * 1024 * 1024 * 1024) {
        recommendedQuality = 0;
    } else if (totalMemory > 4ULL * 1024 * 1024 * 1024) {
        recommendedQuality = 1;
    } else if (totalMemory > 2ULL * 1024 * 1024 * 1024) {
        recommendedQuality = 2;
    } else {
        recommendedQuality = 3;
    }

    LOGI("[nativeGetRecommendedQuality] GPU memory: %llu MB, recommended quality: %d",
         static_cast<unsigned long long>(totalMemory / (1024 * 1024)), recommendedQuality);

    return static_cast<jint>(recommendedQuality);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3JitterSystem_initializeCameraJitterNative__II(
    JNIEnv* env, jclass clazz, jint width, jint height) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (width <= 0 || height <= 0) {
        LOGE("[initializeCameraJitterNative] Invalid dimensions: %dx%d", width, height);
        return JNI_FALSE;
    }

    g_jitterWidth.store(width);
    g_jitterHeight.store(height);
    g_jitterPhase.store(0);
    g_currentJitterX.store(0.0f);
    g_currentJitterY.store(0.0f);
    g_cameraJitterInitialized.store(true);

    LOGI("[initializeCameraJitterNative] Camera jitter initialized: %dx%d", width, height);
    return JNI_TRUE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3JitterSystem_updateJitterNative(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    if (!g_cameraJitterInitialized.load()) {
        LOGW("[updateJitterNative] Camera jitter not initialized");
        return;
    }

    int phase = g_jitterPhase.load();
    int width = g_jitterWidth.load();
    int height = g_jitterHeight.load();

    if (width <= 0 || height <= 0) {
        return;
    }

    static const float halton23[16][2] = {
        {0.0f, 0.0f}, {0.5f, 0.333333f}, {0.25f, 0.666667f}, {0.75f, 0.111111f},
        {0.125f, 0.444444f}, {0.625f, 0.777778f}, {0.375f, 0.222222f}, {0.875f, 0.555556f},
        {0.0625f, 0.888889f}, {0.5625f, 0.037037f}, {0.3125f, 0.37037f}, {0.8125f, 0.703704f},
        {0.1875f, 0.148148f}, {0.6875f, 0.481481f}, {0.4375f, 0.814815f}, {0.9375f, 0.259259f}
    };

    int idx = phase % 16;
    float jitterX = (halton23[idx][0] - 0.5f) / width;
    float jitterY = (halton23[idx][1] - 0.5f) / height;

    g_currentJitterX.store(jitterX);
    g_currentJitterY.store(jitterY);
    g_jitterPhase.store((phase + 1) % 16);

    g_jitterX.store(jitterX);
    g_jitterY.store(jitterY);

    LOGD("[updateJitterNative] Jitter updated: (%.6f, %.6f), phase=%d", jitterX, jitterY, phase);
}

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3JitterSystem_getCurrentJitterNative(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    jfloatArray result = env->NewFloatArray(2);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (!result) {
        LOGE("[getCurrentJitterNative] Failed to create float array");
        return nullptr;
    }

    float jitterX = g_currentJitterX.load();
    float jitterY = g_currentJitterY.load();

    float jitter[2] = {jitterX, jitterY};
    env->SetFloatArrayRegion(result, 0, 2, jitter);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);

    LOGD("[getCurrentJitterNative] Current jitter: (%.6f, %.6f)", jitterX, jitterY);

    return result;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3JitterSystem_getFrameIndexNative(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    return static_cast<jlong>(GetFrameIndex());
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3JitterSystem_resetJitterNative(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    g_jitterPhase.store(0);
    g_currentJitterX.store(0.0f);
    g_currentJitterY.store(0.0f);
    g_jitterX.store(0.0f);
    g_jitterY.store(0.0f);

    LOGI("[resetJitterNative] Camera jitter reset");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3JitterSystem_cleanupCameraJitterNative__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    g_cameraJitterInitialized.store(false);
    g_jitterWidth.store(0);
    g_jitterHeight.store(0);
    g_jitterPhase.store(0);
    g_currentJitterX.store(0.0f);
    g_currentJitterY.store(0.0f);

    LOGI("[cleanupCameraJitterNative] Camera jitter cleaned up");
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCheckFSR4Availability(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGW("[nativeCheckFSR4Availability] Vulkan device not initialized");
        return JNI_FALSE;
    }

    // Check for required Vulkan features
    VkPhysicalDeviceFeatures2 features2 = {};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;

    VkPhysicalDeviceFloat16Int8FeaturesKHR float16Int8 = {};
    float16Int8.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FLOAT16_INT8_FEATURES_KHR;
    features2.pNext = &float16Int8;

    vkGetPhysicalDeviceFeatures2(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), &features2);

    bool hasFloat16 = float16Int8.shaderFloat16 != 0;
    bool hasInt8 = float16Int8.shaderInt8 != 0;

    // Get device properties to check GPU type
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), &props);

    LOGI("[nativeCheckFSR4Availability] GPU: %s, Float16: %s, Int8: %s",
          props.deviceName, hasFloat16 ? "Yes" : "No", hasInt8 ? "Yes" : "No");

    // FSR4 requires FP8/Int8 support
    if (!hasFloat16 && !hasInt8) {
        LOGW("[nativeCheckFSR4Availability] FSR4 not supported: missing FP8/Int8 support");
        return JNI_FALSE;
    }

    // Check for RDNA4 (AMD) or Ada (NVIDIA) which support FSR4
    bool isAMD = props.vendorID == 0x1002;
    bool isNVIDIA = props.vendorID == 0x10DE;
    bool isSupportedGPU = false;

    if (isAMD) {
        // RDNA4 should have FP8 support
        if (hasFloat16 || hasInt8) {
            isSupportedGPU = true;
            LOGI("[nativeCheckFSR4Availability] FSR4 supported on AMD GPU (RDNA4+)");
        }
    } else if (isNVIDIA) {
        // RTX 40+ series support FP8
        if (hasFloat16 || hasInt8) {
            isSupportedGPU = true;
            LOGI("[nativeCheckFSR4Availability] FSR4 supported on NVIDIA GPU (RTX 40+)");
        }
    }

    if (!isSupportedGPU) {
        LOGW("[nativeCheckFSR4Availability] FSR4 not supported on this GPU");
        return JNI_FALSE;
    }

    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeExecuteFSR4AIUpscale__JJIIII(
    JNIEnv* env, jclass clazz, jlong colorTexture, jlong outputTexture,
    jint srcWidth, jint srcHeight, jint dstWidth, jint dstHeight) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    // Legacy entry has no temporal textures; the complete entry rejects them explicitly.
    return Java_com_framegeneration_fsr3_FSR3Native_executeFSR4AIUpscale(
        env, clazz, colorTexture, 0, 0, 0, 0, 0, outputTexture,
        srcWidth, srcHeight, dstWidth, dstHeight,
        0.0f, 0.0f, static_cast<jfloat>(srcWidth), static_cast<jfloat>(srcHeight),
        GetFrameIndex(), g_frameTimeDelta.load(), 1.0f, JNI_TRUE,
        0.05f, 1000.0f, 1.0472f,
        0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f,
        1.0f, 0.0f, 0.0f, 0.0f, 0.0f, -1.0f,
        JNI_FALSE, JNI_FALSE);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeExecuteFSR4AIUpscale__JJIIIIZZ(
    JNIEnv* env, jclass clazz, jlong colorTexture, jlong outputTexture,
    jint srcWidth, jint srcHeight, jint dstWidth, jint dstHeight,
    jboolean enableEdgeEnhancement, jboolean enableColorCorrection) {
    (void)enableEdgeEnhancement;
    (void)enableColorCorrection;
    return Java_com_framegeneration_fsr3_FSR3Native_nativeExecuteFSR4AIUpscale__JJIIII(
        env, clazz, colorTexture, outputTexture, srcWidth, srcHeight, dstWidth, dstHeight);
}

