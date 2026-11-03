// Extracted from fsr_jni_impl.cpp (Round 6 - extended cluster)
// FSR3 Upscale core (extended)
// 13 JNI functions

#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr_jni_shared_globals.h"
// Local helper: convert FSRVersion enum to human-readable string.
// (fsr_version_manager.cpp has a static VersionToString but it is not exported.)
static const char* VersionToStringLocal(FSRVersion version) {
    switch (version) {
        case FSR_VERSION_AUTO:     return "Auto";
        case FSR_VERSION_FSR1:     return "FSR1";
        case FSR_VERSION_FSR2:     return "FSR2";
        case FSR_VERSION_FSR2_2:   return "FSR2.2";
        case FSR_VERSION_FSR2_3:   return "FSR2.3";
        case FSR_VERSION_FSR3:     return "FSR3";
        case FSR_VERSION_FSR3_1:   return "FSR3.1";
        case FSR_VERSION_FSR3_1_5: return "FSR3.1.5";
        case FSR_VERSION_FSR4:     return "FSR4";
        case FSR_VERSION_FSR4_1:   return "FSR4.1";
        case FSR_VERSION_RSR:      return "RSR";
        case FSR_VERSION_DIRECTSR: return "DirectSR";
        default:                   return "Unknown";
    }
}

