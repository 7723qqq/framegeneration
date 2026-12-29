// Extracted from fsr_jni_impl.cpp (Round 6 - extended cluster)
// GL Present/Shared Image (extended)
// 7 JNI functions

#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr_jni_shared_globals.h"
#include "ffx_opengl_backend.h"  // For FSR3OpenGL::GLExtensions::glBindFramebuffer etc.

// EnsureGLSyncFunctionsLoaded is defined in fsr_jni_zerocopy_v2.cpp.
extern void EnsureGLSyncFunctionsLoaded();

// GL function indirection macros (extension functions only)
#ifndef glBindFramebuffer
#define glBindFramebuffer(t, f) FSR3OpenGL::GLExtensions::glBindFramebuffer(t, f)
#endif
#ifndef glGenFramebuffers
#define glGenFramebuffers(n, f) FSR3OpenGL::GLExtensions::glGenFramebuffers(n, f)
#endif
#ifndef glDeleteFramebuffers
#define glDeleteFramebuffers(n, f) FSR3OpenGL::GLExtensions::glDeleteFramebuffers(n, f)
#endif
#ifndef glCheckFramebufferStatus
#define glCheckFramebufferStatus(t) FSR3OpenGL::GLExtensions::glCheckFramebufferStatus(t)
#endif

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_destroyVulkanSharedImage(
    JNIEnv* env, jclass clazz, jlong image) {
    FSR_JNI_ENV_CHECK_VOID(env);
    if (image == 0) {
        LOGW("[destroyVulkanSharedImage] Invalid image=0, skipping destroy");
        return;
    }
    
    VkImage vkImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(image));
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    
    auto it = g_vkSharedImages.find(static_cast<uint64_t>(image));
    if (it != g_vkSharedImages.end()) {
        VulkanSharedImageInfo& info = it->second;
        LOGD("[destroyVulkanSharedImage] Destroying image: 0x%llX (tracked), memory: 0x%llX, size: %llu",
              (unsigned long long)image,
              (unsigned long long)info.deviceMemory,
              (unsigned long long)info.memorySize);
        
        if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() != VK_NULL_HANDLE && vkImage != VK_NULL_HANDLE) {
            vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), vkImage, nullptr);
            LOGI("[destroyVulkanSharedImage] Image destroyed: 0x%llX",
                  (unsigned long long)image);
        }

        if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() != VK_NULL_HANDLE && info.deviceMemory != VK_NULL_HANDLE) {
            vkFreeMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), info.deviceMemory, nullptr);
            LOGI("[destroyVulkanSharedImage] Memory freed: 0x%llX (size: %llu bytes)",
                  (unsigned long long)info.deviceMemory, (unsigned long long)info.memorySize);
        } else if (info.deviceMemory == VK_NULL_HANDLE && info.memorySize > 0) {
            LOGW("[destroyVulkanSharedImage] Tracked image has no deviceMemory, possible external memory management");
        }

        {
            std::lock_guard<std::mutex> ivLock(g_trackedImageViewsMutex);
            for (auto ivIt = g_trackedImageViews.begin(); ivIt != g_trackedImageViews.end(); ) {
                VkImageView imageView = *ivIt;
                if (imageView != VK_NULL_HANDLE && fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() != VK_NULL_HANDLE) {
                    vkDestroyImageView(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), imageView, nullptr);
                    LOGD("[destroyVulkanSharedImage] Destroyed associated VkImageView");
                }
                ivIt = g_trackedImageViews.erase(ivIt);
            }
        }

#ifdef _WIN32
        if (info.handle != nullptr) {
            CloseHandle(static_cast<HANDLE>(info.handle));
            LOGD("[destroyVulkanSharedImage] Closed Win32 handle");
            info.handle = nullptr;
        }
