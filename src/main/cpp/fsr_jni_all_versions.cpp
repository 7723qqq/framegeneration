// Extracted from fsr_jni_impl.cpp (Round 7)
// FSRAllVersions JNI wrappers: 19 functions for FSRNative class
// - initialize / destroy / createManager / destroyManager
// - initializeVersion / switchVersion
// - generateFrame / generateFrameSimple
// - setQualityMode / setSharpness / setFrameGenerationEnabled / setReactiveMaskType
// - getCurrentVersion / getSupportedVersions / getVersionInfo / getPerformanceStats
// - setDebugMode / printVersionComparison / runBenchmark

#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr_jni_shared_globals.h"
#include "fsr_all_versions.h"  // FSRAllVersions API

// Helper: convert FSR version enum to string
static const char* VersionToString(int version) {
    switch (version) {
        case 0: return "Auto";
        case 1: return "FSR 1";
        case 2: return "FSR 2";
        case 3: return "FSR 3";
        case 4: return "FSR 4";
        case 5: return "FSR 4.1";
        default: return "Unknown";
    }
}

// Helper: convert FSR quality mode to string
static const char* QualityModeToString(int mode) {
    switch (mode) {
        case 0: return "Native";
        case 1: return "Quality";
        case 2: return "Balanced";
        case 3: return "Performance";
        case 4: return "Ultra Performance";
        default: return "Unknown";
    }
}

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_initialize(
    JNIEnv* env,
    jobject obj,
    jstring configPath)
{
    if (env == nullptr) {
        return JNI_FALSE;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (g_fsrLibraryInitialized.load()) {
        LOGI("FSR library already initialized, reinitializing...");
    }

    LOGI("========================================");
    LOGI("FSR Library Initialization");
    LOGI("========================================");

    const char* configPathStr = nullptr;
    if (configPath != nullptr) {
        configPathStr = env->GetStringUTFChars(configPath, nullptr);
        LOGI("Config path: %s", configPathStr ? configPathStr : "(null)");
    }

    g_fsrLibraryInitialized.store(true);

    if (configPathStr != nullptr && configPath != nullptr) {
        env->ReleaseStringUTFChars(configPath, configPathStr);
    }

    LOGI("FSR library initialized successfully");
    LOGI("Supported versions: FSR 1, FSR 2, FSR 3, FSR 4");
    return JNI_TRUE;
}

JNIEXPORT void JNICALL
Java_com_framegeneration_fsr_FSRNative_destroy(
    JNIEnv* env,
    jobject obj)
{
    if (env == nullptr) {
        return;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (!g_fsrLibraryInitialized.load()) {
        LOGI("FSR library not initialized, nothing to destroy");
        return;
    }

    LOGI("Destroying FSR library...");

    for (auto& pair : g_jniContexts) {
        FSRJniContext* ctx = pair.second.get();
        if (ctx != nullptr && ctx->managerContext != nullptr) {
            FSRManager_Destroy(reinterpret_cast<FSR3Context>(ctx->managerContext));
            ctx->managerContext = nullptr;
        }
    }
    g_jniContexts.clear();
    g_managerContexts.clear();

    g_fsrLibraryInitialized.store(false);
    LOGI("FSR library destroyed successfully");
}

JNIEXPORT jlong JNICALL
Java_com_framegeneration_fsr_FSRNative_createManager(
    JNIEnv* env,
    jobject obj,
    jint preferredVersion,
    jint qualityMode)
{
    if (env == nullptr) {
        return 0;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (!g_fsrLibraryInitialized.load()) {
        LOGE("FSR library not initialized, call initialize() first");
        return 0;
    }

    LOGI("Creating FSR manager: version=%d, qualityMode=%d", preferredVersion, qualityMode);

    FSRManagerConfig config = {};
    config.preferredVersion = static_cast<FSRVersion>(preferredVersion);
    config.qualityMode = static_cast<FSR3QualityMode>(qualityMode);
    config.enableFrameGeneration = true;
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

    jlong handle = g_nextManagerHandle.fetch_add(1);

    auto jniCtx = std::make_unique<FSRJniContext>();
    jniCtx->managerContext = managerContext;
    jniCtx->currentVersion = static_cast<FSRVersion>(preferredVersion);
    jniCtx->qualityMode = static_cast<FSR3QualityMode>(qualityMode);
    jniCtx->renderWidth = 1280;
    jniCtx->renderHeight = 720;
    jniCtx->outputWidth = 1920;
    jniCtx->outputHeight = 1080;
    jniCtx->sharpness = 0.3f;
    jniCtx->frameGenerationEnabled = true;
    jniCtx->initialized = false;
    jniCtx->totalFrames = 0;
    jniCtx->frameGenFrames = 0;
    jniCtx->lastFrameTime = 0.0f;
    jniCtx->averageFrameTime = 0.0f;
    jniCtx->totalFrameTime = 0.0f;
    jniCtx->lastFrameTimestamp = std::chrono::high_resolution_clock::now();
    jniCtx->reactiveMaskType = 0;

    g_jniContexts[handle] = std::move(jniCtx);
    g_managerContexts[handle] = managerContext;

    LOGI("FSR manager created successfully: handle=%lld, version=%s, quality=%s",
         handle, VersionToString(config.preferredVersion), QualityModeToString(config.qualityMode));

    return handle;
}

JNIEXPORT void JNICALL
Java_com_framegeneration_fsr_FSRNative_destroyManager(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle)
{
    if (env == nullptr || managerHandle == 0) {
        return;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    auto it = g_jniContexts.find(managerHandle);
    if (it == g_jniContexts.end()) {
        LOGW("Manager handle %lld not found", managerHandle);
        return;
    }

    FSRJniContext* ctx = it->second.get();
    if (ctx != nullptr && ctx->managerContext != nullptr) {
        FSRManager_Destroy(reinterpret_cast<FSR3Context>(ctx->managerContext));
        ctx->managerContext = nullptr;
    }

    g_jniContexts.erase(it);
    g_managerContexts.erase(managerHandle);

    LOGI("FSR manager destroyed: handle=%lld", managerHandle);
}

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_initializeVersion(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle,
    jint renderWidth,
    jint renderHeight,
    jint outputWidth,
    jint outputHeight,
    jfloat sharpness)
{
    if (env == nullptr) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    if (managerHandle == 0) {
        LOGE("Invalid manager handle");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    if (renderWidth <= 0 || renderHeight <= 0 || outputWidth <= 0 || outputHeight <= 0) {
        LOGE("Invalid resolution parameters: %dx%d -> %dx%d",
             renderWidth, renderHeight, outputWidth, outputHeight);
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    if (outputWidth < renderWidth || outputHeight < renderHeight) {
        LOGE("Output resolution must be >= render resolution");
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    FSRJniContext* ctx = GetJniContext(managerHandle);
    if (ctx == nullptr) {
        LOGE("Manager context not found for handle %lld", managerHandle);
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    LOGI("Initializing FSR version: %dx%d -> %dx%d, sharpness=%.2f",
         renderWidth, renderHeight, outputWidth, outputHeight, sharpness);

    FSR3InitParams params = {};
    params.renderWidth = static_cast<uint32_t>(renderWidth);
    params.renderHeight = static_cast<uint32_t>(renderHeight);
    params.outputWidth = static_cast<uint32_t>(outputWidth);
    params.outputHeight = static_cast<uint32_t>(outputHeight);
    params.device = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
    params.physicalDevice = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice();
    params.flags = FSR3_INIT_FLAG_ENABLE_HDR |
                   FSR3_INIT_FLAG_ENABLE_DEPTH_INVERTED |
                   FSR3_INIT_FLAG_ENABLE_AUTO_EXPOSURE;
    params.sharpness = sharpness;
    params.enableFrameGeneration = ctx->frameGenerationEnabled ? 1 : 0;
    params.enableSharpening = (sharpness > 0.0f) ? 1 : 0;
    params.enableAutoExposure = 1;
    params.enableFSR4 = (ctx->currentVersion == FSR_VERSION_FSR4) ? 1 : 0;
    params.enableML = (ctx->currentVersion == FSR_VERSION_FSR4) ? 1 : 0;
    params.enableDepthInverted = 1;
    params.enableDepthInfinite = 1;
    params.nearPlane = g_cameraNear;
    params.farPlane = g_cameraFar;

    FSR3Result result = FSRManager_InitializeVersion(reinterpret_cast<FSR3Context>(ctx->managerContext), &params);

    if (result != FSR3_OK) {
        LOGE("Failed to initialize FSR version: result=%d", result);
        return result;
    }

    ctx->renderWidth = static_cast<uint32_t>(renderWidth);
    ctx->renderHeight = static_cast<uint32_t>(renderHeight);
    ctx->outputWidth = static_cast<uint32_t>(outputWidth);
    ctx->outputHeight = static_cast<uint32_t>(outputHeight);
    ctx->sharpness = sharpness;
    ctx->currentVersion = FSRManager_GetCurrentVersion(reinterpret_cast<FSR3Context>(ctx->managerContext));
    ctx->initialized = true;

    LOGI("FSR version initialized successfully: %s", VersionToString(ctx->currentVersion));
    return FSR3_OK;
}

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_switchVersion(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle,
    jint newVersion)
{
    if (env == nullptr || managerHandle == 0) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    FSRJniContext* ctx = GetJniContext(managerHandle);
    if (ctx == nullptr) {
        LOGE("Manager context not found for handle %lld", managerHandle);
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSRVersion targetVersion = static_cast<FSRVersion>(newVersion);

    LOGI("Switching FSR version: %s -> %s",
         VersionToString(ctx->currentVersion), VersionToString(targetVersion));

    FSR3Result result = FSRManager_SwitchVersion(reinterpret_cast<FSR3Context>(ctx->managerContext), targetVersion);

    if (result != FSR3_OK) {
        LOGE("Failed to switch FSR version: result=%d", result);
        return result;
    }

    ctx->currentVersion = targetVersion;

    LOGI("FSR version switched successfully to %s", VersionToString(ctx->currentVersion));
    return FSR3_OK;
}

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_generateFrame(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle,
    jlong colorTexture,
    jlong depthTexture,
    jlong motionVectors,
    jlong outputTexture,
    jint frameId)
{
    if (env == nullptr || managerHandle == 0) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    FSRJniContext* ctx = GetJniContext(managerHandle);
    if (ctx == nullptr || !ctx->initialized) {
        LOGE("Manager context not initialized for handle %lld", managerHandle);
        return FSR3_ERROR_NOT_INITIALIZED;
    }

    auto startTime = std::chrono::high_resolution_clock::now();

    FSR3DispatchParams params = {};
    params.colorTexture = reinterpret_cast<void*>(colorTexture);
    params.depthTexture = reinterpret_cast<void*>(depthTexture);
    params.motionVectors = reinterpret_cast<void*>(motionVectors);
    params.outputTexture = reinterpret_cast<void*>(outputTexture);
    params.jitterX = g_jitterX.load();
    params.jitterY = g_jitterY.load();
    params.deltaTime = g_frameTimeDelta / 1000.0f;
    params.nearPlane = g_cameraNear;
    params.farPlane = g_cameraFar;
    params.flags = 0;
    params.resetHistory = IsResetHistoryRequested() ? 1 : 0;
    params.enableFrameGeneration = ctx->frameGenerationEnabled ? 1 : 0;
    params.commandBuffer = nullptr;

    FSR3Result result = FSRManager_Dispatch(reinterpret_cast<FSR3Context>(ctx->managerContext), &params);

    if (result != FSR3_OK) {
        LOGE("FSR dispatch failed: result=%d", result);
        return result;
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

    SetResetHistory(false);

    return FSR3_OK;
}

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_generateFrameSimple(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle,
    jlong colorTexture,
    jlong outputTexture)
{
    if (env == nullptr || managerHandle == 0) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    FSRJniContext* ctx = GetJniContext(managerHandle);
    if (ctx == nullptr || !ctx->initialized) {
        LOGE("Manager context not initialized for handle %lld", managerHandle);
        return FSR3_ERROR_NOT_INITIALIZED;
    }

    auto startTime = std::chrono::high_resolution_clock::now();

    FSR3DispatchParams params = {};
    params.colorTexture = reinterpret_cast<void*>(colorTexture);
    params.depthTexture = nullptr;
    params.motionVectors = nullptr;
    params.outputTexture = reinterpret_cast<void*>(outputTexture);
    params.jitterX = 0.0f;
    params.jitterY = 0.0f;
    params.deltaTime = g_frameTimeDelta / 1000.0f;
    params.flags = 0;
    params.resetHistory = IsResetHistoryRequested() ? 1 : 0;
    params.enableFrameGeneration = 0;
    params.commandBuffer = nullptr;

    FSR3Result result = FSRManager_Dispatch(reinterpret_cast<FSR3Context>(ctx->managerContext), &params);

    if (result != FSR3_OK) {
        LOGE("FSR dispatch failed: result=%d", result);
        return result;
    }

    auto endTime = std::chrono::high_resolution_clock::now();
    float frameTime = std::chrono::duration<float, std::milli>(endTime - startTime).count();

    ctx->totalFrames++;
    ctx->lastFrameTime = frameTime;
    ctx->totalFrameTime += frameTime;
    ctx->averageFrameTime = ctx->totalFrameTime / static_cast<float>(ctx->totalFrames);

    return FSR3_OK;
}

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_setQualityMode(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle,
    jint qualityMode)
{
    if (env == nullptr || managerHandle == 0) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    FSRJniContext* ctx = GetJniContext(managerHandle);
    if (ctx == nullptr) {
        LOGE("Manager context not found for handle %lld", managerHandle);
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSR3QualityMode mode = static_cast<FSR3QualityMode>(qualityMode);

    FSR3Result result = FSRManager_SetQualityMode(reinterpret_cast<FSR3Context>(ctx->managerContext), mode);

    if (result != FSR3_OK) {
        LOGE("Failed to set quality mode: result=%d", result);
        return result;
    }

    ctx->qualityMode = mode;

    LOGI("Quality mode set to: %s", QualityModeToString(mode));
    return FSR3_OK;
}

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_setSharpness(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle,
    jfloat sharpness)
{
    if (env == nullptr || managerHandle == 0) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    FSRJniContext* ctx = GetJniContext(managerHandle);
    if (ctx == nullptr) {
        LOGE("Manager context not found for handle %lld", managerHandle);
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    float clampedSharpness = std::clamp(sharpness, 0.0f, 2.0f);

    FSR3Result result = FSRManager_SetSharpness(reinterpret_cast<FSR3Context>(ctx->managerContext), clampedSharpness);

    if (result != FSR3_OK) {
        LOGE("Failed to set sharpness: result=%d", result);
        return result;
    }

    ctx->sharpness = clampedSharpness;
    SetSharpness(clampedSharpness);

    LOGI("Sharpness set to: %.2f", clampedSharpness);
    return FSR3_OK;
}

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_setFrameGenerationEnabled(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle,
    jboolean enabled)
{
    if (env == nullptr || managerHandle == 0) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    FSRJniContext* ctx = GetJniContext(managerHandle);
    if (ctx == nullptr) {
        LOGE("Manager context not found for handle %lld", managerHandle);
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    bool enable = (enabled == JNI_TRUE);

    FSR3Result result = FSRManager_SetFrameGenerationEnabled(reinterpret_cast<FSR3Context>(ctx->managerContext), enable);

    if (result != FSR3_OK) {
        LOGE("Failed to set frame generation: result=%d", result);
        return result;
    }

    ctx->frameGenerationEnabled = enable;

    LOGI("Frame generation: %s", enable ? "enabled" : "disabled");
    return FSR3_OK;
}

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_setReactiveMaskType(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle,
    jint maskType)
{
    if (env == nullptr || managerHandle == 0) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    FSRJniContext* ctx = GetJniContext(managerHandle);
    if (ctx == nullptr) {
        LOGE("Manager context not found for handle %lld", managerHandle);
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    ctx->reactiveMaskType = maskType;

    LOGI("Reactive mask type set to: %d", maskType);
    return FSR3_OK;
}

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_getCurrentVersion(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle)
{
    if (env == nullptr || managerHandle == 0) {
        return FSR_VERSION_FSR1;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    FSRJniContext* ctx = GetJniContext(managerHandle);
    if (ctx == nullptr) {
        return FSR_VERSION_FSR1;
    }

    return static_cast<jint>(FSRManager_GetCurrentVersion(reinterpret_cast<FSR3Context>(ctx->managerContext)));
}

JNIEXPORT jintArray JNICALL
Java_com_framegeneration_fsr_FSRNative_getSupportedVersions(
    JNIEnv* env,
    jobject obj)
{
    if (env == nullptr) {
        return nullptr;
    }

    jintArray result = env->NewIntArray(4);
    if (result == nullptr) {
        return nullptr;
    }

    jint versions[4] = {
        FSR_VERSION_FSR1,
        FSR_VERSION_FSR2,
        FSR_VERSION_FSR3,
        FSR_VERSION_FSR4
    };

    env->SetIntArrayRegion(result, 0, 4, versions);
    return result;
}

JNIEXPORT jstring JNICALL
Java_com_framegeneration_fsr_FSRNative_getVersionInfo(
    JNIEnv* env,
    jobject obj,
    jint version)
{
    if (env == nullptr) {
        return nullptr;
    }

    const FSRVersionInfo* info = FSRManager_GetVersionInfo(static_cast<FSRVersion>(version));

    if (info == nullptr) {
        jstring result = env->NewStringUTF("Unknown version");
        FSR_JNI_CHECK_EXCEPTION(env, nullptr);
        if (!result) {
            LOGE("getVersionInfo: NewStringUTF failed for Unknown version");
            return nullptr;
        }
        return result;
    }

    char buffer[512];
    snprintf(buffer, sizeof(buffer),
             "%s v%u.%u.%u\n"
             "Description: %s\n"
             "Requires Motion Vectors: %s\n"
             "Requires Depth Buffer: %s\n"
             "Requires History Frames: %s\n"
             "Supports Frame Generation: %s\n"
             "Requires ML Hardware: %s\n"
             "Performance Cost: %.0f%%\n"
             "Quality Score: %.1f/10",
             info->name,
             info->majorVersion, info->minorVersion, info->patchVersion,
             info->description,
             info->requiresMotionVectors ? "Yes" : "No",
             info->requiresDepthBuffer ? "Yes" : "No",
             info->requiresHistoryFrames ? "Yes" : "No",
             info->supportsFrameGeneration ? "Yes" : "No",
             info->requiresMLHardware ? "Yes" : "No",
             info->estimatedPerformanceCost * 100.0f,
             info->estimatedQualityScore * 10.0f);

    jstring result = env->NewStringUTF(buffer);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (!result) {
        LOGE("getVersionInfo: NewStringUTF failed for buffer");
        return nullptr;
    }
    return result;
}

JNIEXPORT jobject JNICALL
Java_com_framegeneration_fsr_FSRNative_getPerformanceStats(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle)
{
    if (env == nullptr || managerHandle == 0) {
        return nullptr;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    FSRJniContext* ctx = GetJniContext(managerHandle);
    if (ctx == nullptr) {
        return nullptr;
    }

    FSR3Stats stats = {};
    FSR3Result result = FSRManager_GetStats(reinterpret_cast<FSR3Context>(ctx->managerContext), &stats);

    if (result != FSR3_OK) {
        LOGE("Failed to get stats: result=%d", result);
    }

    jclass statsClass = env->FindClass("com/framegeneration/fsr/FSRPerformanceStats");
    if (statsClass == nullptr) {
        LOGE("Failed to find FSRPerformanceStats class");
        return nullptr;
    }

    jmethodID constructor = env->GetMethodID(statsClass, "<init>", "(JJFFFFJFF)V");
    if (constructor == nullptr) {
        LOGE("Failed to find FSRPerformanceStats constructor");
        env->DeleteLocalRef(statsClass);
        return nullptr;
    }

    jobject statsObj = env->NewObject(statsClass, constructor,
        static_cast<jlong>(ctx->totalFrames),
        static_cast<jlong>(ctx->frameGenFrames),
        ctx->lastFrameTime.load(),
        ctx->averageFrameTime.load(),
        stats.gpuTime,
        stats.upscaleTime,
        static_cast<jlong>(stats.memoryUsed),
        stats.motionVectorQuality,
        stats.reprojectionError);

    env->DeleteLocalRef(statsClass);
    return statsObj;
}

JNIEXPORT void JNICALL
Java_com_framegeneration_fsr_FSRNative_setDebugMode(
    JNIEnv* env,
    jobject obj,
    jboolean enabled)
{
    if (env == nullptr) {
        return;
    }

    bool enable = (enabled == JNI_TRUE);
    g_debugModeEnabled.store(enable);
    SetDebugMode(enable);

    LOGI("Debug mode: %s", enable ? "enabled" : "disabled");
}

JNIEXPORT void JNICALL
Java_com_framegeneration_fsr_FSRNative_printVersionComparison(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle)
{
    if (env == nullptr) {
        return;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    FSRJniContext* ctx = GetJniContext(managerHandle);
    if (ctx == nullptr) {
        LOGW("Manager context not found for handle %lld", managerHandle);
        return;
    }

    FSRManager_PrintVersionComparison(reinterpret_cast<FSR3Context>(ctx->managerContext));
}

JNIEXPORT jint JNICALL
Java_com_framegeneration_fsr_FSRNative_runBenchmark(
    JNIEnv* env,
    jobject obj,
    jlong managerHandle,
    jint renderWidth,
    jint renderHeight,
    jint outputWidth,
    jint outputHeight)
{
    if (env == nullptr || managerHandle == 0) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    FSRJniContext* ctx = GetJniContext(managerHandle);
    if (ctx == nullptr) {
        LOGE("Manager context not found for handle %lld", managerHandle);
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSR3InitParams params = {};
    params.renderWidth = static_cast<uint32_t>(renderWidth);
    params.renderHeight = static_cast<uint32_t>(renderHeight);
    params.outputWidth = static_cast<uint32_t>(outputWidth);
    params.outputHeight = static_cast<uint32_t>(outputHeight);
    params.sharpness = ctx->sharpness;
    params.enableFrameGeneration = ctx->frameGenerationEnabled ? 1 : 0;

    FSR3Result result = FSRManager_RunBenchmark(reinterpret_cast<FSR3Context>(ctx->managerContext), &params);

    if (result != FSR3_OK) {
        LOGE("Benchmark failed: result=%d", result);
        return result;
    }

    LOGI("Benchmark completed successfully");
    return FSR3_OK;
}

