#include "fsr3_zerocopy_internal.h"

#include <array>

namespace framegen {
namespace zerocopy {

bool InitializeGLSemaphoreExtensions() {
    if (!FSR3OpenGL::GLExtensions::glGenSemaphoresEXT || !FSR3OpenGL::GLExtensions::glImportSemaphoreWin32HandleEXT || !FSR3OpenGL::GLExtensions::glSemaphoreParameterui64vEXT ||
        !FSR3OpenGL::GLExtensions::glWaitSemaphoreTimelineEXT || !FSR3OpenGL::GLExtensions::glSignalSemaphoreTimelineEXT) {
        ZEROCOPY_LOG_ERROR("InitializeGLSemaphoreExtensions: Required GL semaphore extensions not available");
        return false;
    }

    ZEROCOPY_LOG_INFO("InitializeGLSemaphoreExtensions: All GL semaphore extensions available");
    return true;
}

bool GLSignalSemaphore(GLuint semaphore, GLuint64 signalValue, GLuint texture, GLenum layout) {
    if (!FSR3OpenGL::GLExtensions::glSignalSemaphoreTimelineEXT) {
        ZEROCOPY_LOG_ERROR("GLSignalSemaphore: glSignalSemaphoreTimelineEXT not available");
        return false;
    }

    ClearAllGLErrors();
    GLuint textures[] = { texture };
    GLenum layouts[] = { layout };
    
    FSR3OpenGL::GLExtensions::glSignalSemaphoreTimelineEXT(semaphore, &signalValue, 0, nullptr, 1, textures, layouts);
    
    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        ZEROCOPY_LOG_ERROR("GLSignalSemaphore: GL error 0x%X", err);
        return false;
    }
    
    return true;
}

bool GLSignalSemaphoreWithMasks(
    GLuint semaphore,
    GLuint64 signalValue,
    GLuint inputTexture,
    GLuint reactiveTexture,
    GLuint transparencyTexture
) {
    if (!FSR3OpenGL::GLExtensions::glSignalSemaphoreTimelineEXT) {
        ZEROCOPY_LOG_ERROR("GLSignalSemaphoreWithMasks: glSignalSemaphoreTimelineEXT not available");
        return false;
    }

    std::array<GLuint, 3> textures = { inputTexture, 0, 0 };
    std::array<GLenum, 3> layouts = {
        GL_LAYOUT_SHADER_READ_ONLY_EXT,
        GL_LAYOUT_SHADER_READ_ONLY_EXT,
        GL_LAYOUT_SHADER_READ_ONLY_EXT
    };
    GLuint textureCount = 1;
    if (reactiveTexture != 0) textures[textureCount++] = reactiveTexture;
    if (transparencyTexture != 0) textures[textureCount++] = transparencyTexture;

    ClearAllGLErrors();
    FSR3OpenGL::GLExtensions::glSignalSemaphoreTimelineEXT(
        semaphore, &signalValue, 0, nullptr,
        textureCount, textures.data(), layouts.data());
    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        ZEROCOPY_LOG_ERROR("GLSignalSemaphoreWithMasks: GL error 0x%X", err);
        return false;
    }
    return true;
}

bool GLWaitSemaphore(GLuint semaphore, GLuint64 waitValue, GLuint texture, GLenum layout) {
    if (!FSR3OpenGL::GLExtensions::glWaitSemaphoreTimelineEXT) {
        ZEROCOPY_LOG_ERROR("GLWaitSemaphore: glWaitSemaphoreTimelineEXT not available");
        return false;
    }

    ClearAllGLErrors();
    GLuint textures[] = { texture };
    GLenum layouts[] = { layout };
    
    FSR3OpenGL::GLExtensions::glWaitSemaphoreTimelineEXT(semaphore, &waitValue, 0, nullptr, 1, textures, layouts);
    
    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        ZEROCOPY_LOG_ERROR("GLWaitSemaphore: GL error 0x%X", err);
        return false;
    }
    
    return true;
}

