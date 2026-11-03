// Extracted from fsr_jni_impl.cpp (lines 4368-4522)
// Frame generation lifecycle: initialize / cleanup / stats
#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr_jni_shared_globals.h"  // For HistoryBufferPool, UICompositeResources
#include "fsr3_state_manager.h"  // For FSRJniContext (declared in fsr3_state_manager.h:871)

// FSRJniContextMap and FSRManagerContextMap are declared in fsr_jni_globals.h
using FSRJniContextMap = std::map<jlong, std::unique_ptr<FSRJniContext>>;
using FSRManagerContextMap = std::map<jlong, void*>;

// External globals and helper functions
extern FSRJniContextMap g_jniContexts;
extern FSRManagerContextMap g_managerContexts;
extern std::atomic<uint64_t> g_frameGenCalls;
extern std::atomic<uint64_t> g_fsr4UpscaleCalls;
extern std::atomic<uint64_t> g_uiCompositeCalls;
extern std::atomic<bool> g_fsr2HistoryInitialized;
extern std::atomic<bool> g_uiCompositeInitialized;
extern std::atomic<bool> g_uiBufferCleared;
extern HistoryBufferPool g_historyBufferPool;
extern UICompositeResources g_uiCompositeResources;

extern bool initializeFSR2HistorySystemInternal(int width, int height);
extern bool initializeUICompositeInternal(int width, int height);

// ============================================================================
// Frame generation lifecycle JNI functions (4 functions, ~160 lines)
// ============================================================================

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInitializeFrameGeneration__IIII(
    JNIEnv* env, jclass clazz, jint renderWidth, jint renderHeight, jint displayWidth, jint displayHeight) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (renderWidth <= 0 || renderHeight <= 0 || displayWidth <= 0 || displayHeight <= 0) {
        LOGE("[initializeFrameGeneration] Invalid dimensions: %dx%d -> %dx%d",
             renderWidth, renderHeight, displayWidth, displayHeight);
        return JNI_FALSE;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[initializeFrameGeneration] Vulkan device not initialized");
        return JNI_FALSE;
    }

    LOGI("[initializeFrameGeneration] Initializing frame generation: %dx%d -> %dx%d",
         renderWidth, renderHeight, displayWidth, displayHeight);

    SetRenderWidth(static_cast<uint32_t>(renderWidth));
    SetRenderHeight(static_cast<uint32_t>(renderHeight));
    SetDisplayWidth(static_cast<uint32_t>(displayWidth));
    SetDisplayHeight(static_cast<uint32_t>(displayHeight));

    if (!g_fsr2HistoryInitialized) {
        if (!initializeFSR2HistorySystemInternal(renderWidth, renderHeight)) {
            LOGE("[initializeFrameGeneration] Failed to initialize FSR2 history system");
            return JNI_FALSE;
        }
        g_fsr2HistoryInitialized = true;
    }

    if (!g_uiCompositeInitialized) {
        if (!initializeUICompositeInternal(displayWidth, displayHeight)) {
            LOGE("[initializeFrameGeneration] Failed to initialize UI composite");
            return JNI_FALSE;
        }
        g_uiCompositeInitialized = true;
    }

    SetFrameGenerationEnabled(true);
    SetFrameIndex(0);
    RequestResetHistory();

    LOGI("[initializeFrameGeneration] Frame generation initialized successfully");
    return JNI_TRUE;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInitializeFrameGenerationSimple__II(
    JNIEnv* env, jclass clazz, jint width, jint height) {
    FSR_JNI_ENV_CHECK(env, 0);

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (width <= 0 || height <= 0) {
        LOGE("[initializeFrameGenerationSimple] Invalid dimensions: %dx%d", width, height);
        return 0;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[initializeFrameGenerationSimple] Vulkan device not initialized");
        return 0;
    }

    LOGI("[initializeFrameGenerationSimple] Initializing simple frame generation: %dx%d", width, height);

    SetRenderWidth(static_cast<uint32_t>(width));
    SetRenderHeight(static_cast<uint32_t>(height));
    SetDisplayWidth(static_cast<uint32_t>(width));
    SetDisplayHeight(static_cast<uint32_t>(height));

    static int64_t simpleContextId = 1;
    int64_t contextId = simpleContextId++;

    SetFrameGenerationEnabled(true);
    SetFrameIndex(0);
    RequestResetHistory();

    LOGI("[initializeFrameGenerationSimple] Frame generation initialized with context %lld",
         static_cast<long long>(contextId));

    return static_cast<jint>(contextId);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCleanupFrameGeneration__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    LOGI("[cleanupFrameGeneration] Starting frame generation cleanup...");

    SetFrameGenerationEnabled(false);

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice());
    }

    g_historyBufferPool.cleanup(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice());
    g_fsr2HistoryInitialized = false;

    g_uiCompositeResources.cleanup();
    g_uiCompositeInitialized = false;

    for (auto& pair : g_jniContexts) {
        if (pair.second) {
            pair.second.reset();
        }
    }
    g_jniContexts.clear();

    for (auto& pair : g_managerContexts) {
        if (pair.second) {
            pair.second = nullptr;
        }
    }
    g_managerContexts.clear();

    g_frameGenCalls = 0;
    g_fsr4UpscaleCalls = 0;
    g_uiCompositeCalls = 0;
    SetFrameIndex(0);
    SetResetHistory(false);
    g_uiBufferCleared = false;

    LOGI("[cleanupFrameGeneration] Frame generation cleanup complete");
}

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetFrameGenStats(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    jfloatArray result = env->NewFloatArray(4);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (result) {
        jfloat stats[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        std::lock_guard<std::mutex> lock(getFsrJniMutex());
        if (!g_jniContexts.empty()) {
            FSRJniContext* ctx = g_jniContexts.begin()->second.get();
            if (ctx) {
                stats[0] = static_cast<jfloat>(ctx->totalFrames);
                stats[1] = ctx->lastFrameTime;
                stats[2] = ctx->averageFrameTime;
                stats[3] = ctx->frameGenerationEnabled ? 1.0f : 0.0f;
            }
        }
        env->SetFloatArrayRegion(result, 0, 4, stats);
        FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    }
    return result;
}
