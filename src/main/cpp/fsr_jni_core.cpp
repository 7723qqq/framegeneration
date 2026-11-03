/**
 * @file fsr_jni_core.cpp
 * @brief FSR JNI Core - Core initialization and lifecycle management
 * 
 * Contains:
 * - JNI_OnLoad
 * - Library initialization/cleanup
 * - Version information
 * - Status queries
 */

#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr_jni_shared_globals.h"
#include "fsr3_core_manager.h"  // for framegen::fsr3::FSR3Config
#include "fsr3_vulkan_utils.h"  // for SetShaderSearchPath (P1-01 fix)

// Forward declarations for cleanup functions in split JNI files
extern void CleanupInterpolationCache();

// ============================================================================
// Static variables
// ============================================================================

static bool g_fsrGlobalInitialized = false;
static std::mutex g_jniOnLoadMutex;

// ============================================================================
// FFX Assert callback
// ============================================================================

static void FFXAssertCallback(const char* message) {
    LOGE("[FFX_ASSERT] %s", message);
}

// ============================================================================
// JNI_OnLoad - Library loading entry point
// ============================================================================

extern "C" {

JNIEXPORT jint JNICALL JNI_OnLoad(JavaVM* vm, void* reserved) {
    std::lock_guard<std::mutex> lock(g_jniOnLoadMutex);
    LOGI("JNI_OnLoad called - FSR3 native library loading");

    ::g_jvm = vm;

    ffxAssertSetPrintingCallback(FFXAssertCallback);
    LOGI("JNI_OnLoad: FFX Assert callback set");

    if (g_fsrGlobalInitialized) {
        LOGI("JNI_OnLoad: FSR global already initialized");
    } else {
        LOGI("JNI_OnLoad: FSR global initialization deferred to first use");
        g_fsrGlobalInitialized = true;
    }

    g_fsrLibraryInitialized.store(true);
    LOGI("JNI_OnLoad completed - g_fsrLibraryInitialized set to true");
    return JNI_VERSION_1_8;
}

}  // extern "C"

// ============================================================================
// Core status queries
// ============================================================================

extern "C" {

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isNativeLibraryLoaded(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    bool loaded = g_fsrLibraryInitialized.load();
    if (!loaded) {
        LOGD("[isNativeLibraryLoaded] Library not yet loaded");
    }
    return loaded ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeIsFSR3Initialized__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    bool initialized = g_fsrLibraryInitialized.load();
    if (!initialized) {
        LOGD("[isInitialized] FSR not yet initialized");
    }
    return initialized ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_getBackendName(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    LOGD("[getBackendName] Backend name requested");
    jstring result = env->NewStringUTF("Vulkan/OpenGL Interop");
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (!result) {
        LOGE("getBackendName: NewStringUTF failed");
        return nullptr;
    }
    return result;
}

JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVersion(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    LOGD("[getVersion] Version requested");
    jstring result = env->NewStringUTF("3.1.5");
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (!result) {
        LOGE("getVersion: NewStringUTF failed");
        return nullptr;
    }
    return result;
}

JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetFSR3Version(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    LOGD("[getFSR3Version] FSR3 version requested");
    jstring result = env->NewStringUTF("FSR3 v3.1.5");
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (!result) {
        LOGE("getFSR3Version: NewStringUTF failed");
        return nullptr;
    }
    return result;
}

JNIEXPORT jstring JNICALL Java_com_framegeneration_fsr3_FSR3Native_getNativeBuildInfo(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    LOGD("[getNativeBuildInfo] Build info requested");
    // P2-06 Fix: Use compiler-provided __DATE__ and __TIME__ macros instead of hardcoded date
    char buildInfo[128];
    snprintf(buildInfo, sizeof(buildInfo), "FSR3 JNI Build %s %s", __DATE__, __TIME__);
    jstring result = env->NewStringUTF(buildInfo);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (!result) {
        LOGE("getNativeBuildInfo: NewStringUTF failed");
        return nullptr;
    }
    return result;
}

}  // extern "C"

// ============================================================================
// Get window handle (Windows platform)
// ============================================================================

extern "C" {

#ifdef _WIN32

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getWindowHandle__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    LOGD("[getWindowHandle] Searching for Minecraft window handle");
    
    HWND hwnd = nullptr;

    hwnd = FindWindowW(L"GLFW30", nullptr);
    if (hwnd) {
        LOGD("getWindowHandle: Found GLFW30 window: %p", hwnd);
        return reinterpret_cast<jlong>(hwnd);
    }

    hwnd = FindWindowW(L"LWJGL", nullptr);
    if (hwnd) {
        LOGD("getWindowHandle: Found LWJGL window: %p", hwnd);
        return reinterpret_cast<jlong>(hwnd);
    }

    hwnd = FindWindowW(L"Java", nullptr);
    if (hwnd) {
        DWORD processId = 0;
        GetWindowThreadProcessId(hwnd, &processId);
        if (processId == GetCurrentProcessId()) {
            LOGD("getWindowHandle: Found Java window for current process: %p", hwnd);
            return reinterpret_cast<jlong>(hwnd);
        }
    }

    char windowTitle[256] = {0};
    hwnd = GetActiveWindow();
    if (hwnd) {
        GetWindowTextA(hwnd, windowTitle, sizeof(windowTitle) - 1);
        if (strstr(windowTitle, "Minecraft") != nullptr) {
            LOGD("getWindowHandle: Found Minecraft window by title: %p", hwnd);
            return reinterpret_cast<jlong>(hwnd);
        }
    }

    LOGW("[getWindowHandle] Minecraft window not found");
    return 0;
}

#else

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getWindowHandle__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    LOGW("[getWindowHandle] Not implemented on this platform");
    return 0;
}