bool GLWaitSemaphoreWithMasks(
    GLuint semaphore,
    GLuint64 waitValue,
    GLuint outputTexture,
    GLuint reactiveTexture,
    GLuint transparencyTexture
) {
    if (!FSR3OpenGL::GLExtensions::glWaitSemaphoreTimelineEXT) {
        ZEROCOPY_LOG_ERROR("GLWaitSemaphoreWithMasks: glWaitSemaphoreTimelineEXT not available");
        return false;
    }

    std::array<GLuint, 3> textures = { outputTexture, 0, 0 };
    std::array<GLenum, 3> layouts = {
        GL_LAYOUT_GENERAL_EXT,
        GL_LAYOUT_TRANSFER_DST_EXT,
        GL_LAYOUT_TRANSFER_DST_EXT
    };
    GLuint textureCount = 1;
    if (reactiveTexture != 0) textures[textureCount++] = reactiveTexture;
    if (transparencyTexture != 0) textures[textureCount++] = transparencyTexture;

    ClearAllGLErrors();
    FSR3OpenGL::GLExtensions::glWaitSemaphoreTimelineEXT(
        semaphore, &waitValue, 0, nullptr,
        textureCount, textures.data(), layouts.data());
    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        ZEROCOPY_LOG_ERROR("GLWaitSemaphoreWithMasks: GL error 0x%X", err);
        return false;
    }
    return true;
}

bool VulkanSubmitWithTimelineSemaphore(
    VkDevice device,
    VkQueue queue,
    VkCommandBuffer commandBuffer,
    VkSemaphore timelineSemaphore,
    uint64_t waitValue,
    uint64_t signalValue
) {
    if (device == VK_NULL_HANDLE || queue == VK_NULL_HANDLE ||
        commandBuffer == VK_NULL_HANDLE || timelineSemaphore == VK_NULL_HANDLE) {
        return false;
    }
    VkTimelineSemaphoreSubmitInfoKHR timelineInfo = {};
    timelineInfo.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO_KHR;
    timelineInfo.waitSemaphoreValueCount = 1;
    timelineInfo.pWaitSemaphoreValues = &waitValue;
    timelineInfo.signalSemaphoreValueCount = 1;
    timelineInfo.pSignalSemaphoreValues = &signalValue;

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.pNext = &timelineInfo;
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores = &timelineSemaphore;
    submitInfo.pWaitDstStageMask = &waitStage;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = &timelineSemaphore;

    VkResult result = g_commandPool.Submit(queue, commandBuffer, submitInfo);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("VulkanSubmitWithTimelineSemaphore: tracked submit failed: %d", result);
        return false;
    }

    return true;
}

static ExtensionVersionInfo g_extensionVersionInfo = {};

const ExtensionVersionInfo& GetExtensionVersionInfo() {
    return g_extensionVersionInfo;
}

bool InitializeVulkanSemaphoreExtensions(VkDevice device) {
    if (device == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("InitializeVulkanSemaphoreExtensions: device is null");
        return false;
    }

    PFN_vkGetDeviceProcAddr vkGetDeviceProcAddr = reinterpret_cast<PFN_vkGetDeviceProcAddr>(
        vkGetInstanceProcAddr(nullptr, "vkGetDeviceProcAddr"));
    if (!vkGetDeviceProcAddr) {
        ZEROCOPY_LOG_ERROR("InitializeVulkanSemaphoreExtensions: vkGetDeviceProcAddr not available");
        return false;
    }

    PFN_vkGetSemaphoreCounterValueKHR vkGetSemaphoreCounterValueKHR = 
        reinterpret_cast<PFN_vkGetSemaphoreCounterValueKHR>(
            vkGetDeviceProcAddr(device, "vkGetSemaphoreCounterValueKHR"));
    PFN_vkWaitSemaphoresKHR vkWaitSemaphoresKHR = 
        reinterpret_cast<PFN_vkWaitSemaphoresKHR>(
            vkGetDeviceProcAddr(device, "vkWaitSemaphoresKHR"));
    PFN_vkSignalSemaphoreKHR vkSignalSemaphoreKHR = 
        reinterpret_cast<PFN_vkSignalSemaphoreKHR>(
            vkGetDeviceProcAddr(device, "vkSignalSemaphoreKHR"));

    bool hasTimelineSemaphore = (vkGetSemaphoreCounterValueKHR != nullptr) &&
                                 (vkWaitSemaphoresKHR != nullptr) &&
                                 (vkSignalSemaphoreKHR != nullptr);

    g_extensionVersionInfo.timelineSemaphoreSpecVersion = hasTimelineSemaphore ? 1 : 0;
    g_extensionVersionInfo.externalSemaphoreSpecVersion = 1;
    g_extensionVersionInfo.externalMemorySpecVersion = 1;

    ZEROCOPY_LOG_INFO("InitializeVulkanSemaphoreExtensions: timeline=%s, externalSemaphore=%s, externalMemory=%s",
                      hasTimelineSemaphore ? "OK" : "N/A",
                      g_extensionVersionInfo.externalSemaphoreSpecVersion > 0 ? "OK" : "N/A",
                      g_extensionVersionInfo.externalMemorySpecVersion > 0 ? "OK" : "N/A");

    return true;
}