#endif

        if (info.glMemoryObject != 0 && FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT) {
            FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &info.glMemoryObject);
        }
        if (info.glTexture != 0) {
            glDeleteTextures(1, &info.glTexture);
        }
        g_vkSharedImages.erase(it);
    } else {
        LOGD("[destroyVulkanSharedImage] Destroying untracked image: 0x%llX (no memory info available)", 
              (unsigned long long)image);
        
        if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() != VK_NULL_HANDLE && vkImage != VK_NULL_HANDLE) {
            VkMemoryRequirements memReqs = {};
            vkGetImageMemoryRequirements(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), vkImage, &memReqs);
            
            if (memReqs.size > 0) {
                LOGW("[destroyVulkanSharedImage] Untracked image has memory requirements: %llu bytes", 
                      (unsigned long long)memReqs.size);
                LOGW("[destroyVulkanSharedImage] Note: Memory may be managed externally or already freed");
            }
            
            vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), vkImage, nullptr);
            LOGI("[destroyVulkanSharedImage] Image destroyed: 0x%llX", 
                  (unsigned long long)image);
        }
    }
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_recreateSwapChain__II(
    JNIEnv* env, jclass clazz, jint width, jint height) {
    FSR_JNI_ENV_CHECK_VOID(env);
    if (width <= 0 || height <= 0) {
        LOGE("[recreateSwapChain] Invalid dimensions: %dx%d", width, height);
        return;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGW("[recreateSwapChain] Vulkan device not initialized");
        return;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue() != VK_NULL_HANDLE) {
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        VkFence fence = VK_NULL_HANDLE;
        vkCreateFence(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &fenceInfo, nullptr, &fence);
        vkQueueSubmit(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue(), 0, nullptr, fence);
        vkWaitForFences(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), 1, &fence, VK_TRUE, UINT64_MAX);
        vkDestroyFence(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fence, nullptr);
    }

    vkDeviceWaitIdle(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice());

    for (auto imageView : g_swapchainImageViews) {
        if (imageView != VK_NULL_HANDLE) {
            vkDestroyImageView(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), imageView, nullptr);
        }
    }
    g_swapchainImageViews.clear();
    g_swapchainImages.clear();

    VkSwapchainKHR oldSwapchain = GetSwapchain();
    if (oldSwapchain != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), oldSwapchain, nullptr);
        SetSwapchain(VK_NULL_HANDLE);
        LOGD("[recreateSwapChain] Old swapchain destroyed");
    }

    if (fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager().getSurface() == VK_NULL_HANDLE) {
        LOGW("[recreateSwapChain] Surface not available");
        return;
    }

    VkSurfaceCapabilitiesKHR surfaceCaps = {};
    VkResult result = vkGetPhysicalDeviceSurfaceCapabilitiesKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager().getSurface(), &surfaceCaps);
    if (result != VK_SUCCESS) {
        LOGE("[recreateSwapChain] vkGetPhysicalDeviceSurfaceCapabilitiesKHR failed: %d", result);
        return;
    }

    uint32_t formatCount = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager().getSurface(), &formatCount, nullptr);
    std::vector<VkSurfaceFormatKHR> surfaceFormats(formatCount);
    vkGetPhysicalDeviceSurfaceFormatsKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager().getSurface(), &formatCount, surfaceFormats.data());

    VkSurfaceFormatKHR selectedFormat = surfaceFormats[0];
    for (const auto& format : surfaceFormats) {
        if (format.format == VK_FORMAT_B8G8R8A8_UNORM &&
            format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
            selectedFormat = format;
            break;
        }
    }

    uint32_t presentModeCount = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager().getSurface(), &presentModeCount, nullptr);
    std::vector<VkPresentModeKHR> presentModes(presentModeCount);
    vkGetPhysicalDeviceSurfacePresentModesKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager().getSurface(), &presentModeCount, presentModes.data());

    VkPresentModeKHR selectedPresentMode = VK_PRESENT_MODE_FIFO_KHR;
    if (!g_vsyncEnabled.load()) {
        for (const auto& mode : presentModes) {
            if (mode == VK_PRESENT_MODE_IMMEDIATE_KHR) {
                selectedPresentMode = mode;
                break;
            }
            if (mode == VK_PRESENT_MODE_MAILBOX_KHR) {
                selectedPresentMode = mode;
            }
        }
    }

    VkExtent2D swapExtent = {};
    if (surfaceCaps.currentExtent.width == UINT32_MAX) {
        swapExtent.width = std::clamp(static_cast<uint32_t>(width),
                                      surfaceCaps.minImageExtent.width,
                                      surfaceCaps.maxImageExtent.width);
        swapExtent.height = std::clamp(static_cast<uint32_t>(height),
                                       surfaceCaps.minImageExtent.height,
                                       surfaceCaps.maxImageExtent.height);
    } else {
        swapExtent = surfaceCaps.currentExtent;
    }

    uint32_t imageCount = surfaceCaps.minImageCount + 1;
    if (surfaceCaps.maxImageCount > 0 && imageCount > surfaceCaps.maxImageCount) {
        imageCount = surfaceCaps.maxImageCount;
    }

    VkSwapchainCreateInfoKHR swapchainInfo = {};
    swapchainInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
    swapchainInfo.surface = fsr3::FSR3ContextManager::getInstance().getSwapchainStateManager().getSurface();
    swapchainInfo.minImageCount = imageCount;
    swapchainInfo.imageFormat = selectedFormat.format;
    swapchainInfo.imageColorSpace = selectedFormat.colorSpace;
    swapchainInfo.imageExtent = swapExtent;
    swapchainInfo.imageArrayLayers = 1;
    swapchainInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    swapchainInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    swapchainInfo.preTransform = surfaceCaps.currentTransform;
    swapchainInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    swapchainInfo.presentMode = selectedPresentMode;
    swapchainInfo.clipped = VK_TRUE;
    swapchainInfo.oldSwapchain = VK_NULL_HANDLE;

    VkSwapchainKHR swapchain = VK_NULL_HANDLE;
    result = vkCreateSwapchainKHR(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &swapchainInfo, nullptr, &swapchain);
    if (result != VK_SUCCESS) {
        LOGE("[recreateSwapChain] vkCreateSwapchainKHR failed: %d", result);
        return;
    }

    SetSwapchain(swapchain);
    SetSwapchainFormat(selectedFormat.format);
    SetSwapchainExtent(swapExtent);
    g_swapchainFormat = selectedFormat.format;
    g_swapchainExtent = swapExtent;

    LOGI("[recreateSwapChain] SwapChain recreated: %dx%d, format=%d, presentMode=%d",
         swapExtent.width, swapExtent.height, selectedFormat.format, selectedPresentMode);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_recreateSwapChainWithResult__II(
    JNIEnv* env, jclass clazz, jint width, jint height) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    Java_com_framegeneration_fsr3_FSR3Native_recreateSwapChain__II(env, clazz, width, height);
    return (GetSwapchain() != VK_NULL_HANDLE) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_resetHistory__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    RequestResetHistory();
    LOGI("History reset requested");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativePresentGLTextureToScreen(
    JNIEnv* env, jclass clazz, jint glTexture, jint width, jint height) {
    FSR_JNI_ENV_CHECK_VOID(env);
    if (glTexture == 0) {
        LOGE("presentGLTextureToScreen: invalid textureID (glTexture=0)");
        return;
    }

    if (width <= 0 || height <= 0) {
        LOGE("presentGLTextureToScreen: invalid size width=%d, height=%d", width, height);
        return;
    }

    EnsureGLSyncFunctionsLoaded();
    if (!FSR3OpenGL::GLExtensions::glBindFramebuffer) {
        LOGE("presentGLTextureToScreen: glBindFramebuffer not available");
        return;
    }

    GLint savedReadFbo = 0;
    GLint savedDrawFbo = 0;
    GLint savedTexture = 0;
    GLint savedViewport[4] = {0, 0, 0, 0};
    GLboolean savedDepthTest = GL_FALSE;
    GLboolean savedBlend = GL_FALSE;
    GLboolean savedScissor = GL_FALSE;
    GLboolean savedCullFace = GL_FALSE;

    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &savedReadFbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &savedDrawFbo);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &savedTexture);
    glGetIntegerv(GL_VIEWPORT, savedViewport);

    savedDepthTest = glIsEnabled(GL_DEPTH_TEST);
    savedBlend = glIsEnabled(GL_BLEND);
    savedScissor = glIsEnabled(GL_SCISSOR_TEST);
    savedCullFace = glIsEnabled(GL_CULL_FACE);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);

    glViewport(0, 0, width, height);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);

    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, width, 0, height, -1, 1);

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(glTexture));

    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 1.0f); glVertex2f(0.0f, 0.0f);
    glTexCoord2f(1.0f, 1.0f); glVertex2f(static_cast<GLfloat>(width), 0.0f);
    glTexCoord2f(1.0f, 0.0f); glVertex2f(static_cast<GLfloat>(width), static_cast<GLfloat>(height));
    glTexCoord2f(0.0f, 0.0f); glVertex2f(0.0f, static_cast<GLfloat>(height));
    glEnd();

    glDisable(GL_TEXTURE_2D);

    glMatrixMode(GL_PROJECTION);
    glPopMatrix();

    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();

    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(savedTexture));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(savedReadFbo));
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(savedDrawFbo));
    glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);

    if (savedDepthTest) glEnable(GL_DEPTH_TEST);
    if (savedBlend) glEnable(GL_BLEND);
    if (savedScissor) glEnable(GL_SCISSOR_TEST);
    if (savedCullFace) glEnable(GL_CULL_FACE);

    glFlush();

    LOGD("presentGLTextureToScreen: texture %d presented to screen (%dx%d)", glTexture, width, height);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_presentGLTextureToScreenWithResult(
    JNIEnv* env, jclass clazz, jint glTexture, jint width, jint height) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    if (glTexture == 0) {
        LOGE("presentGLTextureToScreenWithResult: invalid textureID (glTexture=0)");
        return JNI_FALSE;
    }

    if (width <= 0 || height <= 0) {
        LOGE("presentGLTextureToScreenWithResult: invalid size width=%d, height=%d", width, height);
        return JNI_FALSE;
    }

    EnsureGLSyncFunctionsLoaded();
    if (!FSR3OpenGL::GLExtensions::glBindFramebuffer) {
        LOGE("presentGLTextureToScreenWithResult: glBindFramebuffer not available");
        return JNI_FALSE;
    }

    GLint savedReadFbo = 0;
    GLint savedDrawFbo = 0;
    GLint savedTexture = 0;
    GLint savedViewport[4] = {0, 0, 0, 0};
    GLboolean savedDepthTest = GL_FALSE;
    GLboolean savedBlend = GL_FALSE;
    GLboolean savedScissor = GL_FALSE;
    GLboolean savedCullFace = GL_FALSE;

    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &savedReadFbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &savedDrawFbo);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &savedTexture);
    glGetIntegerv(GL_VIEWPORT, savedViewport);

    savedDepthTest = glIsEnabled(GL_DEPTH_TEST);
    savedBlend = glIsEnabled(GL_BLEND);
    savedScissor = glIsEnabled(GL_SCISSOR_TEST);
    savedCullFace = glIsEnabled(GL_CULL_FACE);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);

    glViewport(0, 0, width, height);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);

    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, width, 0, height, -1, 1);

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(glTexture));

    GLenum glError = glGetError();
    if (glError != GL_NO_ERROR) {
        LOGE("presentGLTextureToScreenWithResult: glBindTexture error: 0x%X", glError);
        glDisable(GL_TEXTURE_2D);
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        glPopMatrix();
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(savedTexture));
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(savedReadFbo));
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(savedDrawFbo));
        glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);
        if (savedDepthTest) glEnable(GL_DEPTH_TEST);
        if (savedBlend) glEnable(GL_BLEND);
        if (savedScissor) glEnable(GL_SCISSOR_TEST);
        if (savedCullFace) glEnable(GL_CULL_FACE);
        return JNI_FALSE;
    }

    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 1.0f); glVertex2f(0.0f, 0.0f);
    glTexCoord2f(1.0f, 1.0f); glVertex2f(static_cast<GLfloat>(width), 0.0f);
    glTexCoord2f(1.0f, 0.0f); glVertex2f(static_cast<GLfloat>(width), static_cast<GLfloat>(height));
    glTexCoord2f(0.0f, 0.0f); glVertex2f(0.0f, static_cast<GLfloat>(height));
    glEnd();

    glError = glGetError();
    if (glError != GL_NO_ERROR) {
        LOGE("presentGLTextureToScreenWithResult: glBegin/glEnd error: 0x%X", glError);
        glDisable(GL_TEXTURE_2D);
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        glPopMatrix();
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(savedTexture));
        glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(savedReadFbo));
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(savedDrawFbo));
        glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);
        if (savedDepthTest) glEnable(GL_DEPTH_TEST);
        if (savedBlend) glEnable(GL_BLEND);
        if (savedScissor) glEnable(GL_SCISSOR_TEST);
        if (savedCullFace) glEnable(GL_CULL_FACE);
        return JNI_FALSE;
    }

    glDisable(GL_TEXTURE_2D);

    glMatrixMode(GL_PROJECTION);
    glPopMatrix();

    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();

    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(savedTexture));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(savedReadFbo));
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(savedDrawFbo));
    glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);

    if (savedDepthTest) glEnable(GL_DEPTH_TEST);
    if (savedBlend) glEnable(GL_BLEND);
    if (savedScissor) glEnable(GL_SCISSOR_TEST);
    if (savedCullFace) glEnable(GL_CULL_FACE);

    glFlush();

    glError = glGetError();
    if (glError != GL_NO_ERROR) {
        LOGE("presentGLTextureToScreenWithResult: glFlush error: 0x%X", glError);
        return JNI_FALSE;
    }

    LOGD("presentGLTextureToScreenWithResult: texture %d successfully presented to screen (%dx%d)", glTexture, width, height);
    return JNI_TRUE;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_createVulkanSharedImage(
    JNIEnv* env, jclass clazz, jint width, jint height, jint format, jint usage) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (width <= 0 || height <= 0) {
        LOGE("[createVulkanSharedImage] Invalid dimensions: %dx%d", width, height);
        return 0;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[createVulkanSharedImage] Vulkan device not initialized");
        return 0;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice() == VK_NULL_HANDLE) {
        LOGE("[createVulkanSharedImage] Vulkan physical device not initialized");
        return 0;
    }

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = static_cast<uint32_t>(width);
    imageInfo.extent.height = static_cast<uint32_t>(height);
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = static_cast<VkFormat>(format);
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = static_cast<VkImageUsageFlags>(usage);
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkExternalMemoryImageCreateInfo externalInfo = {};
    externalInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
