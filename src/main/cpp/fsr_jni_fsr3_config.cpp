// Extracted from fsr_jni_impl.cpp (Round 6 - extended cluster)
// FSR3 Config/State (extended)
// 12 JNI functions

#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr_jni_shared_globals.h"
#include "fsr_version_switch_manager.h"  // for VersionToString (P0-01 fix)
#include "fsr3_globals.h"                 // for g_fsrVersion (P0-01 fix)

// Forward declaration of destroyFSR3Context (defined in fsr_jni_fsr3_upscale_v2.cpp).
// shutdownFSR3 is a thin wrapper that calls it. C linkage to match the JNI definition.
extern "C" void Java_com_framegeneration_fsr3_FSR3Native_destroyFSR3Context(JNIEnv* env, jclass clazz, jlong handle);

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

// P0-01 Fix: Map Java-side FSR version codes to native FSRVersion enum values.
// Java uses a compact scheme (1=FSR1, 2=FSR2, 3=FSR3, 4=FSR4) for backwards
// compatibility, while the native FSRVersion enum reserves ranges for sub-versions
// (FSR2.2=3, FSR2.3=4, FSR3=5, FSR3.1=6, FSR3.1.5=7, FSR4=8, FSR4.1=9).
// Java may also pass the native enum value directly for sub-versions (6/7/9).
static FSRVersion MapJavaVersionToNative(int javaVersion) {
    switch (javaVersion) {
        case 0: return FSR_VERSION_AUTO;
        case 1: return FSR_VERSION_FSR1;
        case 2: return FSR_VERSION_FSR2;
        case 3: return FSR_VERSION_FSR3;      // Java 3 -> native FSR3 (5)
        case 4: return FSR_VERSION_FSR4;      // Java 4 -> native FSR4 (8)
        case 5: return FSR_VERSION_FSR3;      // direct native value
        case 6: return FSR_VERSION_FSR3_1;
        case 7: return FSR_VERSION_FSR3_1_5;
        case 8: return FSR_VERSION_FSR4;      // direct native value
        case 9: return FSR_VERSION_FSR4_1;
        default:
            LOGW("[MapJavaVersionToNative] Unknown javaVersion=%d, defaulting to FSR3", javaVersion);
            return FSR_VERSION_FSR3;
    }
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setSharpness(
    JNIEnv* env, jclass clazz, jfloat sharpness) {
    FSR_JNI_ENV_CHECK_VOID(env);
    SetSharpness(std::clamp(sharpness, 0.0f, 2.0f));
    LOGI("Sharpness set to: %.2f", GetSharpness());
}

JNIEXPORT jfloat JNICALL Java_com_framegeneration_fsr3_FSR3Native_getSharpness(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0.0f);
    return GetSharpness();
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setSharpnessForContext(
    JNIEnv* env, jclass clazz, jlong contextHandle, jfloat sharpness) {
    FSR_JNI_ENV_CHECK_VOID(env);
    if (contextHandle == 0) {
        LOGW("[setSharpnessForContext] Invalid context handle=0");
        return;
    }
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    auto it = g_jniContexts.find(static_cast<uint64_t>(contextHandle));
    if (it != g_jniContexts.end()) {
        FSRJniContext* ctx = it->second.get();
        if (ctx && ctx->managerContext) {
            float clampedSharpness = std::clamp(sharpness, 0.0f, 2.0f);
            ctx->sharpness = clampedSharpness;
            LOGI("[setSharpnessForContext] context=0x%llX sharpness=%.2f",
                  (unsigned long long)contextHandle, clampedSharpness);
            return;
        }
    }
    LOGW("[setSharpnessForContext] Context 0x%llX not found, using global sharpness",
          (unsigned long long)contextHandle);
    SetSharpness(std::clamp(sharpness, 0.0f, 2.0f));
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeSetHDRMode(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    FSR_JNI_ENV_CHECK_VOID(env);
    SetHDREnabled(enabled == JNI_TRUE);
    LOGI("HDR mode: %s", IsHDREnabled() ? "enabled" : "disabled");
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isHDRMode(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    return IsHDREnabled() ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setFSR3Debug(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    FSR_JNI_ENV_CHECK_VOID(env);
    SetDebugMode(enabled == JNI_TRUE);
    g_debugModeEnabled.store(IsDebugMode());
    LOGI("FSR3 debug: %s", IsDebugMode() ? "enabled" : "disabled");
}

JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_getLastError__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    (void)clazz;
    const char* msg = g_lastError.empty() ? "No error" : g_lastError.c_str();
    LOGD("[getLastError] Returning: %s", msg);
    jstring result = env->NewStringUTF(msg);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (!result) {
        LOGE("getLastError: NewStringUTF failed");
        return nullptr;
    }
    return result;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeSetDebugMode(
    JNIEnv* env, jclass clazz, jboolean enabled) {
    FSR_JNI_ENV_CHECK_VOID(env);
    g_debugModeEnabled.store(enabled == JNI_TRUE);
    SetDebugMode(g_debugModeEnabled.load());
    LOGI("[setDebugMode] Debug mode: %s", IsDebugMode() ? "enabled" : "disabled");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setRenderScale(
    JNIEnv* env, jclass clazz, jfloat scale) {
    FSR_JNI_ENV_CHECK_VOID(env);
    SetRenderScale(std::clamp(scale, 0.5f, 1.0f));
    LOGI("Render scale set to: %.2f", GetRenderScale());
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setResolution(
    JNIEnv* env, jclass clazz, jlong contextHandle, jint renderWidth, jint renderHeight, jint displayWidth, jint displayHeight) {
    FSR_JNI_ENV_CHECK_VOID(env);
    
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    FSRJniContext* ctx = GetJniContext(contextHandle);
    if (ctx) {
        ctx->renderWidth = static_cast<uint32_t>(renderWidth);
        ctx->renderHeight = static_cast<uint32_t>(renderHeight);
        ctx->outputWidth = static_cast<uint32_t>(displayWidth);
        ctx->outputHeight = static_cast<uint32_t>(displayHeight);
        LOGI("Resolution set: %dx%d -> %dx%d", renderWidth, renderHeight, displayWidth, displayHeight);
    }
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeShutdownContext__J(
    JNIEnv* env, jclass clazz, jlong contextHandle) {
    FSR_JNI_ENV_CHECK_VOID(env);
    Java_com_framegeneration_fsr3_FSR3Native_destroyFSR3Context(env, clazz, contextHandle);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setFSRVersion(
    JNIEnv* env, jclass clazz, jint version) {
    FSR_JNI_ENV_CHECK_VOID(env);

    // P0-01 Fix: Map Java version code to native FSRVersion enum value.
    // Java uses 1/2/3/4 for FSR1/2/3/4; native enum uses 1/2/5/8.
    // Also accepts direct native values 6/7/9 for FSR3.1/3.1.5/4.1.
    FSRVersion newVersion = MapJavaVersionToNative(version);
    int nativeVersion = static_cast<int>(newVersion);

    // Update the global so createFSR3Context picks it up for future contexts.
    SetFSRVersion(nativeVersion);
    g_fsrVersion.store(nativeVersion);
    LOGI("FSR version set to: java=%d, native=%d (%s)", version, nativeVersion,
         VersionToStringLocal(newVersion));

    // P0-01 Fix: Rebuild all existing contexts with the new version.
    // Without this, already-created contexts keep their old currentVersion and
    // FSRManager_Dispatch keeps dispatching to the old backend.
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (g_jniContexts.empty()) {
        LOGD("[setFSRVersion] No active contexts to rebuild");
        return;
    }

    // Obtain Vulkan handles from the context manager (set during Vulkan backend init).
    VkDevice vkDevice = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
    VkPhysicalDevice vkPhysicalDevice = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice();

    int rebuilt = 0;

    for (auto& pair : g_jniContexts) {
        jlong handle = pair.first;
        FSRJniContext* ctx = pair.second.get();
        if (!ctx || !ctx->managerContext) {
            LOGW("[setFSRVersion] Context 0x%llX has null manager, skipping",
                 (unsigned long long)handle);
            continue;
        }

        if (ctx->currentVersion == newVersion) {
            LOGD("[setFSRVersion] Context 0x%llX already at %s, skipping",
                 (unsigned long long)handle, VersionToStringLocal(newVersion));
            continue;
        }

        // Save parameters needed for re-initialization.
        uint32_t rw = ctx->renderWidth;
        uint32_t rh = ctx->renderHeight;
        uint32_t ow = ctx->outputWidth;
        uint32_t oh = ctx->outputHeight;
        float sharpness = ctx->sharpness;
        bool frameGen = ctx->frameGenerationEnabled;
        FSRVersion oldVersion = static_cast<FSRVersion>(ctx->currentVersion);

        LOGI("[setFSRVersion] Rebuilding context 0x%llX: %s -> %s",
             (unsigned long long)handle, VersionToStringLocal(oldVersion), VersionToStringLocal(newVersion));

        // Destroy the old manager (releases all version-specific backend contexts).
        FSRManager_Destroy(reinterpret_cast<FSR3Context>(ctx->managerContext));
        ctx->managerContext = nullptr;

        // Re-create the manager with the new preferred version.
        FSRManagerConfig config = {};
        config.preferredVersion = static_cast<FSRVersion>(newVersion);
        config.qualityMode = static_cast<FSR3QualityMode>(ctx->qualityMode);
        config.enableFrameGeneration = frameGen;
        config.enableAutoExposure = true;
        config.sharpness = sharpness;
        config.enableVSync = false;
        config.maxHistoryFrames = 8;
        config.enableDebugMode = g_debugModeEnabled.load();

        FSR3Context newManager = nullptr;
        FSR3Result result = FSRManager_Create(&config, &newManager);
        if (result != FSR3_OK || newManager == nullptr) {
            LOGE("[setFSRVersion] FSRManager_Create failed: result=%d, context 0x%llX left without manager",
                 result, (unsigned long long)handle);
            ctx->initialized = false;
            continue;
        }

        // Initialize the selected version's backend context.
        FSR3InitParams initParams = {};
        initParams.renderWidth = rw;
        initParams.renderHeight = rh;
        initParams.outputWidth = ow;
        initParams.outputHeight = oh;
        initParams.device = reinterpret_cast<void*>(vkDevice);
        initParams.physicalDevice = reinterpret_cast<void*>(vkPhysicalDevice);
        initParams.flags = FSR3_INIT_FLAG_ENABLE_AUTO_EXPOSURE;
        initParams.sharpness = sharpness;
        initParams.enableFrameGeneration = frameGen ? 1 : 0;
        initParams.enableSharpening = 1;
        initParams.enableAutoExposure = 1;
        initParams.nearPlane = 0.1f;
        initParams.farPlane = 1000.0f;

        result = FSRManager_InitializeVersion(newManager, &initParams);
        if (result != FSR3_OK) {
            LOGE("[setFSRVersion] FSRManager_InitializeVersion failed: result=%d, falling back", result);
            FSRManager_Destroy(newManager);
            ctx->initialized = false;
            continue;
        }

        // Commit the new manager.
        ctx->managerContext = newManager;
        FSRManagerContextInternal* mgr = reinterpret_cast<FSRManagerContextInternal*>(newManager);
        ctx->currentVersion = static_cast<int>(mgr->currentVersion);
        ctx->initialized = true;
        g_managerContexts[handle] = newManager;
        g_activeManager = mgr;

        LOGI("[setFSRVersion] Context 0x%llX rebuilt: %s -> %s",
             (unsigned long long)handle, VersionToStringLocal(oldVersion),
             VersionToStringLocal(static_cast<FSRVersion>(ctx->currentVersion)));
        rebuilt++;
    }

    LOGI("[setFSRVersion] Rebuilt %d context(s) to %s", rebuilt, VersionToStringLocal(newVersion));
}

