#include "fsr3_zerocopy_internal.h"

namespace framegen {
namespace zerocopy {

void FrameStatistics::PrintReport() const {
    std::cout << "========== Zero-frame Sync Statistics Report ==========" << std::endl;
    std::cout << "Total frames: " << totalFrames << std::endl;
    std::cout << "Successful frames: " << successfulFrames << std::endl;
    std::cout << "Failed frames: " << failedFrames << std::endl;
    std::cout << "Dropped frames: " << droppedFrames << std::endl;
    std::cout << "Success rate: " << GetSuccessRate() << "%" << std::endl;
    std::cout << "Frame time:" << std::endl;
    std::cout << "  Average: " << avgFrameTimeMs << " ms" << std::endl;
    std::cout << "  Min: " << minFrameTimeMs << " ms" << std::endl;
    std::cout << "  Max: " << maxFrameTimeMs << " ms" << std::endl;
    std::cout << "GPU time:" << std::endl;
    std::cout << "  Average: " << avgGpuTimeMs << " ms" << std::endl;
    std::cout << "Sync time:" << std::endl;
    std::cout << "  Average: " << avgSyncTimeMs << " ms" << std::endl;
    std::cout << "=========================================" << std::endl;
}

static ZeroFrameSyncManager g_zeroFrameSyncManager;

ZeroFrameSyncManager& framegen::zerocopy::GetZeroFrameSyncManager() {
    return g_zeroFrameSyncManager;
}

bool framegen::zerocopy::ZeroFrameSyncManager::Initialize(
    VkDevice vkDevice,
    VkPhysicalDevice vkPhysicalDevice,
    VkInstance vkInstance,
    VkQueue vkQueue,
    uint32_t vkQueueFamilyIndex,
    int width,
    int height,
    int dispWidth,
    int dispHeight
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (initialized) {
        ZEROCOPY_LOG_INFO("ZeroFrameSyncManager already initialized, skipping");
        return true;
    }

    ZEROCOPY_LOG_INFO("========== Initializing Zero-frame Sync Manager ==========");
    ZEROCOPY_LOG_INFO("Render size: %dx%d", width, height);
    ZEROCOPY_LOG_INFO("Display size: %dx%d", dispWidth, dispHeight);

    if (vkDevice == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("Invalid Vulkan device handle");
        return false;
    }

    if (vkPhysicalDevice == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("Invalid Vulkan physical device handle");
        return false;
    }

    if (vkQueue == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("Invalid Vulkan queue handle");
        return false;
    }

    if (width <= 0 || height <= 0) {
        ZEROCOPY_LOG_ERROR("Invalid render size: %dx%d", width, height);
        return false;
    }

    if (dispWidth <= 0 || dispHeight <= 0) {
        ZEROCOPY_LOG_ERROR("Invalid display size: %dx%d", dispWidth, dispHeight);
        return false;
    }

    device = vkDevice;
    physicalDevice = vkPhysicalDevice;
    instance = vkInstance;
    queue = vkQueue;
    queueFamilyIndex = vkQueueFamilyIndex;
    renderWidth = width;
    renderHeight = height;
    displayWidth = dispWidth;
    displayHeight = dispHeight;

    if (!InitializeZeroCopyInterop(
            device,
            physicalDevice,
            instance,
            queue,
            queueFamilyIndex,
            renderWidth,
            renderHeight,
            displayWidth,
            displayHeight
        )) {
        ZEROCOPY_LOG_ERROR("Zero-copy interop initialization failed");
        return false;
    }
    ZEROCOPY_LOG_INFO("Step 1/2: Zero-copy interop initialization complete");

    GLuint inputTexture = GetInputGlTexture();
    if (inputTexture == 0) {
        ZEROCOPY_LOG_ERROR("Failed to get input texture");
        return false;
    }

    if (!fboManager.Initialize(renderWidth, renderHeight, inputTexture)) {
        ZEROCOPY_LOG_ERROR("Frame buffer manager initialization failed");
        return false;
    }
    ZEROCOPY_LOG_INFO("Step 2/2: Frame buffer manager initialization complete");

    currentSemaphoreValue = GetSemaphoreValue();
    initialized = true;
    frameInProgress = false;
    resetHistory = true;

    stats.Reset();

    ZEROCOPY_LOG_INFO("========== Zero-frame Sync Manager Initialization Complete ==========");
    ZEROCOPY_LOG_INFO("Input texture: %u", inputTexture);
    ZEROCOPY_LOG_INFO("Output texture: %u", GetOutputGlTexture());
    ZEROCOPY_LOG_INFO("Initial semaphore value: %llu", (unsigned long long)currentSemaphoreValue);

    return true;
}

void framegen::zerocopy::ZeroFrameSyncManager::beginFrame() {
    if (!initialized) {
        ZEROCOPY_LOG_ERROR("beginFrame: Zero-frame sync manager not initialized");
        return;
    }

    if (frameInProgress) {
        ZEROCOPY_LOG_ERROR("beginFrame: Previous frame not ended, nested frame detected");
        return;
    }

    frameStartTimeNs = GetCurrentTimestampNs();
    stats.RecordFrameStart(frameStartTimeNs);

    ZEROCOPY_LOG_DEBUG("========== Frame Start ==========");
    ZEROCOPY_LOG_DEBUG("Frame index: %llu", (unsigned long long)(stats.totalFrames + 1));

    fboManager.BeginFrame();

    frameInProgress = true;

    ZEROCOPY_LOG_DEBUG("Frame environment prepared, waiting for game rendering");
}

bool framegen::zerocopy::ZeroFrameSyncManager::endFrame() {
    if (!initialized) {
        ZEROCOPY_LOG_ERROR("endFrame: Zero-frame sync manager not initialized");
        return false;
    }

    if (!frameInProgress) {
        ZEROCOPY_LOG_ERROR("endFrame: No frame in progress");
        return false;
    }

    ZEROCOPY_LOG_DEBUG("========== End Frame ==========");
    ZEROCOPY_LOG_DEBUG("Starting FSR processing flow");

    uint64_t syncStartTime = GetCurrentTimestampNs();

    fboManager.EndFrame();

    GLuint inputTexture = GetInputGlTexture();
    GLuint outputTexture = GetOutputGlTexture();
    VkImage inputVkImage = g_resources.inputVkImage;
    VkImage outputVkImage = g_resources.outputVkImage;

    if (inputTexture == 0 || outputTexture == 0) {
        ZEROCOPY_LOG_ERROR("endFrame: Invalid texture handle");
        frameInProgress = false;
        return false;
    }

    if (inputVkImage == VK_NULL_HANDLE || outputVkImage == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("endFrame: Invalid Vulkan image handle");
        frameInProgress = false;
        return false;
    }

    uint64_t glSignalValue = 0;
    uint64_t vkSignalValue = 0;
    if (!TryAllocateTimelineSignalPair(g_resources.semaphoreValue, glSignalValue, vkSignalValue)) {
        ZEROCOPY_LOG_ERROR("endFrame: timeline semaphore value exhausted");
        RecordSyncFailure("endFrame::AllocateTimelineValues", __FILE__, __LINE__);
        frameInProgress = false;
        return false;
    }

    ZEROCOPY_LOG_DEBUG("Sync timeline:");
    ZEROCOPY_LOG_DEBUG("  Current value: %llu", (unsigned long long)currentSemaphoreValue);
    ZEROCOPY_LOG_DEBUG("  GL signal value: %llu", (unsigned long long)glSignalValue);
    ZEROCOPY_LOG_DEBUG("  VK signal value: %llu", (unsigned long long)vkSignalValue);

    if (!GLSignalSemaphore(g_resources.glTimelineSemaphore, glSignalValue,
                           inputTexture, GL_LAYOUT_SHADER_READ_ONLY_EXT)) {
        ZEROCOPY_LOG_ERROR("endFrame: GL signal operation failed");
        RecordSyncFailure("endFrame::GLSignalSemaphore", __FILE__, __LINE__);
        frameInProgress = false;
        return false;
    }
    ZEROCOPY_LOG_DEBUG("Step 1/5: GL signal emitted successfully");

    VkCommandBuffer cmdBuffer = g_commandPool.Acquire();
    if (cmdBuffer == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("endFrame: Failed to acquire command buffer");
        RecordSyncFailure("endFrame::AcquireCommandBuffer", __FILE__, __LINE__);
        frameInProgress = false;
        return false;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult result = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("endFrame: Failed to begin command buffer recording: %d", result);
        g_commandPool.Release(cmdBuffer);
        RecordSyncFailure("endFrame::vkBeginCommandBuffer", __FILE__, __LINE__);
        frameInProgress = false;
        return false;
    }
    ZEROCOPY_LOG_DEBUG("Step 2/5: Command buffer recording started");

    TransitionImageLayout(
        cmdBuffer,
        inputVkImage,
        g_resources.inputPreviousFrameLayout,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
    );

    g_resources.inputCurrentLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    TransitionImageLayout(
        cmdBuffer,
        outputVkImage,
        g_resources.outputPreviousFrameLayout,
        VK_IMAGE_LAYOUT_GENERAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
    );

    g_resources.outputCurrentLayout = VK_IMAGE_LAYOUT_GENERAL;
    ZEROCOPY_LOG_DEBUG("Step 3/5: Image layout transition complete");

    FfxResource inputResource = CreateFSRResourceFromSharedTexture(
        inputVkImage,
        VK_NULL_HANDLE,
        static_cast<uint32_t>(renderWidth),
        static_cast<uint32_t>(renderHeight),
        VK_FORMAT_R8G8B8A8_UNORM,  // VK_FORMAT_R8G8B8A8_UNORM
        true,
        "FrameInput"
    );

    FfxResource outputResource = CreateFSRResourceFromSharedTexture(
        outputVkImage,
        VK_NULL_HANDLE,
        static_cast<uint32_t>(displayWidth),
        static_cast<uint32_t>(displayHeight),
        VK_FORMAT_R8G8B8A8_UNORM,  // VK_FORMAT_R8G8B8A8_UNORM
        false,
        "FrameOutput"
    );

    FfxFsr3UpscalerDispatchDescription dispatchDesc = {};
    dispatchDesc.commandList = cmdBuffer;
    dispatchDesc.color = inputResource;
    dispatchDesc.output = outputResource;
    dispatchDesc.jitterOffset.x = jitterX;
    dispatchDesc.jitterOffset.y = jitterY;
    dispatchDesc.motionVectorScale.x = static_cast<float>(renderWidth);
    dispatchDesc.motionVectorScale.y = static_cast<float>(renderHeight);
    dispatchDesc.renderSize.width = static_cast<uint32_t>(renderWidth);
    dispatchDesc.renderSize.height = static_cast<uint32_t>(renderHeight);
    dispatchDesc.enableSharpening = (sharpness > 0.0f);
    dispatchDesc.sharpness = sharpness;
    dispatchDesc.frameTimeDelta = frameTimeDelta;
    dispatchDesc.preExposure = 1.0f;
    dispatchDesc.reset = resetHistory;
    dispatchDesc.cameraNear = 0.1f;
    dispatchDesc.cameraFar = 1000.0f;
    dispatchDesc.cameraFovAngleVertical = 1.047f;
    dispatchDesc.viewSpaceToMetersFactor = 1.0f;

    if (!g_resources.fsr3UpscalerContextValid) {
        ZEROCOPY_LOG_ERROR("endFrame: FSR3 upscaler context invalid, cannot execute dispatch");
        VkResult endResult = vkEndCommandBuffer(cmdBuffer);
        if (endResult != VK_SUCCESS) {
            ZEROCOPY_LOG_ERROR("endFrame: Error path end command buffer failed: %d", endResult);
        }
        g_commandPool.Release(cmdBuffer);
        RecordSyncFailure("endFrame::fsr3UpscalerContextValid", __FILE__, __LINE__);
        frameInProgress = false;
        return false;
    }

    FfxErrorCode errorCode = ffxFsr3UpscalerContextDispatch(
        &g_resources.fsr3UpscalerContext,
        &dispatchDesc
    );

    if (errorCode != FFX_OK) {
        ZEROCOPY_LOG_ERROR("endFrame: FSR dispatch failed: %d", errorCode);
        VkResult endResult = vkEndCommandBuffer(cmdBuffer);
        if (endResult != VK_SUCCESS) {
            ZEROCOPY_LOG_ERROR("endFrame: Error path end command buffer failed: %d", endResult);
        }
        g_commandPool.Release(cmdBuffer);
        RecordSyncFailure("endFrame::ffxFsr3UpscalerContextDispatch", __FILE__, __LINE__);
        frameInProgress = false;
        return false;
    }
    ZEROCOPY_LOG_DEBUG("Step 4/5: FSR dispatch successful");

    TransitionImageLayout(
        cmdBuffer,
        outputVkImage,
        VK_IMAGE_LAYOUT_GENERAL,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT
    );

    result = vkEndCommandBuffer(cmdBuffer);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("endFrame: End command buffer recording failed: %d", result);
        g_commandPool.Release(cmdBuffer);
        RecordSyncFailure("endFrame::vkEndCommandBuffer", __FILE__, __LINE__);
        frameInProgress = false;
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
    submitInfo.pWaitSemaphores = &g_resources.timelineSemaphore;
    submitInfo.pWaitDstStageMask = &waitStage;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = &g_resources.timelineSemaphore;

    result = g_commandPool.Submit(queue, cmdBuffer, submitInfo);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("endFrame: Vulkan queue submit failed: %d", result);
        RecordSyncFailure("endFrame::vkQueueSubmit", __FILE__, __LINE__);
        frameInProgress = false;
        return false;
    }
    ZEROCOPY_LOG_DEBUG("Step 5/5: Vulkan submit successful");

