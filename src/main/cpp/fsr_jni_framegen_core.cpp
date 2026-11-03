// Extracted from fsr_jni_impl.cpp (lines 3023-3327)
// Frame generation core: generateFrame, timing, UI composition
#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr_jni_shared_globals.h"  // For UICompositeResources
#include "ffx_opengl_backend.h"  // For OpenGL types and FBO functions
#include "gl_ext_types.h"          // For GL core functions (glIsEnabled, glViewport, etc.)

#include <chrono>

// External globals
extern std::atomic<uint64_t> g_frameGenCalls;
extern std::atomic<uint64_t> g_uiCompositeCalls;
extern std::atomic<bool> g_frameGenTimingActive;
extern std::chrono::high_resolution_clock::time_point g_frameGenTimingStart;
extern std::atomic<double> g_lastFrameGenTimeMs;
extern std::atomic<float> g_uiOpacity;
extern std::atomic<bool> g_uiCompositeInitialized;
extern UICompositeResources g_uiCompositeResources;
extern std::atomic<bool> g_uiBufferCleared;

// ============================================================================
// GL function indirection macros (compositeUI uses OpenGL FBO calls)
// ============================================================================
#ifndef glGenFramebuffers
#define glGenFramebuffers(n, f) FSR3OpenGL::GLExtensions::glGenFramebuffers(n, f)
#endif
#ifndef glDeleteFramebuffers
#define glDeleteFramebuffers(n, f) FSR3OpenGL::GLExtensions::glDeleteFramebuffers(n, f)
#endif
#ifndef glBindFramebuffer
#define glBindFramebuffer(t, f) FSR3OpenGL::GLExtensions::glBindFramebuffer(t, f)
#endif
#ifndef glCheckFramebufferStatus
#define glCheckFramebufferStatus(t) FSR3OpenGL::GLExtensions::glCheckFramebufferStatus(t)
#endif
#ifndef glFramebufferTexture2D
#define glFramebufferTexture2D(t, a, tt, tex, lvl) FSR3OpenGL::GLExtensions::glFramebufferTexture2D(t, a, tt, tex, lvl)
#endif
#ifndef glGenTextures
#define glGenTextures(n, t) FSR3OpenGL::GLExtensions::glGenTextures(n, t)
#endif
#ifndef glDeleteTextures
#define glDeleteTextures(n, t) FSR3OpenGL::GLExtensions::glDeleteTextures(n, t)
#endif
#ifndef glBindTexture
#define glBindTexture(t, tex) FSR3OpenGL::GLExtensions::glBindTexture(t, tex)
#endif
#ifndef glActiveTexture
#define glActiveTexture(tex) FSR3OpenGL::GLExtensions::glActiveTexture(tex)
#endif
// glIsEnabled, glViewport, glDisable, glEnable, glBlendFunc, glClearColor,
// glClear, glGetError, glMatrixMode, glPushMatrix, glPopMatrix, glLoadIdentity,
// glOrtho, glColor4f, glBegin, glEnd, glTexCoord2f, glVertex2f, glFlush,
// glGetIntegerv — these are OpenGL 1.0/1.1 core functions declared in
// <GL/gl.h>. They are NOT member functions of FSR3OpenGL::GLExtensions (which
// only holds extension loaders). The macros below are intentionally omitted
// so the core GL functions resolve directly.

// ============================================================================
// UICompositeResources method definitions (defined here because they require
// GL extension functions available via the macros above)
// ============================================================================

bool UICompositeResources::initialize(int w, int h) {
    if (initialized && width == w && height == h) return true;
    cleanup();

    width = w;
    height = h;

    glGenFramebuffers(1, &uiFBO);
    GLenum err = glGetError();
    if (err != GL_NO_ERROR || uiFBO == 0) {
        LOGE("[UICompositeResources] glGenFramebuffers failed: GL error 0x%X", err);
        uiFBO = 0;
        width = 0;
        height = 0;
        return false;
    }

    initialized = true;
    LOGI("[UICompositeResources] Initialized: %dx%d, fbo=%u", w, h, uiFBO);
    return true;
}

void UICompositeResources::cleanup() {
    if (uiFBO != 0) {
        glDeleteFramebuffers(1, &uiFBO);
        uiFBO = 0;
    }
    if (uiTexture != 0) {
        glDeleteTextures(1, &uiTexture);
        uiTexture = 0;
    }
    sceneTexture = 0;
    outputTexture = 0;
    tempFbo = 0;
    width = 0;
    height = 0;
    initialized = false;
}