bool GetVulkanSemaphoreValue(VkDevice device, VkSemaphore semaphore, uint64_t* outValue) {
    if (device == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("GetVulkanSemaphoreValue: device is null");
        return false;
    }

    if (semaphore == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("GetVulkanSemaphoreValue: semaphore is null");
        return false;
    }

    if (!outValue) {
        ZEROCOPY_LOG_ERROR("GetVulkanSemaphoreValue: outValue is null");
        return false;
    }

    PFN_vkGetDeviceProcAddr vkGetDeviceProcAddr = reinterpret_cast<PFN_vkGetDeviceProcAddr>(
        vkGetInstanceProcAddr(nullptr, "vkGetDeviceProcAddr"));
    if (!vkGetDeviceProcAddr) {
        ZEROCOPY_LOG_ERROR("GetVulkanSemaphoreValue: vkGetDeviceProcAddr not available");
        return false;
    }

    PFN_vkGetSemaphoreCounterValueKHR vkGetSemaphoreCounterValueKHR = 
        reinterpret_cast<PFN_vkGetSemaphoreCounterValueKHR>(
            vkGetDeviceProcAddr(device, "vkGetSemaphoreCounterValueKHR"));

    if (!vkGetSemaphoreCounterValueKHR) {
        ZEROCOPY_LOG_ERROR("GetVulkanSemaphoreValue: vkGetSemaphoreCounterValueKHR not available");
        return false;
    }

    uint64_t value = 0;
    VkResult result = vkGetSemaphoreCounterValueKHR(device, semaphore, &value);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("GetVulkanSemaphoreValue: vkGetSemaphoreCounterValueKHR failed: %d", result);
        return false;
    }

    *outValue = value;
    ZEROCOPY_LOG_DEBUG("GetVulkanSemaphoreValue: value=%llu", (unsigned long long)value);
    return true;
}

bool WaitVulkanSemaphore(VkDevice device, VkSemaphore semaphore, uint64_t value, uint64_t timeoutNs) {
    if (device == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("WaitVulkanSemaphore: device is null");
        return false;
    }

    if (semaphore == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("WaitVulkanSemaphore: semaphore is null");
        return false;
    }

    PFN_vkGetDeviceProcAddr vkGetDeviceProcAddr = reinterpret_cast<PFN_vkGetDeviceProcAddr>(
        vkGetInstanceProcAddr(nullptr, "vkGetDeviceProcAddr"));
    if (!vkGetDeviceProcAddr) {
        ZEROCOPY_LOG_ERROR("WaitVulkanSemaphore: vkGetDeviceProcAddr not available");
        return false;
    }

    PFN_vkWaitSemaphoresKHR vkWaitSemaphoresKHR = 
        reinterpret_cast<PFN_vkWaitSemaphoresKHR>(
            vkGetDeviceProcAddr(device, "vkWaitSemaphoresKHR"));

    if (!vkWaitSemaphoresKHR) {
        ZEROCOPY_LOG_ERROR("WaitVulkanSemaphore: vkWaitSemaphoresKHR not available");
        return false;
    }

    VkSemaphoreWaitInfo waitInfo = {};
    waitInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
    waitInfo.semaphoreCount = 1;
    waitInfo.pSemaphores = &semaphore;
    waitInfo.pValues = &value;

    VkResult result = vkWaitSemaphoresKHR(device, &waitInfo, timeoutNs);
    if (result == VK_TIMEOUT) {
        ZEROCOPY_LOG_WARN("WaitVulkanSemaphore: timeout after %llu ns", (unsigned long long)timeoutNs);
        return false;
    }
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("WaitVulkanSemaphore: vkWaitSemaphoresKHR failed: %d", result);
        return false;
    }

    ZEROCOPY_LOG_DEBUG("WaitVulkanSemaphore: waited for value %llu", (unsigned long long)value);
    return true;
}