#ifdef _WIN32
    externalInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
#else
    externalInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT_KHR;
#endif
    imageInfo.pNext = &externalInfo;

    VkImage vkImage = VK_NULL_HANDLE;
    VkResult result = vkCreateImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &imageInfo, nullptr, &vkImage);
    if (result != VK_SUCCESS) {
        LOGE("[createVulkanSharedImage] vkCreateImage failed: %d", result);
        return 0;
    }

    VkMemoryRequirements memReqs = {};
    vkGetImageMemoryRequirements(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), vkImage, &memReqs);

    VkPhysicalDeviceMemoryProperties memProps = {};
    vkGetPhysicalDeviceMemoryProperties(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), &memProps);

    uint32_t memoryTypeIndex = UINT32_MAX;
    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((memReqs.memoryTypeBits & (1 << i)) &&
            (memProps.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
            memoryTypeIndex = i;
            break;
        }
    }

    if (memoryTypeIndex == UINT32_MAX) {
        for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
            if (memReqs.memoryTypeBits & (1 << i)) {
                memoryTypeIndex = i;
                break;
            }
        }
    }

    if (memoryTypeIndex == UINT32_MAX) {
        LOGE("[createVulkanSharedImage] Failed to find suitable memory type");
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), vkImage, nullptr);
        return 0;
    }

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