    if (!GLWaitSemaphore(g_resources.glTimelineSemaphore, vkSignalValue,
                         outputTexture, GL_LAYOUT_GENERAL_EXT)) {
        ZEROCOPY_LOG_ERROR("endFrame: GL wait operation failed");
        RecordSyncFailure("endFrame::GLWaitSemaphore", __FILE__, __LINE__);
        frameInProgress = false;
        return false;
    }
    ZEROCOPY_LOG_DEBUG("Sync complete: GL wait signal %llu successful", (unsigned long long)vkSignalValue);

    currentSemaphoreValue = vkSignalValue;

    uint64_t syncEndTime = GetCurrentTimestampNs();
    double syncTimeMs = static_cast<double>(syncEndTime - syncStartTime) / 1000000.0;

    if (resetHistory) {
        resetHistory = false;
        ZEROCOPY_LOG_DEBUG("History reset flag cleared");
    }

    frameInProgress = false;
    lastFrameEndTimeNs = syncEndTime;

    g_resources.inputPreviousFrameLayout  = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    g_resources.outputPreviousFrameLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    stats.RecordFrameEnd(syncEndTime, true, 0.0, syncTimeMs);
    RecordSyncSuccess();

    ZEROCOPY_LOG_DEBUG("Frame processing complete: semaphore value=%llu, sync time=%.2f ms", 
                      (unsigned long long)currentSemaphoreValue, syncTimeMs);