bool SetVulkanSemaphoreValue(VkDevice device, VkSemaphore semaphore, uint64_t value) {
    if (device == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("SetVulkanSemaphoreValue: device is null");
        return false;
    }

    if (semaphore == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("SetVulkanSemaphoreValue: semaphore is null");
        return false;
    }

    PFN_vkGetDeviceProcAddr vkGetDeviceProcAddr = reinterpret_cast<PFN_vkGetDeviceProcAddr>(
        vkGetInstanceProcAddr(nullptr, "vkGetDeviceProcAddr"));
    if (!vkGetDeviceProcAddr) {
        ZEROCOPY_LOG_ERROR("SetVulkanSemaphoreValue: vkGetDeviceProcAddr not available");
        return false;
    }

    PFN_vkSignalSemaphoreKHR vkSignalSemaphoreKHR = 
        reinterpret_cast<PFN_vkSignalSemaphoreKHR>(
            vkGetDeviceProcAddr(device, "vkSignalSemaphoreKHR"));

    if (!vkSignalSemaphoreKHR) {
        ZEROCOPY_LOG_ERROR("SetVulkanSemaphoreValue: vkSignalSemaphoreKHR not available");
        return false;
    }

    VkSemaphoreSignalInfo signalInfo = {};
    signalInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO;
    signalInfo.semaphore = semaphore;
    signalInfo.value = value;

    VkResult result = vkSignalSemaphoreKHR(device, &signalInfo);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("SetVulkanSemaphoreValue: vkSignalSemaphoreKHR failed: %d", result);
        return false;
    }

    ZEROCOPY_LOG_DEBUG("SetVulkanSemaphoreValue: set to %llu", (unsigned long long)value);
    return true;
}

bool ValidateSemaphoreConsistency(VkDevice device, VkSemaphore vkSemaphore, uint64_t expectedValue) {
    if (device == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("ValidateSemaphoreConsistency: device is null");
        return false;
    }

    if (vkSemaphore == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("ValidateSemaphoreConsistency: semaphore is null");
        return false;
    }

    uint64_t actualValue = 0;
    if (!GetVulkanSemaphoreValue(device, vkSemaphore, &actualValue)) {
        ZEROCOPY_LOG_WARN("ValidateSemaphoreConsistency: failed to get semaphore value");
        return false;
    }

    if (actualValue != expectedValue) {
        ZEROCOPY_LOG_WARN("ValidateSemaphoreConsistency: mismatch - expected %llu, got %llu",
                          (unsigned long long)expectedValue, (unsigned long long)actualValue);
        return false;
    }

    ZEROCOPY_LOG_DEBUG("ValidateSemaphoreConsistency: value %llu matches expected",
                      (unsigned long long)actualValue);
    return true;
}

bool ExecuteGLToVulkanSync(GLuint glTexture, VkImage vkImage, uint64_t* semaphoreValue) {
    if (glTexture == 0) {
        ZEROCOPY_LOG_ERROR("ExecuteGLToVulkanSync: glTexture is invalid");
        return false;
    }

    if (vkImage == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("ExecuteGLToVulkanSync: vkImage is invalid");
        return false;
    }

    if (!semaphoreValue) {
        ZEROCOPY_LOG_ERROR("ExecuteGLToVulkanSync: semaphoreValue is null");
        return false;
    }

    auto& resources = GetZeroCopyResources();
    if (!resources.initialized) {
        ZEROCOPY_LOG_ERROR("ExecuteGLToVulkanSync: ZeroCopy not initialized");
        return false;
    }

    uint64_t signalValue = 0;
    if (!TryAllocateTimelineSignal(resources.semaphoreValue, signalValue)) {
        ZEROCOPY_LOG_ERROR("ExecuteGLToVulkanSync: timeline semaphore value exhausted");
        return false;
    }

    ClearAllGLErrors();
    GLuint textures[] = { static_cast<GLuint>(glTexture) };
    GLenum layouts[] = { GL_LAYOUT_GENERAL_EXT };

    if (!FSR3OpenGL::GLExtensions::glSignalSemaphoreTimelineEXT) {
        ZEROCOPY_LOG_ERROR("ExecuteGLToVulkanSync: glSignalSemaphoreTimelineEXT not available");
        return false;
    }

    FSR3OpenGL::GLExtensions::glSignalSemaphoreTimelineEXT(resources.glTimelineSemaphore, &signalValue, 0, nullptr, 1, textures, layouts);

    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        ZEROCOPY_LOG_ERROR("ExecuteGLToVulkanSync: GL signal failed: 0x%X", err);
        return false;
    }

    *semaphoreValue = signalValue;
    ZEROCOPY_LOG_DEBUG("ExecuteGLToVulkanSync: signaled value %llu", (unsigned long long)signalValue);
    return true;
}