#ifdef _WIN32
    // Exportable allocation: required so the memory can later be shared with
    // OpenGL via vkGetMemoryWin32HandleKHR + glImportMemoryWin32HandleEXT.
    // Without this the image works on Vulkan only and GL import always fails.
    VkExportMemoryAllocateInfo exportAllocInfo = {};
    exportAllocInfo.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO;
    exportAllocInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    allocInfo.pNext = &exportAllocInfo;
#endif

    VkDeviceMemory deviceMemory = VK_NULL_HANDLE;
    result = vkAllocateMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &allocInfo, nullptr, &deviceMemory);
    if (result != VK_SUCCESS) {
        LOGE("[createVulkanSharedImage] vkAllocateMemory failed: %d", result);
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), vkImage, nullptr);
        return 0;
    }

    result = vkBindImageMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), vkImage, deviceMemory, 0);
    if (result != VK_SUCCESS) {
        LOGE("[createVulkanSharedImage] vkBindImageMemory failed: %d", result);
        vkFreeMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), deviceMemory, nullptr);
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), vkImage, nullptr);
        return 0;
    }

    uint64_t imageHandle = reinterpret_cast<uint64_t>(vkImage);
    VulkanSharedImageInfo info = {};
    info.vkImageId = imageHandle;
    info.deviceMemory = deviceMemory;
    info.memorySize = memReqs.size;
    info.width = static_cast<uint32_t>(width);
    info.height = static_cast<uint32_t>(height);
    info.format = static_cast<VkFormat>(format);

