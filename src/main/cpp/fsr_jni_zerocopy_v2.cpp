// Extracted from fsr_jni_impl.cpp (Round 6 - extended cluster)
// FSR3 Zero-Copy (extended cluster)
// 25 JNI functions

#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr_jni_shared_globals.h"
#include "ffx_opengl_backend.h"

// ============================================================================
// Local Win32 semaphore registry (was static in fsr_jni_impl.cpp; moved here).
// ============================================================================
#ifdef _WIN32
struct Win32SemaphoreInfo {
    GLuint glSemaphore;
    HANDLE win32Handle;
    bool imported;
};
#else
struct Win32SemaphoreInfo {
    GLuint glSemaphore;
    int win32Handle;
    bool imported;
};
#endif

static std::map<GLuint, Win32SemaphoreInfo> g_glSemaphoreRegistry;
static std::mutex g_semaphoreRegistryMutex;

// GL sync function pointers and registry (moved from fsr_jni_impl.cpp).
#ifndef glFenceSync
#define glFenceSync(c, f) FSR3OpenGL::GLExtensions::glFenceSync(c, f)
#endif
#ifndef glDeleteSync
#define glDeleteSync(s) FSR3OpenGL::GLExtensions::glDeleteSync(s)
#endif
#ifndef glClientWaitSync
#define glClientWaitSync(s, f, t) FSR3OpenGL::GLExtensions::glClientWaitSync(s, f, t)
#endif

bool g_glSyncFunctionsLoaded = false;
static std::map<jlong, void*> g_glFenceMap;
static std::atomic<jlong> g_nextFenceHandle{1};
static std::mutex g_glFenceMapMutex;