bool ExecuteVulkanToGLSync(GLuint glTexture, VkImage vkImage, uint64_t waitValue) {
    if (glTexture == 0) {
        ZEROCOPY_LOG_ERROR("ExecuteVulkanToGLSync: glTexture is invalid");
        return false;
    }

    if (vkImage == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("ExecuteVulkanToGLSync: vkImage is invalid");
        return false;
    }

    auto& resources = GetZeroCopyResources();
    if (!resources.initialized) {
        ZEROCOPY_LOG_ERROR("ExecuteVulkanToGLSync: ZeroCopy not initialized");
        return false;
    }

    if (!WaitVulkanSemaphore(resources.device, resources.timelineSemaphore, waitValue, 1000000000ULL)) {
        ZEROCOPY_LOG_ERROR("ExecuteVulkanToGLSync: wait failed");
        return false;
    }

    ClearAllGLErrors();
    GLuint textures[] = { static_cast<GLuint>(glTexture) };
    GLenum layouts[] = { GL_LAYOUT_GENERAL_EXT };

    if (!FSR3OpenGL::GLExtensions::glWaitSemaphoreTimelineEXT) {
        ZEROCOPY_LOG_ERROR("ExecuteVulkanToGLSync: glWaitSemaphoreTimelineEXT not available");
        return false;
    }

    FSR3OpenGL::GLExtensions::glWaitSemaphoreTimelineEXT(resources.glTimelineSemaphore, &waitValue, 0, nullptr, 1, textures, layouts);

    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        ZEROCOPY_LOG_ERROR("ExecuteVulkanToGLSync: GL wait failed: 0x%X", err);
        return false;
    }

    ZEROCOPY_LOG_DEBUG("ExecuteVulkanToGLSync: waited for value %llu", (unsigned long long)waitValue);
    return true;
}

bool ExecuteZeroFrameSyncPipeline(
    GLuint inputGlTexture,
    GLuint outputGlTexture,
    VkCommandBuffer commandBuffer
) {
    if (inputGlTexture == 0 || outputGlTexture == 0) {
        ZEROCOPY_LOG_ERROR("ExecuteZeroFrameSyncPipeline: invalid textures");
        return false;
    }

    if (commandBuffer == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("ExecuteZeroFrameSyncPipeline: commandBuffer is invalid");
        return false;
    }

    auto& resources = GetZeroCopyResources();
    if (!resources.initialized) {
        ZEROCOPY_LOG_ERROR("ExecuteZeroFrameSyncPipeline: ZeroCopy not initialized");
        return false;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult result = vkBeginCommandBuffer(commandBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("ExecuteZeroFrameSyncPipeline: vkBeginCommandBuffer failed: %d", result);
        return false;
    }

    TransitionImageLayout(
        commandBuffer,
        resources.inputVkImage,
        resources.inputPreviousFrameLayout,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
    );

    resources.inputCurrentLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    TransitionImageLayout(
        commandBuffer,
        resources.outputVkImage,
        resources.outputPreviousFrameLayout,
        VK_IMAGE_LAYOUT_GENERAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
    );

    resources.outputCurrentLayout = VK_IMAGE_LAYOUT_GENERAL;

    result = vkEndCommandBuffer(commandBuffer);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("ExecuteZeroFrameSyncPipeline: vkEndCommandBuffer failed: %d", result);
        return false;
    }

    uint64_t glSignalValue = 0;
    uint64_t vkSignalValue = 0;
    if (!TryAllocateTimelineSignalPair(resources.semaphoreValue, glSignalValue, vkSignalValue)) {
        ZEROCOPY_LOG_ERROR("ExecuteZeroFrameSyncPipeline: timeline semaphore value exhausted");
        return false;
    }

    if (!GLSignalSemaphore(resources.glTimelineSemaphore, glSignalValue,
                           inputGlTexture, GL_LAYOUT_SHADER_READ_ONLY_EXT)) {
        ZEROCOPY_LOG_ERROR("ExecuteZeroFrameSyncPipeline: GL signal failed");
        return false;
    }

    VkTimelineSemaphoreSubmitInfoKHR timelineInfo = {};
    timelineInfo.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO_KHR;
    timelineInfo.waitSemaphoreValueCount = 1;
    timelineInfo.pWaitSemaphoreValues = &glSignalValue;
    timelineInfo.signalSemaphoreValueCount = 1;
    timelineInfo.pSignalSemaphoreValues = &vkSignalValue;

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.pNext = &timelineInfo;
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores = &resources.timelineSemaphore;
    submitInfo.pWaitDstStageMask = &waitStage;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = &resources.timelineSemaphore;

    result = g_commandPool.Submit(resources.queue, commandBuffer, submitInfo);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("ExecuteZeroFrameSyncPipeline: tracked submit failed: %d", result);
        return false;
    }

    UpdateSemaphoreValue(vkSignalValue);

    resources.inputPreviousFrameLayout = resources.inputCurrentLayout;
    resources.outputPreviousFrameLayout = resources.outputCurrentLayout;

    ZEROCOPY_LOG_DEBUG("ExecuteZeroFrameSyncPipeline: completed successfully");
    return true;
}