// setResolution is defined in fsr_jni_fsr3_config.cpp (C linkage JNI definition).
extern "C" void Java_com_framegeneration_fsr3_FSR3Native_setResolution(JNIEnv* env, jclass clazz, jlong handle, jint renderWidth, jint renderHeight, jint displayWidth, jint displayHeight);

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3Upscale(
    JNIEnv* env, jclass clazz, jlong colorTex, jlong depthTex, jlong motionTex, jlong outputTex,
    jfloat jitterX, jfloat jitterY, jint frameIndex) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    LOGD("[dispatchFSR3Upscale] Called: frameIndex=%d, jitter=(%.2f,%.2f)", frameIndex, jitterX, jitterY);
    auto& res = framegen::zerocopy::GetZeroCopyResources();

    // Update global jitter state for internal use
    g_jitterX.store(jitterX);
    g_jitterY.store(jitterY);

    bool success = framegen::zerocopy::ExecuteZeroCopyFSRPipeline(
        static_cast<GLuint>(colorTex),
        static_cast<GLuint>(outputTex),
        res.inputVkImage,
        res.outputVkImage,
        static_cast<GLuint>(depthTex),
        static_cast<GLuint>(motionTex),
        0, 0,
        jitterX, jitterY, 16.67f, 0.8f, false
    );
    if (!success) {
        LOGW("[dispatchFSR3Upscale] ExecuteZeroCopyFSRPipeline failed (frameIndex=%d)", frameIndex);
    }
    return success ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3UpscaleComplete(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    LOGD("[dispatchFSR3UpscaleComplete] Called - completing upscale operation");
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[dispatchFSR3UpscaleComplete] Vulkan device not initialized");
        return JNI_FALSE;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue() == VK_NULL_HANDLE) {
        LOGE("[dispatchFSR3UpscaleComplete] Vulkan queue not initialized");
        return JNI_FALSE;
    }

    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    vkCreateFence(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &fenceInfo, nullptr, &fence);
    vkQueueSubmit(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue(), 0, nullptr, fence);
    VkResult result = vkWaitForFences(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), 1, &fence, VK_TRUE, UINT64_MAX);
    vkDestroyFence(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fence, nullptr);
    if (result != VK_SUCCESS) {
        LOGE("[dispatchFSR3UpscaleComplete] vkWaitForFences returned: %d", result);
        result = vkDeviceWaitIdle(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice());
        if (result != VK_SUCCESS) {
            LOGE("[dispatchFSR3UpscaleComplete] vkDeviceWaitIdle failed: %d", result);
            return JNI_FALSE;
        }
    }

    LOGD("[dispatchFSR3UpscaleComplete] FSR3 upscale completed");
    return JNI_TRUE;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_createFSR3Context(
    JNIEnv* env, jclass clazz, jlong vkInstance, jlong physicalDevice, jlong device,
    jint renderWidth, jint renderHeight, jint displayWidth, jint displayHeight,
    jboolean frameGenEnabled) {
    FSR_JNI_ENV_CHECK(env, 0);

    LOGI("[createFSR3Context] Creating context: %dx%d -> %dx%d, frameGen=%d",
         renderWidth, renderHeight, displayWidth, displayHeight, frameGenEnabled);

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    // P0-02 Fix: Use g_fsrVersion global instead of hardcoded FSR_VERSION_FSR3.
    // This allows setFSRVersion() to take effect before context creation.
    int requestedVersion = g_fsrVersion.load();
    if (requestedVersion < FSR_VERSION_FSR1 || requestedVersion > FSR_VERSION_FSR4_1) {
        LOGW("[createFSR3Context] Invalid g_fsrVersion=%d, defaulting to FSR3", requestedVersion);
        requestedVersion = FSR_VERSION_FSR3;
    }
    FSRVersion preferredVersion = static_cast<FSRVersion>(requestedVersion);

    FSRManagerConfig config = {};
    config.preferredVersion = preferredVersion;
    config.qualityMode = FSR3_QUALITY_QUALITY;
    config.enableFrameGeneration = (frameGenEnabled == JNI_TRUE);
    config.enableAutoExposure = true;
    config.sharpness = 0.3f;
    config.enableVSync = false;
    config.maxHistoryFrames = 8;
    config.enableDebugMode = g_debugModeEnabled.load();

    FSR3Context managerContext = nullptr;
    FSR3Result result = FSRManager_Create(&config, &managerContext);

    if (result != FSR3_OK || managerContext == nullptr) {
        LOGE("Failed to create FSR manager: result=%d", result);
        return 0;
    }

    // P0-02 Fix: Call FSRManager_InitializeVersion to actually initialize the
    // selected version's backend context (fsr1Context/fsr2Context/fsr3Context/fsr4Context).
    // Without this, mgr->currentVersion stays FSR_VERSION_AUTO and dispatch fails.
    FSR3InitParams initParams = {};
    initParams.renderWidth = static_cast<uint32_t>(renderWidth);
    initParams.renderHeight = static_cast<uint32_t>(renderHeight);
    initParams.outputWidth = static_cast<uint32_t>(displayWidth);
    initParams.outputHeight = static_cast<uint32_t>(displayHeight);
    initParams.device = reinterpret_cast<void*>(device);
    initParams.physicalDevice = reinterpret_cast<void*>(physicalDevice);
    initParams.flags = FSR3_INIT_FLAG_ENABLE_AUTO_EXPOSURE;
    initParams.sharpness = 0.3f;
    initParams.enableFrameGeneration = (frameGenEnabled == JNI_TRUE) ? 1 : 0;
    initParams.enableSharpening = 1;
    initParams.enableAutoExposure = 1;
    initParams.nearPlane = 0.1f;
    initParams.farPlane = 1000.0f;

    result = FSRManager_InitializeVersion(managerContext, &initParams);
    if (result != FSR3_OK) {
        LOGE("FSRManager_InitializeVersion failed: result=%d (version=%d), destroying manager",
             result, static_cast<int>(preferredVersion));
        FSRManager_Destroy(managerContext);
        return 0;
    }

    // Set g_activeManager so VersionSwitchManager can operate on this context.
    g_activeManager = reinterpret_cast<FSRManagerContextInternal*>(managerContext);

    FSRVersion actualVersion = g_activeManager->currentVersion;
    LOGI("[createFSR3Context] Initialized version: %s (requested=%s)",
         VersionToStringLocal(actualVersion), VersionToStringLocal(preferredVersion));

    jlong handle = g_nextManagerHandle.fetch_add(1);

    auto jniCtx = std::make_unique<FSRJniContext>();
    jniCtx->managerContext = managerContext;
    jniCtx->currentVersion = actualVersion;
    jniCtx->qualityMode = FSR3_QUALITY_QUALITY;
    jniCtx->renderWidth = static_cast<uint32_t>(renderWidth);
    jniCtx->renderHeight = static_cast<uint32_t>(renderHeight);
    jniCtx->outputWidth = static_cast<uint32_t>(displayWidth);
    jniCtx->outputHeight = static_cast<uint32_t>(displayHeight);
    jniCtx->sharpness = 0.3f;
    jniCtx->frameGenerationEnabled = (frameGenEnabled == JNI_TRUE);
    jniCtx->initialized = true;
    jniCtx->totalFrames = 0;
    jniCtx->frameGenFrames = 0;
    jniCtx->lastFrameTime = 0.0f;
    jniCtx->averageFrameTime = 0.0f;
    jniCtx->totalFrameTime = 0.0f;
    jniCtx->lastFrameTimestamp = std::chrono::high_resolution_clock::now();
    jniCtx->reactiveMaskType = 0;

    g_jniContexts[handle] = std::move(jniCtx);
    g_managerContexts[handle] = managerContext;

    LOGI("FSR context created: handle=%lld, version=%s", handle, VersionToStringLocal(actualVersion));
    return handle;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_destroyFSR3Context(
    JNIEnv* env, jclass clazz, jlong contextHandle) {
    FSR_JNI_ENV_CHECK_VOID(env);
    
    LOGI("[destroyFSR3Context] Destroying context: handle=0x%llX", (unsigned long long)contextHandle);
    
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    auto it = g_jniContexts.find(contextHandle);
    if (it == g_jniContexts.end()) {
        LOGW("Context handle %lld not found", contextHandle);
        return;
    }

    FSRJniContext* ctx = it->second.get();
    if (ctx && ctx->managerContext) {
        FSRManager_Destroy(reinterpret_cast<FSR3Context>(ctx->managerContext));
        ctx->managerContext = nullptr;
    }

    g_jniContexts.erase(it);
    g_managerContexts.erase(contextHandle);

    LOGI("FSR3 context destroyed: handle=%lld", contextHandle);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3(
    JNIEnv* env, jclass clazz, jlong contextHandle, jlong colorTexture,
    jlong depthTexture, jlong motionVectorTexture, jlong outputTexture) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    
    LOGD("[dispatchFSR3] Called: handle=0x%llX, colorTex=0x%llX, outputTex=0x%llX",
         (unsigned long long)contextHandle, (unsigned long long)colorTexture, (unsigned long long)outputTexture);
    
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    FSRJniContext* ctx = GetJniContext(contextHandle);
    if (ctx == nullptr || !ctx->initialized) {
        LOGE("Context not initialized for handle %lld", contextHandle);
        return JNI_FALSE;
    }

    auto startTime = std::chrono::high_resolution_clock::now();

    FSR3DispatchParams params = {};
    params.colorTexture = reinterpret_cast<void*>(colorTexture);
    params.depthTexture = reinterpret_cast<void*>(depthTexture);
    params.motionVectors = reinterpret_cast<void*>(motionVectorTexture);
    params.outputTexture = reinterpret_cast<void*>(outputTexture);
    // P0-04 Fix: Read jitter and resetHistory from globals (set by updateFSR3Context).
    // Previously these were hardcoded to 0, which broke FSR2/FSR3 temporal accumulation.
    params.jitterX = g_jitterX.load();
    params.jitterY = g_jitterY.load();
    params.deltaTime = 16.67f / 1000.0f;
    params.nearPlane = 0.1f;
    params.farPlane = 1000.0f;
    params.flags = 0;
    params.resetHistory = g_resetHistory.load() ? 1 : 0;
    params.enableFrameGeneration = ctx->frameGenerationEnabled ? 1 : 0;
    params.commandBuffer = nullptr;

    FSR3Result result = FSRManager_Dispatch(reinterpret_cast<FSR3Context>(ctx->managerContext), &params);

    if (result != FSR3_OK) {
        LOGE("FSR3 dispatch failed: result=%d", result);
        return JNI_FALSE;
    }

    auto endTime = std::chrono::high_resolution_clock::now();
    float frameTime = std::chrono::duration<float, std::milli>(endTime - startTime).count();

    ctx->totalFrames++;
    if (ctx->frameGenerationEnabled) {
        ctx->frameGenFrames++;
    }
    ctx->lastFrameTime = frameTime;
    ctx->totalFrameTime += frameTime;
    ctx->averageFrameTime = ctx->totalFrameTime / static_cast<float>(ctx->totalFrames);
    ctx->lastFrameTimestamp = endTime;

    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3WithReactive(
    JNIEnv* env, jclass clazz, jlong contextHandle, jlong colorTexture,
    jlong depthTexture, jlong motionVectorTexture, jlong reactiveMask, jlong outputTexture) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    LOGD("[dispatchFSR3WithReactive] Called (reactiveMask=0x%llX)", (unsigned long long)reactiveMask);
    return Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3(
        env, clazz, contextHandle, colorTexture, depthTexture, motionVectorTexture, outputTexture);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_updateFSR3Context__JIFF(
    JNIEnv* env, jclass clazz, jlong contextHandle, jint frameIndex, jfloat jitterX, jfloat jitterY) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    FSRJniContext* ctx = GetJniContext(contextHandle);
    if (ctx && ctx->initialized) {
        g_jitterX.store(jitterX);
        g_jitterY.store(jitterY);
        SetFrameIndex(frameIndex);
    } else {
        LOGW("[updateFSR3Context] Context handle=0x%llX not found or not initialized, update skipped",
             (unsigned long long)contextHandle);
    }
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCreateContext(
    JNIEnv* env, jclass clazz, jint width, jint height, jint displayWidth, jint displayHeight) {
    FSR_JNI_ENV_CHECK(env, 0);
    LOGI("[createContext] Creating context: %dx%d -> %dx%d", width, height, displayWidth, displayHeight);
    return Java_com_framegeneration_fsr3_FSR3Native_createFSR3Context(
        env, clazz, 0, 0, 0, width, height, displayWidth, displayHeight, JNI_TRUE);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_destroyContext(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    if (!g_jniContexts.empty()) {
        jlong handle = g_jniContexts.begin()->first;
        LOGI("[destroyContext] Destroying first available context: handle=0x%llX", (unsigned long long)handle);
        Java_com_framegeneration_fsr3_FSR3Native_destroyFSR3Context(env, clazz, handle);
    } else {
        LOGW("[destroyContext] No contexts to destroy");
    }
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeUpscale(
    JNIEnv* env, jclass clazz, jlong colorTex, jlong depthTex, jlong motionTex, jlong outputTex, jfloat jitterX, jfloat jitterY, jfloat sharpness) {
FSR_JNI_ENV_CHECK(env, JNI_FALSE);

    auto& res = framegen::zerocopy::GetZeroCopyResources();
    bool success = framegen::zerocopy::ExecuteZeroCopyFSRPipeline(
        static_cast<GLuint>(colorTex),
        static_cast<GLuint>(outputTex),
        res.inputVkImage,
        res.outputVkImage,
        0, 0, 0, 0,
        jitterX, jitterY, 16.67f, sharpness, false);
    if (!success) {
        LOGW("[upscale] ExecuteZeroCopyFSRPipeline failed (sharpness=%.2f)", sharpness);
    }
    return success ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_updateFSR3ContextDimensions__IIII(
    JNIEnv* env, jclass clazz, jlong contextHandle, jint renderWidth, jint renderHeight, jint displayWidth, jint displayHeight) {
    FSR_JNI_ENV_CHECK_VOID(env);
    Java_com_framegeneration_fsr3_FSR3Native_setResolution(env, clazz, contextHandle, renderWidth, renderHeight, displayWidth, displayHeight);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3UpscaleWithParams(
    JNIEnv* env, jclass clazz, jlong colorTexture, jlong outputTexture,
    jint srcWidth, jint srcHeight, jint dstWidth, jint dstHeight) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    
    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[dispatchFSR3UpscaleWithParams] Vulkan device not initialized");
        return JNI_FALSE;
    }
    
    if (colorTexture == 0 || outputTexture == 0) {
        LOGE("[dispatchFSR3UpscaleWithParams] Invalid texture handles");
        return JNI_FALSE;
    }
    
    if (srcWidth <= 0 || srcHeight <= 0 || dstWidth <= 0 || dstHeight <= 0) {
        LOGE("[dispatchFSR3UpscaleWithParams] Invalid dimensions: %dx%d -> %dx%d",
             srcWidth, srcHeight, dstWidth, dstHeight);
        return JNI_FALSE;
    }
    
    auto& res = framegen::zerocopy::GetZeroCopyResources();
    if (!res.initialized) {
        LOGE("[dispatchFSR3UpscaleWithParams] Zero-copy resources not initialized");
        return JNI_FALSE;
    }
    
    VkImage inputImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(colorTexture));
    VkImage outputImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(outputTexture));
    
    float sharpness = GetSharpness();
    bool reset = IsResetHistoryRequested();
    SetResetHistory(false);
    
    bool success = framegen::zerocopy::ExecuteZeroCopyFSRPipeline(
        0, 0,
        inputImage,
        outputImage,
        static_cast<uint32_t>(srcWidth),
        static_cast<uint32_t>(srcHeight),
        static_cast<uint32_t>(dstWidth),
        static_cast<uint32_t>(dstHeight),
        0.0f, 0.0f, g_frameTimeDelta.load(), sharpness, reset
    );
    
    LOGD("[dispatchFSR3UpscaleWithParams] Executed: %dx%d -> %dx%d, sharpness=%.2f, success=%s",
         srcWidth, srcHeight, dstWidth, dstHeight, sharpness, success ? "true" : "false");
    
    return success ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3UpscaleCompleteWithMatrices(
    JNIEnv* env, jclass clazz, jlong colorTexture, jlong depthTexture,
    jlong motionTexture, jlong outputTexture, jint srcWidth, jint srcHeight,
    jint dstWidth, jint dstHeight, jfloat jitterX, jfloat jitterY,
    jfloatArray currentView, jfloatArray currentProj,
    jfloatArray previousView, jfloatArray previousProj) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    
    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[dispatchFSR3UpscaleCompleteWithMatrices] Vulkan device not initialized");
        return JNI_FALSE;
    }
    
    if (colorTexture == 0 || outputTexture == 0) {
        LOGE("[dispatchFSR3UpscaleCompleteWithMatrices] Invalid texture handles");
        return JNI_FALSE;
    }
    
    if (srcWidth <= 0 || srcHeight <= 0 || dstWidth <= 0 || dstHeight <= 0) {
        LOGE("[dispatchFSR3UpscaleCompleteWithMatrices] Invalid dimensions: %dx%d -> %dx%d",
             srcWidth, srcHeight, dstWidth, dstHeight);
        return JNI_FALSE;
    }
    
    if (currentView) {
        jfloat* viewData = env->GetFloatArrayElements(currentView, nullptr);
        if (viewData) {
            SetCurrentViewMatrix(viewData);
            env->ReleaseFloatArrayElements(currentView, viewData, JNI_ABORT);
        }
    }
    
    if (currentProj) {
        jfloat* projData = env->GetFloatArrayElements(currentProj, nullptr);
        if (projData) {
            SetCurrentProjMatrix(projData);
            env->ReleaseFloatArrayElements(currentProj, projData, JNI_ABORT);
        }
    }
    
    if (previousView) {
        jfloat* prevViewData = env->GetFloatArrayElements(previousView, nullptr);
        if (prevViewData) {
            SetPreviousViewMatrix(prevViewData);
            env->ReleaseFloatArrayElements(previousView, prevViewData, JNI_ABORT);
        }
    }
    
    if (previousProj) {
        jfloat* prevProjData = env->GetFloatArrayElements(previousProj, nullptr);
        if (prevProjData) {
            SetPreviousProjMatrix(prevProjData);
            env->ReleaseFloatArrayElements(previousProj, prevProjData, JNI_ABORT);
        }
    }
    
    auto& res = framegen::zerocopy::GetZeroCopyResources();
    if (!res.initialized) {
        LOGE("[dispatchFSR3UpscaleCompleteWithMatrices] Zero-copy resources not initialized");
        return JNI_FALSE;
    }
    
    VkImage inputImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(colorTexture));
    VkImage outputImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(outputTexture));
    
    float sharpness = GetSharpness();
    bool reset = IsResetHistoryRequested();
    SetResetHistory(false);
    float deltaTime = g_frameTimeDelta.load();
    
    bool success = framegen::zerocopy::ExecuteZeroCopyFSRPipeline(
        0, 0,
        inputImage,
        outputImage,
        static_cast<uint32_t>(srcWidth),
        static_cast<uint32_t>(srcHeight),
        static_cast<uint32_t>(dstWidth),
        static_cast<uint32_t>(dstHeight),
        jitterX, jitterY, deltaTime, sharpness, reset
    );
    
    LOGD("[dispatchFSR3UpscaleCompleteWithMatrices] Executed: %dx%d -> %dx%d, jitter=(%.4f, %.4f), success=%s",
         srcWidth, srcHeight, dstWidth, dstHeight, jitterX, jitterY, success ? "true" : "false");
    
    return success ? JNI_TRUE : JNI_FALSE;
}