    return true;
}

void framegen::zerocopy::ZeroFrameSyncManager::present() {
    if (!initialized) {
        ZEROCOPY_LOG_ERROR("present: Zero-frame sync manager not initialized");
        return;
    }

    ZEROCOPY_LOG_DEBUG("========== Present Frame ==========");

    GLuint outputTexture = GetOutputGlTexture();
    if (outputTexture == 0) {
        ZEROCOPY_LOG_ERROR("present: Output texture invalid");
        return;
    }

    GLint currentReadFbo = 0;
    GLint currentDrawFbo = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &currentReadFbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &currentDrawFbo);

    GLint savedTexture = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &savedTexture);

    FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, outputTexture);

    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);

    glViewport(0, 0, displayWidth, displayHeight);

    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);

    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0, displayWidth, 0, displayHeight, -1, 1);

    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();

    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, outputTexture);

    glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

    glBegin(GL_QUADS);
    glTexCoord2f(0.0f, 1.0f); glVertex2f(0.0f, 0.0f);
    glTexCoord2f(1.0f, 1.0f); glVertex2f(static_cast<float>(displayWidth), 0.0f);
    glTexCoord2f(1.0f, 0.0f); glVertex2f(static_cast<float>(displayWidth), static_cast<float>(displayHeight));
    glTexCoord2f(0.0f, 0.0f); glVertex2f(0.0f, static_cast<float>(displayHeight));
    glEnd();

    glDisable(GL_TEXTURE_2D);

    glMatrixMode(GL_PROJECTION);
    glPopMatrix();

    glMatrixMode(GL_MODELVIEW);
    glPopMatrix();

    glBindTexture(GL_TEXTURE_2D, savedTexture);
    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_READ_FRAMEBUFFER, currentReadFbo);
    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, currentDrawFbo);

    glFlush();

    ZEROCOPY_LOG_DEBUG("Frame present complete");
}