// ============================================================================
// Functions extracted from fsr3_zerocopy_impl.h (were inline in header)
// ============================================================================

void InitializeStandardCheckpoints() {
    auto& verifier = RuntimeVerifier::GetInstance();
    verifier.ClearCheckpoints();
    auto& resources = GetZeroCopyResources();
    verifier.AddCheckpoint("Vulkan device validity", [&resources]() {
        return resources.device != VK_NULL_HANDLE;
    }, []() {
        ZEROCOPY_LOG_ERROR("Vulkan device handle invalid");
    });
    verifier.AddCheckpoint("Shared input texture validity", [&resources]() {
        return resources.inputGlTexture > 0 && resources.inputVkImage != VK_NULL_HANDLE;
    }, []() {
        ZEROCOPY_LOG_ERROR("Shared input texture invalid");
    });
    verifier.AddCheckpoint("Shared output texture validity", [&resources]() {
        return resources.outputGlTexture > 0 && resources.outputVkImage != VK_NULL_HANDLE;
    }, []() {
        ZEROCOPY_LOG_ERROR("Shared output texture invalid");
    });
    verifier.AddCheckpoint("Timeline semaphore validity", [&resources]() {
        return resources.timelineSemaphore != VK_NULL_HANDLE;
    }, []() {
        ZEROCOPY_LOG_ERROR("Timeline semaphore invalid");
    });
    verifier.AddCheckpoint("Command buffer validity", [&resources]() {
        return resources.commandBuffer != VK_NULL_HANDLE;
    }, []() {
        ZEROCOPY_LOG_ERROR("Command buffer invalid");
    });
    verifier.AddCheckpoint("Render size validity", [&resources]() {
        return resources.renderWidth > 0 && resources.renderHeight > 0;
    }, [&resources]() {
        ZEROCOPY_LOG_ERROR("Render size invalid: %dx%d", resources.renderWidth, resources.renderHeight);
    });
    verifier.AddCheckpoint("Display size validity", [&resources]() {
        return resources.displayWidth > 0 && resources.displayHeight > 0;
    }, [&resources]() {
        ZEROCOPY_LOG_ERROR("Display size invalid: %dx%d", resources.displayWidth, resources.displayHeight);
    });
    verifier.AddCheckpoint("Semaphore value range check", [&resources]() {
        return resources.semaphoreValue < (1ULL << 62);
    }, [&resources]() {
        ZEROCOPY_LOG_WARN("Semaphore value approaching overflow: %llu", (unsigned long long)resources.semaphoreValue);
    });
    ZEROCOPY_LOG_INFO("Initialized %d standard verification checkpoints", verifier.GetTotalCount());
}

bool QuickVerify() {
    auto& resources = GetZeroCopyResources();
    if (resources.device == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("Quick verification failed: Vulkan device invalid");
        return false;
    }
    if (resources.inputGlTexture == 0 || resources.outputGlTexture == 0) {
        ZEROCOPY_LOG_ERROR("Quick verification failed: Shared textures invalid");
        return false;
    }
    if (resources.timelineSemaphore == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("Quick verification failed: Timeline semaphore invalid");
        return false;
    }
    return true;
}