#endif

}  // extern "C"

// ============================================================================
// Core initialization
// ============================================================================

extern "C" {

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInitialize__IIIIZZ(
    JNIEnv* env, jclass clazz, jint renderWidth, jint renderHeight, jint displayWidth, jint displayHeight,
    jboolean enableFrameGen, jboolean enableDebug) {
    FSR_JNI_ENV_CHECK(env, 0);
    
    LOGI("[initialize] FSR3 initialization requested: %dx%d -> %dx%d, frameGen=%d, debug=%d",
         renderWidth, renderHeight, displayWidth, displayHeight,
         enableFrameGen, enableDebug);
    
    SetDebugMode(enableDebug == JNI_TRUE);
    g_debugModeEnabled.store(IsDebugMode());
    
    LOGI("FSR3 initialize: %dx%d -> %dx%d, frameGen=%d, debug=%d",
         renderWidth, renderHeight, displayWidth, displayHeight,
         enableFrameGen, enableDebug);
    
    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE || 
        fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice() == VK_NULL_HANDLE) {
        LOGE("[FSR3] Vulkan not initialized. Call initializeVulkanBackend first!");
        return 0;
    }
    
    framegen::fsr3::FSR3Config config = {};
    config.renderWidth = static_cast<uint32_t>(renderWidth);
    config.renderHeight = static_cast<uint32_t>(renderHeight);
    config.displayWidth = static_cast<uint32_t>(displayWidth);
    config.displayHeight = static_cast<uint32_t>(displayHeight);
    config.enableFrameGeneration = (enableFrameGen == JNI_TRUE);
    config.enableHDR = false;
    config.enableDebugChecking = (enableDebug == JNI_TRUE);
    
    auto& fsr3Manager = framegen::fsr3::FSR3CoreManager::GetInstance();
    
    if (!fsr3Manager.Initialize(
            fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getInstance(),
            fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(),
            fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(),
            fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue(),
            fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 
            config)) {
        LOGE("[FSR3] FSR3CoreManager::Initialize failed!");
        return 0;
    }
    
    jlong handle = g_nextManagerHandle.fetch_add(1);
    
    auto jniCtx = std::make_unique<FSRJniContext>();
    jniCtx->initialized = true;
    jniCtx->frameGenerationEnabled = (enableFrameGen == JNI_TRUE);
    jniCtx->renderWidth = static_cast<uint32_t>(renderWidth);
    jniCtx->renderHeight = static_cast<uint32_t>(renderHeight);
    jniCtx->outputWidth = static_cast<uint32_t>(displayWidth);
    jniCtx->outputHeight = static_cast<uint32_t>(displayHeight);
    
    {
        std::lock_guard<std::mutex> lock(getFsrJniMutex());
        g_jniContexts[handle] = std::move(jniCtx);
    }
    
    g_fsrLibraryInitialized.store(true);
    
    LOGI("FSR3 initialized successfully: handle=%lld", handle);
    
    return handle;
}

}  // extern "C"

// ============================================================================
// Core cleanup
// ============================================================================

extern "C" {

// P1-01 Fix: Set the shader resource path so native code can find .spv files
// at runtime (when running from a JAR, the hardcoded relative paths don't work).
// Java extracts the shaders to a temp directory and passes the path here.
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setShaderResourcePath(
    JNIEnv* env, jclass clazz, jstring path) {
    FSR_JNI_ENV_CHECK_VOID(env);
    if (path == nullptr) {
        LOGW("[setShaderResourcePath] path is null, ignoring");
        return;
    }
    const char* pathStr = env->GetStringUTFChars(path, nullptr);
    if (pathStr == nullptr) {
        LOGE("[setShaderResourcePath] GetStringUTFChars failed");
        return;
    }
    std::string stdPath(pathStr);
    env->ReleaseStringUTFChars(path, pathStr);
    fsr3::vulkan_utils::SetShaderSearchPath(stdPath);
    LOGI("[setShaderResourcePath] Shader path set to: %s", stdPath.c_str());
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCleanup__(JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    LOGI("[cleanup] Starting FSR3 native cleanup");
    
    // Cleanup FSR3 Core Manager
    framegen::fsr3::FSR3CoreManager::GetInstance().Cleanup();
    
    // Cleanup fence pool
    VkDevice device = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
    if (device != VK_NULL_HANDLE) {
        g_fencePool.cleanup(device);
    }
    
    g_fsrLibraryInitialized.store(false);
    
    LOGI("[cleanup] FSR3 native cleanup completed");
}

// P1-01 Fix: cleanupFSR3Native() JNI implementation removed — Java side now delegates to cleanup().

}  // extern "C"

// ============================================================================
// Shutdown handling
// ============================================================================

extern "C" {

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_shutdown__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    LOGI("[shutdown] FSR3 shutdown requested");
    
    Java_com_framegeneration_fsr3_FSR3Native_nativeCleanup__(env, clazz);
    
    LOGI("[shutdown] FSR3 shutdown completed");
}

}  // extern "C"