void EnsureGLSyncFunctionsLoaded() {
    if (g_glSyncFunctionsLoaded) return;
    g_glSyncFunctionsLoaded = FSR3OpenGL::GLExtensions::Initialize();
    if (!g_glSyncFunctionsLoaded) {
        LOGE("[EnsureGLSyncFunctionsLoaded] GL extensions initialization failed");
    }
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getGLTimelineSemaphore__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    jlong sem = static_cast<jlong>(framegen::zerocopy::GetZeroCopyResources().glTimelineSemaphore);
    if (sem == 0) {
        LOGD("[getGLTimelineSemaphore] GL timeline semaphore is 0 (not yet created or invalid)");
    }
    return sem;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVkTimelineSemaphore__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    jlong handle = reinterpret_cast<jlong>(framegen::zerocopy::GetZeroCopyResources().semaphoreSharedHandle);
    if (handle == 0) {
        LOGD("[getVkTimelineSemaphoreHandle] Vk timeline semaphore shared handle is 0 (not yet created or invalid)");
    }
    return handle;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSRWithSync(
    JNIEnv* env, jclass clazz, jlong colorTex, jlong depthTex, jint width, jint height,
    jint displayW, jint displayH, jlong waitSem, jlong signalSem) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    
    LOGD("[dispatchFSRWithSync] Called: %dx%d -> %dx%d", width, height, displayW, displayH);
    
    auto& manager = framegen::zerocopy::GetZeroFrameSyncManager();
    if (!manager.initialized) {
        LOGW("[dispatchFSRWithSync] FrameSync manager not initialized, call initializeFrameSync first");
        return JNI_FALSE;
    }

    // Complete ZeroFrameSync lifecycle: beginFrame -> execute -> endFrame -> present
    manager.beginFrame();

    auto& res = framegen::zerocopy::GetZeroCopyResources();
    bool success = framegen::zerocopy::ExecuteZeroCopyFSRPipeline(
        static_cast<GLuint>(colorTex),
        static_cast<GLuint>(colorTex),
        res.inputVkImage,
        res.outputVkImage,
        width, height,
        displayW, displayH,
        0.0f, 0.0f, 16.67f, 0.8f, false
    );

    if (!success) {
        LOGE("[dispatchFSRWithSync] ExecuteZeroCopyFSRPipeline failed: %dx%d -> %dx%d",
             width, height, displayW, displayH);
    }

    if (success) {
        success = manager.endFrame();
        if (!success) {
            LOGE("[dispatchFSRWithSync] endFrame failed");
        } else {
            manager.present();
        }
    }

    return success ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeFSR3ZeroCopy__IIII(
    JNIEnv* env, jclass clazz, jint renderW, jint renderH, jint displayW, jint displayH) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    if (renderW <= 0 || renderH <= 0 || displayW <= 0 || displayH <= 0) {
        LOGE("[initializeFSR3ZeroCopy] Invalid dimensions: %dx%d -> %dx%d",
             renderW, renderH, displayW, displayH);
        return JNI_FALSE;
    }

    // NOTE: no outer getFsrJniMutex() guard here on purpose. It aliases the
    // same global mutex that InitializeZeroCopyInterop locks internally;
    // holding both on one thread throws resource-deadlock (EDEADLK).

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[initializeFSR3ZeroCopy] Vulkan device not initialized");
        return JNI_FALSE;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice() == VK_NULL_HANDLE) {
        LOGE("[initializeFSR3ZeroCopy] Vulkan physical device not initialized");
        return JNI_FALSE;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getInstance() == VK_NULL_HANDLE) {
        LOGE("[initializeFSR3ZeroCopy] Vulkan instance not initialized");
        return JNI_FALSE;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue() == VK_NULL_HANDLE) {
        LOGE("[initializeFSR3ZeroCopy] Vulkan queue not initialized");
        return JNI_FALSE;
    }

    bool success = false;
    try {
        success = framegen::zerocopy::InitializeZeroCopyInterop(
            fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(),
            fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(),
            fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getInstance(),
            fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue(),
            fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueueFamilyIndex(),
            renderW,
            renderH,
            displayW,
            displayH
        );
    } catch (const std::exception& e) {
        LOGE("[initializeFSR3ZeroCopy] C++ exception: type=%s what=%s", typeid(e).name(), e.what());
        return JNI_FALSE;
    } catch (...) {
        LOGE("[initializeFSR3ZeroCopy] Unknown C++ exception during init");
        return JNI_FALSE;
    }

    if (!success) {
        LOGE("[initializeFSR3ZeroCopy] InitializeZeroCopyInterop failed");
        return JNI_FALSE;
    }

    LOGI("[initializeFSR3ZeroCopy] Zero-copy initialized: %dx%d -> %dx%d",
         renderW, renderH, displayW, displayH);
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3ZeroCopy(
    JNIEnv* env, jclass clazz,
    jlong colorTex, jlong depthTex, jlong motionTex, jlong reactiveTex, jlong transparencyTex, jlong outputTex,
    jint reactiveGlTexture, jint transparencyGlTexture,
    jfloat jitterX, jfloat jitterY, jfloat sharpness, jfloat deltaTime, jboolean reset,
    jfloat cameraNear, jfloat cameraFar, jfloat cameraFovVerticalRadians) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    LOGD("[dispatchFSR3ZeroCopy] color=0x%llX output=0x%llX reactive=0x%llX transparency=0x%llX dt=%.3f",
         (unsigned long long)colorTex, (unsigned long long)outputTex,
         (unsigned long long)reactiveTex, (unsigned long long)transparencyTex, deltaTime);
    auto& res = framegen::zerocopy::GetZeroCopyResources();
    auto toVkImage = [](jlong handle) {
        return handle != 0 ? reinterpret_cast<VkImage>(static_cast<uintptr_t>(handle)) : VK_NULL_HANDLE;
    };
    bool success = framegen::zerocopy::ExecuteZeroCopyFSRPipelineEx(
        static_cast<GLuint>(colorTex), static_cast<GLuint>(outputTex),
        res.inputVkImage, res.outputVkImage,
        res.renderWidth, res.renderHeight, res.displayWidth, res.displayHeight,
        jitterX, jitterY, deltaTime, sharpness, reset == JNI_TRUE,
        toVkImage(depthTex), toVkImage(motionTex), toVkImage(reactiveTex), toVkImage(transparencyTex),
        static_cast<GLuint>(reactiveGlTexture), static_cast<GLuint>(transparencyGlTexture),
        cameraNear, cameraFar, cameraFovVerticalRadians,
        VK_NULL_HANDLE, VK_NULL_HANDLE);
    if (!success) {
        LOGW("[dispatchFSR3ZeroCopy] ExecuteZeroCopyFSRPipeline failed (sharpness=%.2f, dt=%.2f)", sharpness, deltaTime);
    }
    return success ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_cleanupFSR3ZeroCopy__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    LOGI("[cleanupFSR3ZeroCopy] Cleaning up zero-copy resources");
    // Full teardown: shared images/views, GL textures/memory objects,
    // semaphores, FSR3 upscaler context and command pool. Previously only
    // the frame-sync manager was cleaned, leaking the whole set on every
    // resolution rebuild. Must run on the render thread (destroys GL objects).
    framegen::zerocopy::GetZeroFrameSyncManager().Cleanup();
    LOGI("[cleanupFSR3ZeroCopy] Cleanup complete");
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeImportSemaphoreWin32Handle(
    JNIEnv* env, jclass clazz, jint glSemaphore, jlong win32Handle) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