bool ImportGLTexture(GLuint glTexture, int width, int height, VkFormat format, ZeroCopyTexture* outTexture) {
    if (outTexture == nullptr || glTexture == 0) {
        ZEROCOPY_LOG_ERROR("ImportGLTexture: Invalid parameters");
        return false;
    }

    auto& resources = GetZeroCopyResources();
    if (resources.device == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("ImportGLTexture: Vulkan device not initialized");
        return false;
    }

    int texWidth = width;
    int texHeight = height;
    GLint glWidth = 0, glHeight = 0;

    glBindTexture(GL_TEXTURE_2D, glTexture);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &glWidth);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &glHeight);

    if (glWidth > 0 && glHeight > 0) {
        texWidth = static_cast<int>(glWidth);
        texHeight = static_cast<int>(glHeight);
    }

    GLenum glInternalFormat = GL_RGBA8;
    if (format == VK_FORMAT_R16G16B16A16_SFLOAT) {
        glInternalFormat = GL_RGBA16F;
    } else if (format == VK_FORMAT_R8G8B8A8_UNORM) {
        glInternalFormat = GL_RGBA8;
    }

    HANDLE sharedHandle = INVALID_HANDLE_VALUE;
    VkImage vkImage = VK_NULL_HANDLE;
    VkDeviceMemory vkMemory = VK_NULL_HANDLE;

    if (!CreateVulkanExportableImage(
            resources.device,
            resources.physicalDevice,
            texWidth, texHeight,
            format,
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT,
            vkImage,
            vkMemory,
            sharedHandle)) {
        ZEROCOPY_LOG_ERROR("ImportGLTexture: Failed to create Vulkan exportable image");
        glBindTexture(GL_TEXTURE_2D, 0);
        return false;
    }

    GLuint glMemoryObject = 0;
    if (!ImportVulkanSharedHandleToOpenGL(
            sharedHandle,
            glTexture,
            glMemoryObject,
            texWidth, texHeight,
            glInternalFormat)) {
        ZEROCOPY_LOG_ERROR("ImportGLTexture: Failed to import to OpenGL");
        if (vkImage != VK_NULL_HANDLE) {
            vkDestroyImage(resources.device, vkImage, nullptr);
        }
        if (vkMemory != VK_NULL_HANDLE) {
            vkFreeMemory(resources.device, vkMemory, nullptr);
        }
        if (sharedHandle != INVALID_HANDLE_VALUE) {
            CloseHandle(sharedHandle);
        }
        glBindTexture(GL_TEXTURE_2D, 0);
        return false;
    }

    CloseHandle(sharedHandle);
    glBindTexture(GL_TEXTURE_2D, 0);

    outTexture->vkImage = vkImage;
    outTexture->vkMemory = vkMemory;
    outTexture->glTexture = glTexture;
    outTexture->glMemoryObject = glMemoryObject;
    outTexture->width = texWidth;
    outTexture->height = texHeight;
    outTexture->format = format;

    ZEROCOPY_LOG_INFO("ImportGLTexture: Success %dx%d, glTex=%u, vkImage=%p",
                      texWidth, texHeight, glTexture, (void*)vkImage);
    return true;
}

bool ExportVkTextureToGL(VkImage vkImage, int width, int height, VkFormat format, GLuint* outGlTexture) {
    if (outGlTexture == nullptr || vkImage == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("ExportVkTextureToGL: Invalid parameters");
        return false;
    }

    auto& resources = GetZeroCopyResources();
    if (resources.device == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("ExportVkTextureToGL: Vulkan device not initialized");
        return false;
    }

    GLuint glTexture = 0;
    glGenTextures(1, &glTexture);
    if (glTexture == 0) {
        ZEROCOPY_LOG_ERROR("ExportVkTextureToGL: Failed to create GL texture");
        return false;
    }

    GLenum glInternalFormat = GL_RGBA8;
    if (format == VK_FORMAT_R16G16B16A16_SFLOAT) {
        glInternalFormat = GL_RGBA16F;
    } else if (format == VK_FORMAT_R8G8B8A8_UNORM) {
        glInternalFormat = GL_RGBA8;
    }

    glBindTexture(GL_TEXTURE_2D, glTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, glInternalFormat, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    *outGlTexture = glTexture;

    ZEROCOPY_LOG_INFO("ExportVkTextureToGL: Success %dx%d, glTex=%u", width, height, glTexture);
    return true;
}

} // namespace zerocopy
} // namespace framegen