#ifdef _WIN32
    // Export the Win32 handle now so GL import (getVulkanSharedImageHandle)
    // succeeds. Images whose memory is not exportable cannot be shared.
    {
        VkDevice dev = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
        PFN_vkGetMemoryWin32HandleKHR pfnGetMemoryWin32Handle =
            reinterpret_cast<PFN_vkGetMemoryWin32HandleKHR>(vkGetDeviceProcAddr(dev, "vkGetMemoryWin32HandleKHR"));
        if (pfnGetMemoryWin32Handle != nullptr) {
            VkMemoryGetWin32HandleInfoKHR getHandleInfo = {};
            getHandleInfo.sType = VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR;
            getHandleInfo.memory = deviceMemory;
            getHandleInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
            HANDLE sharedHandle = nullptr;
            VkResult handleResult = pfnGetMemoryWin32Handle(dev, &getHandleInfo, &sharedHandle);
            if (handleResult == VK_SUCCESS && sharedHandle != nullptr) {
                info.handle = sharedHandle;
            } else {
                LOGE("[createVulkanSharedImage] vkGetMemoryWin32HandleKHR failed: %d, image not shareable", handleResult);
                vkFreeMemory(dev, deviceMemory, nullptr);
                vkDestroyImage(dev, vkImage, nullptr);
                return 0;
            }
        } else {
            LOGE("[createVulkanSharedImage] vkGetMemoryWin32HandleKHR not available, image not shareable");
            VkDevice dev2 = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
            vkFreeMemory(dev2, deviceMemory, nullptr);
            vkDestroyImage(dev2, vkImage, nullptr);
            return 0;
        }
    }
#endif

    {
        std::lock_guard<std::mutex> vkImagesLock(g_vkSharedImagesMutex);
        g_vkSharedImages[imageHandle] = info;
    }

    LOGI("[createVulkanSharedImage] Created shared image: 0x%llX, %dx%d, format=%d, size=%llu",
         (unsigned long long)imageHandle, width, height, format,
         (unsigned long long)memReqs.size);

    return static_cast<jlong>(imageHandle);
}