#ifdef _WIN32
    std::lock_guard<std::mutex> jniLock(getFsrJniMutex());
    if (glSemaphore <= 0) {
        LOGE("[importSemaphoreWin32Handle] Invalid GL semaphore: %d", glSemaphore);
        return JNI_FALSE;
    }
    if (win32Handle == 0) {
        LOGE("[importSemaphoreWin32Handle] Invalid Win32 handle");
        return JNI_FALSE;
    }

    if (!FSR3OpenGL::GLExtensions::Initialize()) {
        LOGE("[importSemaphoreWin32Handle] GL semaphore extension not available");
        return JNI_FALSE;
    }

    if (!FSR3OpenGL::GLExtensions::glImportSemaphoreWin32HandleEXT ||
        !FSR3OpenGL::GLExtensions::glSemaphoreParameterui64vEXT) {
        LOGE("[importSemaphoreWin32Handle] Required GL semaphore function pointer null");
        return JNI_FALSE;
    }

    while (glGetError() != GL_NO_ERROR) {}
    GLuint64 semaphoreType = GL_SEMAPHORE_TYPE_BINARY_EXT;
    FSR3OpenGL::GLExtensions::glSemaphoreParameterui64vEXT(
        glSemaphore, GL_SEMAPHORE_TYPE_EXT, &semaphoreType);
    GLenum glError = glGetError();
    if (glError == GL_NO_ERROR) {
        FSR3OpenGL::GLExtensions::glImportSemaphoreWin32HandleEXT(
            glSemaphore, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, (void*)(uintptr_t)win32Handle);
        glError = glGetError();
    }
    if (glError != GL_NO_ERROR) {
        LOGE("[importSemaphoreWin32Handle] glImportSemaphoreWin32HandleEXT failed: 0x%X", glError);
        return JNI_FALSE;
    }

    {
        std::lock_guard<std::mutex> lock(g_semaphoreRegistryMutex);
        Win32SemaphoreInfo info = {};
        info.glSemaphore = static_cast<GLuint>(glSemaphore);
        info.win32Handle = (HANDLE)(uintptr_t)win32Handle;
        info.imported = true;
        g_glSemaphoreRegistry[glSemaphore] = info;
    }
    {
        std::lock_guard<std::mutex> registryLock(g_registeredGLObjectsMutex);
        EnsureGLObjectRegistries();
        g_registeredGLSemaphoresPtr->insert(static_cast<GLuint>(glSemaphore));
    }

    LOGI("[importSemaphoreWin32Handle] Successfully imported GL semaphore=%d, Win32 handle=0x%llX",
         glSemaphore, (unsigned long long)win32Handle);
    return JNI_TRUE;