// ============================================================================
// Frame generation core JNI functions (4 functions, ~300 lines)
// ============================================================================

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGenerateFrame(
    JNIEnv* env, jclass clazz, jlong currFrame, jlong prevFrame, jlong depthFrame) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    // DEBT NOTE: this function only performs layout transitions, submit and
    // counter bookkeeping. It does NOT invoke any AMD FFX frame-generation
    // entry point. Real interpolated pixels come from
    // OfficialFrameGenerationManager::dispatchFrameInterpolation
    // (nativeDispatchFrameInterpolationOfficial) or the GL shader fallback.
    {
        static bool warnOnce = false;
        if (!warnOnce) {
            warnOnce = true;
            LOGW("[generateFrame] bookkeeping-only path: no FFX frame-generation dispatch here; "
                 "real interpolation runs via nativeDispatchFrameInterpolationOfficial");
        }
    }
    if (currFrame == 0) {
        LOGE("[generateFrame] Invalid currFrame=0");
        return JNI_FALSE;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (!IsFrameGenerationEnabled()) {
        LOGW("[generateFrame] Frame generation not enabled");
        return JNI_FALSE;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGW("[generateFrame] Vulkan device not initialized");
        return JNI_FALSE;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue() == VK_NULL_HANDLE) {
        LOGW("[generateFrame] Vulkan queue not initialized");
        return JNI_FALSE;
    }

    VkImage currentImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(currFrame));
    VkImage previousImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(prevFrame));
    VkImage depthImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(depthFrame));

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool();
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer cmdBuffer = VK_NULL_HANDLE;
    VkResult result = vkAllocateCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &allocInfo, &cmdBuffer);
    if (result != VK_SUCCESS) {
        LOGE("[generateFrame] vkAllocateCommandBuffers failed: %d", result);
        return JNI_FALSE;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    result = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        LOGE("[generateFrame] vkBeginCommandBuffer failed: %d", result);
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        return JNI_FALSE;
    }

    VkImageMemoryBarrier currentBarrier = {};
    currentBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    currentBarrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    currentBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    currentBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    currentBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    currentBarrier.image = currentImage;
    currentBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    currentBarrier.subresourceRange.baseMipLevel = 0;
    currentBarrier.subresourceRange.levelCount = 1;
    currentBarrier.subresourceRange.baseArrayLayer = 0;
    currentBarrier.subresourceRange.layerCount = 1;
    currentBarrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    currentBarrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;

    vkCmdPipelineBarrier(cmdBuffer,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &currentBarrier);

    if (previousImage != VK_NULL_HANDLE) {
        VkImageMemoryBarrier prevBarrier = {};
        prevBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        prevBarrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        prevBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        prevBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        prevBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        prevBarrier.image = previousImage;
        prevBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        prevBarrier.subresourceRange.baseMipLevel = 0;
        prevBarrier.subresourceRange.levelCount = 1;
        prevBarrier.subresourceRange.baseArrayLayer = 0;
        prevBarrier.subresourceRange.layerCount = 1;
        prevBarrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        prevBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

        vkCmdPipelineBarrier(cmdBuffer,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &prevBarrier);
    }

    if (depthImage != VK_NULL_HANDLE) {
        VkImageMemoryBarrier depthBarrier = {};
        depthBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        depthBarrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        depthBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
        depthBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        depthBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        depthBarrier.image = depthImage;
        depthBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        depthBarrier.subresourceRange.baseMipLevel = 0;
        depthBarrier.subresourceRange.levelCount = 1;
        depthBarrier.subresourceRange.baseArrayLayer = 0;
        depthBarrier.subresourceRange.layerCount = 1;
        depthBarrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        depthBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

        vkCmdPipelineBarrier(cmdBuffer,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &depthBarrier);
    }

    result = vkEndCommandBuffer(cmdBuffer);
    if (result != VK_SUCCESS) {
        LOGE("[generateFrame] vkEndCommandBuffer failed: %d", result);
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        return JNI_FALSE;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;

    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    vkCreateFence(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &fenceInfo, nullptr, &fence);
    result = vkQueueSubmit(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue(), 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        vkDestroyFence(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fence, nullptr);
        LOGE("[generateFrame] vkQueueSubmit failed: %d", result);
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        return JNI_FALSE;
    }

    vkWaitForFences(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), 1, &fence, VK_TRUE, UINT64_MAX);
    vkDestroyFence(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fence, nullptr);

    vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);

    g_frameGenCalls++;
    IncrementFrameIndex();

    LOGD("[generateFrame] Frame generated: curr=0x%llX, prev=0x%llX, depth=0x%llX, frameIndex=%llu",
         (unsigned long long)currFrame, (unsigned long long)prevFrame,
         (unsigned long long)depthFrame, (unsigned long long)GetFrameIndex());

    return JNI_TRUE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_beginFrameGenTiming(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    g_frameGenTimingActive = true;
    g_frameGenTimingStart = std::chrono::high_resolution_clock::now();
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_endFrameGenTiming(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    if (g_frameGenTimingActive) {
        auto end = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration<double, std::milli>(end - g_frameGenTimingStart).count();
        g_lastFrameGenTimeMs = duration;
        g_frameGenTimingActive = false;
        LOGD("[endFrameGenTiming] Frame gen time: %.3f ms", duration);
    }
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCompositeUI(
    JNIEnv* env, jclass clazz, jlong sceneImage, jlong outputImage, jint width, jint height) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    if (sceneImage == 0 || outputImage == 0) {
        LOGE("[compositeUI] Invalid image handles: scene=0x%llX, output=0x%llX",
              (unsigned long long)sceneImage, (unsigned long long)outputImage);
        return JNI_FALSE;
    }
    if (width <= 0 || height <= 0) {
        LOGE("[compositeUI] Invalid dimensions: %dx%d", width, height);
        return JNI_FALSE;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (!g_uiCompositeInitialized) {
        LOGW("[compositeUI] UI composite system not initialized");
        return JNI_FALSE;
    }

    GLuint sceneTex = static_cast<GLuint>(sceneImage);
    GLuint outputTex = static_cast<GLuint>(outputImage);

    GLint savedReadFbo = 0;
    GLint savedDrawFbo = 0;
    GLint savedTexture = 0;
    GLint savedViewport[4] = {0, 0, 0, 0};
    GLboolean savedBlend = GL_FALSE;
    GLboolean savedDepthTest = GL_FALSE;
    GLboolean savedScissor = GL_FALSE;

    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &savedReadFbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &savedDrawFbo);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &savedTexture);
    glGetIntegerv(GL_VIEWPORT, savedViewport);
    savedBlend = glIsEnabled(GL_BLEND);
    savedDepthTest = glIsEnabled(GL_DEPTH_TEST);
    savedScissor = glIsEnabled(GL_SCISSOR_TEST);

    if (g_uiCompositeResources.uiFBO == 0) {
        LOGE("[compositeUI] UI FBO not initialized");
        return JNI_FALSE;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, g_uiCompositeResources.uiFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outputTex, 0);

    GLenum fboStatus = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (fboStatus != GL_FRAMEBUFFER_COMPLETE) {
        LOGE("[compositeUI] Framebuffer incomplete: 0x%X", fboStatus);
        glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(savedDrawFbo));
        return JNI_FALSE;
    }

    glViewport(0, 0, width, height);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, sceneTex);

    GLenum texError = glGetError();
    if (texError != GL_NO_ERROR) {
        LOGE("[compositeUI] glBindTexture error: 0x%X", texError);
        glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(savedDrawFbo));
        return JNI_FALSE;
    }

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, width, 0, height, -1, 1);

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glColor4f(1.0f, 1.0f, 1.0f, g_uiOpacity.load());

    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 0.0f); glVertex2f(0.0f, 0.0f);
    glTexCoord2f(1.0f, 0.0f); glVertex2f(static_cast<GLfloat>(width), 0.0f);
    glTexCoord2f(1.0f, 1.0f); glVertex2f(static_cast<GLfloat>(width), static_cast<GLfloat>(height));
    glTexCoord2f(0.0f, 1.0f); glVertex2f(0.0f, static_cast<GLfloat>(height));
    glEnd();

    GLenum drawError = glGetError();
    if (drawError != GL_NO_ERROR) {
        LOGE("[compositeUI] Draw error: 0x%X", drawError);
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        glPopMatrix();
        glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(savedDrawFbo));
        return JNI_FALSE;
    }

    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();

    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);

    if (savedBlend) glEnable(GL_BLEND);
    if (savedDepthTest) glEnable(GL_DEPTH_TEST);
    if (savedScissor) glEnable(GL_SCISSOR_TEST);

    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(savedTexture));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(savedReadFbo));
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(savedDrawFbo));
    glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);

    glFlush();

    g_uiCompositeCalls++;
    g_uiBufferCleared = true;

    LOGD("[compositeUI] Completed: scene=0x%llX, output=0x%llX, %dx%d, opacity=%.2f",
         (unsigned long long)sceneImage, (unsigned long long)outputImage,
         width, height, g_uiOpacity.load());

    return JNI_TRUE;
}