void framegen::zerocopy::ZeroFrameSyncManager::Cleanup() {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    ZEROCOPY_LOG_INFO("========== Cleaning Up Zero-frame Sync Manager ==========");

    if (frameInProgress) {
        ZEROCOPY_LOG_INFO("Waiting for frame in progress with a bounded fence wait...");
        VkResult waitResult = g_commandPool.WaitForInflight();
        if (waitResult != VK_SUCCESS) {
            ZEROCOPY_LOG_ERROR("ZeroFrameSyncManager::Cleanup: wait failed: %d", waitResult);
            RecordSyncFailure("ZeroFrameSyncManager::Cleanup::WaitForInflight", __FILE__, __LINE__);
            if (waitResult == VK_ERROR_DEVICE_LOST) {
                GetFallbackState().useFallback = true;
            }
            return;
        }
        frameInProgress = false;
    }

    fboManager.Cleanup();
    ZEROCOPY_LOG_INFO("Step 1/2: Frame buffer manager cleanup complete");

    if (!CleanupZeroCopyInteropLocked()) {
        ZEROCOPY_LOG_ERROR("ZeroFrameSyncManager::Cleanup: zero-copy resources retained");
        return;
    }
    ZEROCOPY_LOG_INFO("Step 2/2: Zero-copy interop cleanup complete");

    device = VK_NULL_HANDLE;
    physicalDevice = VK_NULL_HANDLE;
    instance = VK_NULL_HANDLE;
    queue = VK_NULL_HANDLE;
    queueFamilyIndex = 0;

    renderWidth = 0;
    renderHeight = 0;
    displayWidth = 0;
    displayHeight = 0;

    currentSemaphoreValue = 0;
    initialized = false;

    ZEROCOPY_LOG_INFO("========== Zero-frame Sync Manager Cleanup Complete ==========");

    stats.PrintReport();
}

GLuint framegen::zerocopy::ZeroFrameSyncManager::GetInputTexture() const {
    return GetInputGlTexture();
}

GLuint framegen::zerocopy::ZeroFrameSyncManager::GetOutputTexture() const {
    return GetOutputGlTexture();
}

} // namespace zerocopy
} // namespace framegen