#else
    LOGW("[importSemaphoreWin32Handle] Not supported on non-Windows platforms");
    return JNI_FALSE;
#endif
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeRegisterGLMemoryObject(
    JNIEnv* env, jclass clazz, jint glMemoryObject) {
    FSR_JNI_ENV_CHECK_VOID(env);
    if (glMemoryObject == 0) {
        LOGW("[registerGLMemoryObject] Invalid GL memory object=0");
        return;
    }
    std::lock_guard<std::mutex> lock(g_registeredGLObjectsMutex);
    EnsureGLObjectRegistries();
    g_registeredGLMemoryObjectsPtr->insert(static_cast<GLuint>(glMemoryObject));
    LOGI("[registerGLMemoryObject] Registered GL memory object: %u", glMemoryObject);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeRegisterGLSemaphore(
    JNIEnv* env, jclass clazz, jint glSemaphore) {
    FSR_JNI_ENV_CHECK_VOID(env);
    if (glSemaphore == 0) {
        LOGW("[registerGLSemaphore] Invalid GL semaphore=0");
        return;
    }
    std::lock_guard<std::mutex> lock(g_registeredGLObjectsMutex);
    EnsureGLObjectRegistries();
    g_registeredGLSemaphoresPtr->insert(static_cast<GLuint>(glSemaphore));
    LOGI("[registerGLSemaphore] Registered GL semaphore: %u", glSemaphore);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getCurrentCommandBuffer(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE || fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool() == VK_NULL_HANDLE) {
        LOGW("[getCurrentCommandBuffer] Vulkan not initialized");
        return 0;
    }

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool();
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer cmdBuffer = VK_NULL_HANDLE;
    VkResult result = vkAllocateCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &allocInfo, &cmdBuffer);
    if (result != VK_SUCCESS) {
        LOGE("[getCurrentCommandBuffer] vkAllocateCommandBuffers failed: %d", result);
        return 0;
    }

    jlong handle = reinterpret_cast<jlong>(cmdBuffer);
    LOGD("[getCurrentCommandBuffer] Allocated command buffer: 0x%llX (caller must free via freeCommandBuffer)", (unsigned long long)handle);
    return handle;
}

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_computeJitterOffset(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    jfloatArray result = env->NewFloatArray(2);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (result) {
        jfloat jitter[2] = {g_jitterX.load(), g_jitterY.load()};
        env->SetFloatArrayRegion(result, 0, 2, jitter);
        FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    }
    return result;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setSharpnessZeroCopy(
    JNIEnv* env, jclass clazz, jfloat sharpness) {
    FSR_JNI_ENV_CHECK_VOID(env);
    SetSharpness(std::max(0.0f, std::min(2.0f, sharpness)));
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_updateFSR3ResolutionZeroCopy(
    JNIEnv* env, jclass clazz, jint renderWidth, jint renderHeight, jint displayWidth, jint displayHeight) {
    FSR_JNI_ENV_CHECK_VOID(env);
    SetRenderWidth(static_cast<uint32_t>(renderWidth));
    SetRenderHeight(static_cast<uint32_t>(renderHeight));
    SetDisplayWidth(static_cast<uint32_t>(displayWidth));
    SetDisplayHeight(static_cast<uint32_t>(displayHeight));
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVulkanImageHandle(
    JNIEnv* env, jclass clazz, jlong image) {
    FSR_JNI_ENV_CHECK(env, 0);
    if (image == 0) {
        LOGE("[getVulkanImageHandle] Invalid image handle: 0");
        return 0;
    }

    VkImage vkImage = reinterpret_cast<VkImage>(image);
    if (vkImage == VK_NULL_HANDLE) {
        LOGE("[getVulkanImageHandle] VK_NULL_HANDLE image");
        return 0;
    }

    return image;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3ZeroCopyWithSemaphores(
    JNIEnv* env, jclass clazz, jlong colorTex, jlong depthTex, jlong motionTex, jlong outputTex,
    jlong renderCompleteSem, jlong fsrCompleteSem, jfloat jitterX, jfloat jitterY, jfloat sharpness, jfloat deltaTime) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    // Debt fix: externally supplied semaphores are now honored instead of
    // being silently dropped.
    auto& res = framegen::zerocopy::GetZeroCopyResources();
    VkImage depthImage = (depthTex != 0)
        ? reinterpret_cast<VkImage>(static_cast<uintptr_t>(depthTex)) : VK_NULL_HANDLE;
    VkImage motionImage = (motionTex != 0)
        ? reinterpret_cast<VkImage>(static_cast<uintptr_t>(motionTex)) : VK_NULL_HANDLE;
    VkSemaphore waitSem = (renderCompleteSem != 0)
        ? reinterpret_cast<VkSemaphore>(static_cast<uintptr_t>(renderCompleteSem)) : VK_NULL_HANDLE;
    VkSemaphore signalSem = (fsrCompleteSem != 0)
        ? reinterpret_cast<VkSemaphore>(static_cast<uintptr_t>(fsrCompleteSem)) : VK_NULL_HANDLE;
    bool success = framegen::zerocopy::ExecuteZeroCopyFSRPipelineEx(
        static_cast<GLuint>(colorTex),
        static_cast<GLuint>(outputTex),
        res.inputVkImage,
        res.outputVkImage,
        res.renderWidth, res.renderHeight, res.displayWidth, res.displayHeight,
        jitterX, jitterY, deltaTime, sharpness, false,
        depthImage, motionImage, VK_NULL_HANDLE, VK_NULL_HANDLE,
        0, 0, 0.0f, 0.0f, 0.0f,
        waitSem, signalSem);
    if (!success) {
        LOGW("[dispatchFSR3ZeroCopyWithSemaphores] ExecuteZeroCopyFSRPipeline failed (sharpness=%.2f, dt=%.2f)", sharpness, deltaTime);
    }
    return success ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchFSR3ZeroCopyWithSemaphoresEx(
    JNIEnv* env, jclass clazz, jlong colorTex, jlong depthTex, jlong motionTex, jlong outputTex,
    jfloat jitterX, jfloat jitterY, jfloat sharpness, jfloat deltaTime, jboolean reset,
    jlong renderCompleteSem, jlong fsrCompleteSem) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    // Debt fix: externally supplied semaphores are now honored instead of
    // being silently dropped.
    auto& res = framegen::zerocopy::GetZeroCopyResources();
    VkImage depthImage = (depthTex != 0)
        ? reinterpret_cast<VkImage>(static_cast<uintptr_t>(depthTex)) : VK_NULL_HANDLE;
    VkImage motionImage = (motionTex != 0)
        ? reinterpret_cast<VkImage>(static_cast<uintptr_t>(motionTex)) : VK_NULL_HANDLE;
    VkSemaphore waitSem = (renderCompleteSem != 0)
        ? reinterpret_cast<VkSemaphore>(static_cast<uintptr_t>(renderCompleteSem)) : VK_NULL_HANDLE;
    VkSemaphore signalSem = (fsrCompleteSem != 0)
        ? reinterpret_cast<VkSemaphore>(static_cast<uintptr_t>(fsrCompleteSem)) : VK_NULL_HANDLE;
    bool success = framegen::zerocopy::ExecuteZeroCopyFSRPipelineEx(
        static_cast<GLuint>(colorTex),
        static_cast<GLuint>(outputTex),
        res.inputVkImage,
        res.outputVkImage,
        res.renderWidth, res.renderHeight, res.displayWidth, res.displayHeight,
        jitterX, jitterY, deltaTime, sharpness, reset == JNI_TRUE,
        depthImage, motionImage, VK_NULL_HANDLE, VK_NULL_HANDLE,
        0, 0, 0.0f, 0.0f, 0.0f,
        waitSem, signalSem);
    if (!success) {
        LOGW("[dispatchFSR3ZeroCopyWithSemaphoresEx] ExecuteZeroCopyFSRPipeline failed (sharpness=%.2f, dt=%.2f)", sharpness, deltaTime);
    }
    return success ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeWaitForGLFence(
    JNIEnv* env, jclass clazz, jlong fenceHandle, jlong timeoutNanos) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    if (fenceHandle == 0) {
        LOGE("waitForGLFence: invalid fence handle");
        return JNI_FALSE;
    }

    EnsureGLSyncFunctionsLoaded();
    if (!g_glSyncFunctionsLoaded) {
        LOGE("waitForGLFence: GL sync functions not loaded");
        return JNI_FALSE;
    }

    void* sync = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_glFenceMapMutex);
        auto it = g_glFenceMap.find(fenceHandle);
        if (it == g_glFenceMap.end()) {
            LOGE("waitForGLFence: fenceHandle %lld not found", (long long)fenceHandle);
            return JNI_FALSE;
        }
        sync = reinterpret_cast<void*>(it->second);
    }

    if (sync == nullptr) {
        LOGE("waitForGLFence: GLsync is null");
        return JNI_FALSE;
    }

    GLenum result = glClientWaitSync((GLsync)sync, GL_SYNC_FLUSH_COMMANDS_BIT, static_cast<GLuint64>(timeoutNanos));

    if (result == GL_TIMEOUT_EXPIRED) {
        LOGW("waitForGLFence: timeout (fenceHandle=%lld, timeout=%lld ns)",
             (long long)fenceHandle, (long long)timeoutNanos);
        return JNI_FALSE;
    }

    if (result == GL_WAIT_FAILED) {
        GLenum glError = glGetError();
        LOGE("waitForGLFence: GL_WAIT_FAILED, error=0x%X", glError);
        return JNI_FALSE;
    }

    LOGD("waitForGLFence: success (fenceHandle=%lld)", (long long)fenceHandle);
    return JNI_TRUE;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCreateGLFence(
    JNIEnv* env, jclass clazz, jboolean signaled) {
    FSR_JNI_ENV_CHECK(env, 0);
    EnsureGLSyncFunctionsLoaded();
    if (!g_glSyncFunctionsLoaded) {
        LOGE("createGLFence: GL sync functions not loaded");
        return 0;
    }

    GLsync sync = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    if (sync == nullptr) {
        LOGE("createGLFence: glFenceSync creation failed");
        return 0;
    }

    GLenum glError = glGetError();
    if (glError != GL_NO_ERROR) {
        LOGE("createGLFence: glFenceSync error: 0x%X", glError);
        glDeleteSync(sync);
        return 0;
    }

    jlong handle = g_nextFenceHandle.fetch_add(1);
    {
        std::lock_guard<std::mutex> lock(g_glFenceMapMutex);
        g_glFenceMap[handle] = sync;
    }

    LOGD("createGLFence: handle=%lld, sync=%p", (long long)handle, sync);
    return handle;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDestroyGLFence(
    JNIEnv* env, jclass clazz, jlong fenceHandle) {
    FSR_JNI_ENV_CHECK_VOID(env);
    if (fenceHandle == 0) {
        LOGW("destroyGLFence: invalid fence handle (handle=0)");
        return;
    }

    void* sync = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_glFenceMapMutex);
        auto it = g_glFenceMap.find(fenceHandle);
        if (it == g_glFenceMap.end()) {
            LOGW("destroyGLFence: fenceHandle %lld not found", (long long)fenceHandle);
            return;
        }
        sync = it->second;
        g_glFenceMap.erase(it);
    }

    if (sync != nullptr && g_glSyncFunctionsLoaded) {
        glDeleteSync((GLsync)sync);
        LOGD("destroyGLFence: handle=%lld destroyed", (long long)fenceHandle);
    }
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_getGLTimelineSemaphoreInt__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    
    if (g_glTimelineSemaphore == 0) {
        LOGW("[getGLTimelineSemaphoreInt] GL timeline semaphore not initialized");
        return 0;
    }
    
    return static_cast<jint>(g_glTimelineSemaphore);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_registerGLMemoryObjectNative__I(
    JNIEnv* env, jclass clazz, jint glMemoryObject) {
    FSR_JNI_ENV_CHECK_VOID(env);
    Java_com_framegeneration_fsr3_FSR3Native_nativeRegisterGLMemoryObject(env, clazz, glMemoryObject);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_registerGLSemaphoreNative__I(
    JNIEnv* env, jclass clazz, jint glSemaphore) {
    FSR_JNI_ENV_CHECK_VOID(env);
    Java_com_framegeneration_fsr3_FSR3Native_nativeRegisterGLSemaphore(env, clazz, glSemaphore);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_importSemaphoreWin32HandleNative(
    JNIEnv* env, jclass clazz, jint glSemaphore, jlong vkSemaphoreHandle) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    return Java_com_framegeneration_fsr3_FSR3Native_nativeImportSemaphoreWin32Handle(
        env, clazz, glSemaphore, vkSemaphoreHandle);
}

// [duplicate importSemaphoreWin32HandleNative stub removed]


JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeSetFSR3SharpnessZeroCopy(
    JNIEnv* env, jclass clazz, jfloat sharpness) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    float clampedSharpness = std::max(0.0f, std::min(1.0f, sharpness));
    SetSharpness(clampedSharpness);

    LOGI("[setFSR3SharpnessZeroCopy] Sharpness set to %.4f (input: %.4f)", clampedSharpness, sharpness);
}

// ============================================================================
// Zero-copy shared-set accessors: expose the native-owned input/output
// resources (created by InitializeZeroCopyInterop) to the Java layer so it
// adopts this set instead of building a parallel, disconnected one.
// The timeline semaphore stays internal; Java must never signal/wait it.
// ============================================================================

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_getZeroCopyInputGLTexture(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    auto& res = framegen::zerocopy::GetZeroCopyResources();
    if (!res.initialized || res.inputGlTexture == 0) {
        LOGW("[getZeroCopyInputGLTexture] Zero-copy input GL texture not available");
        return 0;
    }
    return static_cast<jint>(res.inputGlTexture);
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_getZeroCopyOutputGLTexture(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    auto& res = framegen::zerocopy::GetZeroCopyResources();
    if (!res.initialized || res.outputGlTexture == 0) {
        LOGW("[getZeroCopyOutputGLTexture] Zero-copy output GL texture not available");
        return 0;
    }
    return static_cast<jint>(res.outputGlTexture);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getZeroCopyInputVkImage(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    auto& res = framegen::zerocopy::GetZeroCopyResources();
    if (!res.initialized || res.inputVkImage == VK_NULL_HANDLE) {
        LOGW("[getZeroCopyInputVkImage] Zero-copy input VkImage not available");
        return 0;
    }
    return reinterpret_cast<jlong>(res.inputVkImage);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getZeroCopyOutputVkImage(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    auto& res = framegen::zerocopy::GetZeroCopyResources();
    if (!res.initialized || res.outputVkImage == VK_NULL_HANDLE) {
        LOGW("[getZeroCopyOutputVkImage] Zero-copy output VkImage not available");
        return 0;
    }
    return reinterpret_cast<jlong>(res.outputVkImage);
}