// ============================================================================
// Get supported FSR versions
// ============================================================================

extern "C" {

JNIEXPORT jintArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetSupportedFSRVersions(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    
    jint versions[] = {1, 2, 3, 4};  // FSR1, FSR2, FSR3, FSR4
    jintArray result = env->NewIntArray(4);
    if (result) {
        env->SetIntArrayRegion(result, 0, 4, versions);
        FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    }
    
    return result;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_getCurrentFSRVersion(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    return GetFSRVersion();
}

}  // extern "C"

// ============================================================================
// JNI_OnUnload - Library unloading entry point (moved from fsr_jni_impl.cpp in Round 8)
// ============================================================================

extern "C" {

JNIEXPORT void JNICALL JNI_OnUnload(JavaVM* vm, void* reserved) {
    LOGI("JNI_OnUnload called - FSR3 native library unloading");

    std::lock_guard<std::mutex> outerLock(getFsrJniMutex());

    g_fsrLibraryInitialized.store(false);

    for (auto& pair : g_jniContexts) {
        if (pair.second) {
            if (pair.second->managerContext) {
                FSRManager_Destroy(reinterpret_cast<FSR3Context>(pair.second->managerContext));
                pair.second->managerContext = nullptr;
            }
            pair.second.reset();
        }
    }
    g_jniContexts.clear();
    LOGI("JNI_OnUnload: Cleaned up JNI contexts");

    VkDevice device = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
    {
        std::lock_guard<std::mutex> vkImagesLock(g_vkSharedImagesMutex);
        for (auto& pair : g_vkSharedImages) {
            // Destroy VkImage if we own it
            if (pair.second.vkImageId != 0 && device != VK_NULL_HANDLE) {
                VkImage vkImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(pair.second.vkImageId));
                vkDestroyImage(device, vkImage, nullptr);
                pair.second.vkImageId = 0;
            }
            if (pair.second.deviceMemory != VK_NULL_HANDLE && device != VK_NULL_HANDLE) {
                vkFreeMemory(device, pair.second.deviceMemory, nullptr);
                pair.second.deviceMemory = VK_NULL_HANDLE;
            }
            // Close Win32 handle if present
#ifdef _WIN32
            if (pair.second.handle != nullptr) {
                CloseHandle(static_cast<HANDLE>(pair.second.handle));
                pair.second.handle = nullptr;
            }
#endif
        }
        g_vkSharedImages.clear();
    }
    LOGI("JNI_OnUnload: Cleaned up Vulkan shared images (including VkImage and Win32 handles)");

    {
        std::lock_guard<std::mutex> trackedViewsLock(g_trackedImageViewsMutex);
        for (VkImageView imageView : g_trackedImageViews) {
            if (imageView != VK_NULL_HANDLE && device != VK_NULL_HANDLE) {
                vkDestroyImageView(device, imageView, nullptr);
                LOGD("JNI_OnUnload: Destroyed tracked VkImageView");
            }
        }
        g_trackedImageViews.clear();
    }
    LOGI("JNI_OnUnload: Cleaned up tracked VkImageViews");

    // Cleanup FencePool (up to 8 VkFences)
    if (device != VK_NULL_HANDLE) {
        g_fencePool.cleanup(device);
        LOGI("JNI_OnUnload: Cleaned up FencePool");
    }

    // Cleanup interpolation cache (s_cachedOutputImage/Memory)
    CleanupInterpolationCache();
    LOGI("JNI_OnUnload: Cleaned up interpolation cache");

    LOGI("JNI_OnUnload: Cleaned up Vulkan interop texture cache");

    {
        std::lock_guard<std::mutex> managerLock(g_managerContextsMutex);
        g_managerContexts.clear();
    }

    if (g_registeredGLMemoryObjectsPtr) {
        g_registeredGLMemoryObjectsPtr.reset();
    }
    if (g_registeredGLSemaphoresPtr) {
        g_registeredGLSemaphoresPtr.reset();
    }

    g_nextManagerHandle.store(1);
    SetRenderScale(1.0f);
    SetHDREnabled(false);
    SetFrameGenerationEnabled(true);
    SetFSRVersion(3);
    g_depthBufferWidth.store(0);
    g_depthBufferHeight.store(0);
    g_useReverseZ.store(false);
    g_uiOpacity.store(1.0f);
    g_debugModeEnabled.store(false);
    SetFSR4Initialized(false);
    g_officialFSRInitialized.store(false);

    g_fallbackReason.clear();
    g_fsrFP8Supported = false;

    LOGI("JNI_OnUnload completed - All resources cleaned up");
}

}  // extern "C"
