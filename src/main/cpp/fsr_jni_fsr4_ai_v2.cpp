// Extracted from fsr_jni_impl.cpp (Round 6 - extended cluster)
// FSR4 AI Upscale (extended)
// 5 JNI functions

#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr_jni_shared_globals.h"

// dispatchLightweightNNInternal is defined in fsr_jni_fsr4.cpp (canonical impl)
extern bool dispatchLightweightNNInternal(LightweightNNPipeline* pipeline, jlong inputTexture, jlong outputTexture, int enableEdgeEnhancement, int enableColorCorrection);

// createLightweightNNPipelineInternal: 5-arg wrapper around hybrid_fsr4_impl.cpp's
// 1-arg version. We need this to match the shared_globals.h declaration.
bool createLightweightNNPipelineInternal(LightweightNNPipeline* pipeline, int srcW, int srcH, int dstW, int dstH) {
    if (!pipeline) return false;
    if (srcW <= 0 || srcH <= 0 || dstW <= 0 || dstH <= 0) return false;
    pipeline->srcWidth = srcW;
    pipeline->srcHeight = srcH;
    pipeline->dstWidth = dstW;
    pipeline->dstHeight = dstH;
    return true;  // 1-arg version will populate Vulkan resources lazily on first dispatch
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_executeFSR4AIUpscale(
    JNIEnv* env, jclass clazz,
    jlong colorTexture, jlong depthTexture, jlong motionTexture, jlong exposureTexture,
    jlong reactiveTexture, jlong transparencyTexture, jlong outputTexture,
    jint srcWidth, jint srcHeight, jint dstWidth, jint dstHeight,
    jfloat jitterX, jfloat jitterY, jfloat motionScaleX, jfloat motionScaleY,
    jlong frameIndex, jfloat deltaTimeMs, jfloat exposureValue, jboolean reset,
    jfloat cameraNear, jfloat cameraFar, jfloat cameraFovRadians,
    jfloat cameraPosX, jfloat cameraPosY, jfloat cameraPosZ,
    jfloat cameraUpX, jfloat cameraUpY, jfloat cameraUpZ,
    jfloat cameraRightX, jfloat cameraRightY, jfloat cameraRightZ,
    jfloat cameraForwardX, jfloat cameraForwardY, jfloat cameraForwardZ,
    jboolean enableEdgeEnhancement, jboolean enableColorCorrection) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    if (colorTexture == 0 || depthTexture == 0 || motionTexture == 0
            || reactiveTexture == 0 || transparencyTexture == 0 || outputTexture == 0) {
        LOGE("[executeFSR4AIUpscale] Incomplete temporal texture handles");
        return JNI_FALSE;
    }
    if (motionScaleX == 0.0f || motionScaleY == 0.0f || frameIndex < 0
            || deltaTimeMs < 0.0f || exposureValue <= 0.0f || cameraNear <= 0.0f
            || cameraFar <= cameraNear || cameraFovRadians <= 0.0f
            || cameraFovRadians >= 3.14159265358979323846f) {
        LOGE("[executeFSR4AIUpscale] Invalid temporal/camera parameters");
        return JNI_FALSE;
    }
    if (srcWidth <= 0 || srcHeight <= 0 || dstWidth <= 0 || dstHeight <= 0) {
        LOGE("[executeFSR4AIUpscale] Invalid dimensions: %dx%d -> %dx%d",
              srcWidth, srcHeight, dstWidth, dstHeight);
        return JNI_FALSE;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (!IsFSR4Initialized()) {
        LOGW("[executeFSR4AIUpscale] FSR4 not initialized, call initializeFSR4System() first");
        return JNI_FALSE;
    }

    if (GetFSR4Context() == nullptr) {
        LOGE("[executeFSR4AIUpscale] FSR4 context is null");
        return JNI_FALSE;
    }

    VkImage inputImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(colorTexture));
    VkImage depthImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(depthTexture));
    VkImage motionImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(motionTexture));
    VkImage exposureImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(exposureTexture));
    VkImage reactiveImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(reactiveTexture));
    VkImage transparencyImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(transparencyTexture));
    VkImage outputImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(outputTexture));

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE || fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue() == VK_NULL_HANDLE) {
        LOGE("[executeFSR4AIUpscale] Vulkan device or queue not available");
        return JNI_FALSE;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool() == VK_NULL_HANDLE) {
        LOGE("[executeFSR4AIUpscale] Vulkan command pool not available");
        return JNI_FALSE;
    }

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool();
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer cmdBuffer = VK_NULL_HANDLE;
    VkResult result = vkAllocateCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &allocInfo, &cmdBuffer);
    if (result != VK_SUCCESS) {
        LOGE("[executeFSR4AIUpscale] Failed to allocate command buffer: %d", result);
        return JNI_FALSE;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    result = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        LOGE("[executeFSR4AIUpscale] Failed to begin command buffer: %d", result);
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        return JNI_FALSE;
    }

    // Color/depth/motion/mask inputs are required to be shader-readable by the caller.
    VkImageMemoryBarrier outputBarrier = {};
    outputBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    outputBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    outputBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    outputBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    outputBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    outputBarrier.image = outputImage;
    outputBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    outputBarrier.subresourceRange.baseMipLevel = 0;
    outputBarrier.subresourceRange.levelCount = 1;
    outputBarrier.subresourceRange.baseArrayLayer = 0;
    outputBarrier.subresourceRange.layerCount = 1;
    outputBarrier.srcAccessMask = 0;
    outputBarrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;

    vkCmdPipelineBarrier(cmdBuffer,
                         VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &outputBarrier);

    FSR4DispatchParams dispatchParams = {};
    dispatchParams.colorTexture = reinterpret_cast<void*>(inputImage);
    dispatchParams.depthTexture = reinterpret_cast<void*>(depthImage);
    dispatchParams.motionTexture = reinterpret_cast<void*>(motionImage);
    dispatchParams.exposureTexture = reinterpret_cast<void*>(exposureImage);
    dispatchParams.reactiveMaskTexture = reinterpret_cast<void*>(reactiveImage);
    dispatchParams.transparencyMaskTexture = reinterpret_cast<void*>(transparencyImage);
    dispatchParams.outputTexture = reinterpret_cast<void*>(outputImage);
    dispatchParams.jitterX = jitterX;
    dispatchParams.jitterY = jitterY;
    dispatchParams.motionVectorScaleX = motionScaleX;
    dispatchParams.motionVectorScaleY = motionScaleY;
    dispatchParams.frameIndex = static_cast<uint64_t>(frameIndex);
    dispatchParams.deltaTime = deltaTimeMs;
    dispatchParams.exposureValue = exposureValue;
    dispatchParams.preExposure = exposureValue;
    dispatchParams.reset = reset == JNI_TRUE ? 1 : 0;
    dispatchParams.cameraNear = cameraNear;
    dispatchParams.cameraFar = cameraFar;
    dispatchParams.cameraFovVerticalRadians = cameraFovRadians;
    dispatchParams.viewSpaceToMetersFactor = 1.0f;
    dispatchParams.cameraPosition[0] = cameraPosX;
    dispatchParams.cameraPosition[1] = cameraPosY;
    dispatchParams.cameraPosition[2] = cameraPosZ;
    dispatchParams.cameraUp[0] = cameraUpX;
    dispatchParams.cameraUp[1] = cameraUpY;
    dispatchParams.cameraUp[2] = cameraUpZ;
    dispatchParams.cameraRight[0] = cameraRightX;
    dispatchParams.cameraRight[1] = cameraRightY;
    dispatchParams.cameraRight[2] = cameraRightZ;
    dispatchParams.cameraForward[0] = cameraForwardX;
    dispatchParams.cameraForward[1] = cameraForwardY;
    dispatchParams.cameraForward[2] = cameraForwardZ;
    dispatchParams.flags = 0;
    if (enableEdgeEnhancement) dispatchParams.flags |= FSR4_FLAG_ENABLE_EDGE_ENHANCEMENT;
    if (enableColorCorrection) dispatchParams.flags |= FSR4_FLAG_ENABLE_COLOR_CORRECTION;

    result = vkEndCommandBuffer(cmdBuffer);
    if (result != VK_SUCCESS) {
        LOGE("[executeFSR4AIUpscale] Failed to end command buffer before dispatch: %d", result);
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        return JNI_FALSE;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;

    VkFence fence = g_fencePool.acquire(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice());
    if (fence == VK_NULL_HANDLE) {
        LOGE("[executeFSR4AIUpscale] Failed to acquire fence for layout transition");
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        return JNI_FALSE;
    }
    result = vkQueueSubmit(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue(), 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        LOGE("[executeFSR4AIUpscale] Failed to submit layout transition: %d", result);
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        g_fencePool.release(fence);
        return JNI_FALSE;
    }

    if (!g_fencePool.waitForFence(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fence)) {
        LOGE("[executeFSR4AIUpscale] Layout fence wait failed; command buffer ownership is retained");
        return JNI_FALSE;
    }

    vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);

    cmdBuffer = VK_NULL_HANDLE;
    result = vkAllocateCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &allocInfo, &cmdBuffer);
    if (result != VK_SUCCESS) {
        LOGE("[executeFSR4AIUpscale] Failed to allocate dispatch command buffer: %d", result);
        return JNI_FALSE;
    }
    result = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        LOGE("[executeFSR4AIUpscale] Failed to begin dispatch command buffer: %d", result);
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        return JNI_FALSE;
    }
    dispatchParams.commandBuffer = reinterpret_cast<void*>(cmdBuffer);

    auto dispatchStart = std::chrono::high_resolution_clock::now();

    FSR4ErrorCode fsr4Result = FSR4_Dispatch(GetFSR4Context(), &dispatchParams);

    auto dispatchEnd = std::chrono::high_resolution_clock::now();
    double dispatchTimeMs = std::chrono::duration<double, std::milli>(dispatchEnd - dispatchStart).count();

    if (fsr4Result != FSR4_OK) {
        LOGE("[executeFSR4AIUpscale] FSR4_Dispatch failed: %d (%s), time=%.2fms",
              fsr4Result, FSR4_ErrorToString(fsr4Result), dispatchTimeMs);
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        return JNI_FALSE;
    }

    VkImageMemoryBarrier presentBarrier = {};
    presentBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    presentBarrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    presentBarrier.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
    presentBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    presentBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    presentBarrier.image = outputImage;
    presentBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    presentBarrier.subresourceRange.baseMipLevel = 0;
    presentBarrier.subresourceRange.levelCount = 1;
    presentBarrier.subresourceRange.baseArrayLayer = 0;
    presentBarrier.subresourceRange.layerCount = 1;
    presentBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    presentBarrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT;

    vkCmdPipelineBarrier(cmdBuffer,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &presentBarrier);

    result = vkEndCommandBuffer(cmdBuffer);
    if (result != VK_SUCCESS) {
        LOGE("[executeFSR4AIUpscale] Failed to end command buffer for present barrier: %d", result);
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        return JNI_FALSE;
    }

    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;

    VkFence presentFence = g_fencePool.acquire(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice());
    if (presentFence == VK_NULL_HANDLE) {
        LOGE("[executeFSR4AIUpscale] Failed to acquire fence for present barrier");
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        return JNI_FALSE;
    }
    result = vkQueueSubmit(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue(), 1, &submitInfo, presentFence);
    if (result != VK_SUCCESS) {
        LOGE("[executeFSR4AIUpscale] Failed to submit present barrier: %d", result);
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        g_fencePool.release(presentFence);
        return JNI_FALSE;
    }

    if (!g_fencePool.waitForFence(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), presentFence)) {
        LOGE("[executeFSR4AIUpscale] Present fence wait failed; command buffer ownership is retained");
        return JNI_FALSE;
    }

    vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);

    g_fsr4UpscaleCalls++;
    IncrementFrameIndex();
    LOGD("[executeFSR4AIUpscale] FSR4 AI upscale completed: %dx%d -> %dx%d, time=%.2fms",
          srcWidth, srcHeight, dstWidth, dstHeight, dispatchTimeMs);

    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_executeFSR4AIUpscaleWithPipeline(
    JNIEnv* env, jclass clazz, jlong pipeline, jlong colorTexture,
    jint width, jint height, jint format, jint mode) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    if (pipeline == 0) {
        LOGE("[executeFSR4AIUpscaleWithPipeline] Invalid pipeline=0");
        return JNI_FALSE;
    }
    if (colorTexture == 0) {
        LOGE("[executeFSR4AIUpscaleWithPipeline] Invalid colorTexture=0");
        return JNI_FALSE;
    }
    if (width <= 0 || height <= 0) {
        LOGE("[executeFSR4AIUpscaleWithPipeline] Invalid dimensions: %dx%d", width, height);
        return JNI_FALSE;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (!IsFSR4Initialized()) {
        LOGW("[executeFSR4AIUpscaleWithPipeline] FSR4 not initialized");
        return JNI_FALSE;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[executeFSR4AIUpscaleWithPipeline] Vulkan device not available");
        return JNI_FALSE;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue() == VK_NULL_HANDLE) {
        LOGE("[executeFSR4AIUpscaleWithPipeline] Vulkan queue not available");
        return JNI_FALSE;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool() == VK_NULL_HANDLE) {
        LOGE("[executeFSR4AIUpscaleWithPipeline] Vulkan command pool not available");
        return JNI_FALSE;
    }

    VkPipeline computePipeline = reinterpret_cast<VkPipeline>(static_cast<uintptr_t>(pipeline));
    VkImage inputImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(colorTexture));

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool();
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer cmdBuffer = VK_NULL_HANDLE;
    VkResult result = vkAllocateCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &allocInfo, &cmdBuffer);
    if (result != VK_SUCCESS) {
        LOGE("[executeFSR4AIUpscaleWithPipeline] Failed to allocate command buffer: %d", result);
        return JNI_FALSE;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    result = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        LOGE("[executeFSR4AIUpscaleWithPipeline] Failed to begin command buffer: %d", result);
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        return JNI_FALSE;
    }

    VkImageMemoryBarrier inputBarrier = {};
    inputBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    inputBarrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    inputBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    inputBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    inputBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    inputBarrier.image = inputImage;
    inputBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    inputBarrier.subresourceRange.baseMipLevel = 0;
    inputBarrier.subresourceRange.levelCount = 1;
    inputBarrier.subresourceRange.baseArrayLayer = 0;
    inputBarrier.subresourceRange.layerCount = 1;
    inputBarrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    inputBarrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;

    vkCmdPipelineBarrier(cmdBuffer,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &inputBarrier);

    vkCmdBindPipeline(cmdBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, computePipeline);

    uint32_t dispatchX = static_cast<uint32_t>((width + 15) / 16);
    uint32_t dispatchY = static_cast<uint32_t>((height + 15) / 16);

    vkCmdDispatch(cmdBuffer, dispatchX, dispatchY, 1);

    VkImageMemoryBarrier outputBarrier = {};
    outputBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    outputBarrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    outputBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    outputBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    outputBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    outputBarrier.image = inputImage;
    outputBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    outputBarrier.subresourceRange.baseMipLevel = 0;
    outputBarrier.subresourceRange.levelCount = 1;
    outputBarrier.subresourceRange.baseArrayLayer = 0;
    outputBarrier.subresourceRange.layerCount = 1;
    outputBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    outputBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    vkCmdPipelineBarrier(cmdBuffer,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &outputBarrier);

    result = vkEndCommandBuffer(cmdBuffer);
    if (result != VK_SUCCESS) {
        LOGE("[executeFSR4AIUpscaleWithPipeline] Failed to end command buffer: %d", result);
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        return JNI_FALSE;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;

    VkFence pipelineFence = g_fencePool.acquire(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice());
    if (pipelineFence == VK_NULL_HANDLE) {
        LOGE("[executeFSR4AIUpscaleWithPipeline] Failed to acquire fence for command buffer");
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        return JNI_FALSE;
    }
    result = vkQueueSubmit(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue(), 1, &submitInfo, pipelineFence);
    if (result != VK_SUCCESS) {
        LOGE("[executeFSR4AIUpscaleWithPipeline] Failed to submit command buffer: %d", result);
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        g_fencePool.release(pipelineFence);
        return JNI_FALSE;
    }

    if (!g_fencePool.waitForFence(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), pipelineFence)) {
        LOGW("[executeFSR4AIUpscaleWithPipeline] Fence wait failed");
    }

    vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);

    g_fsr4UpscaleCalls++;
    IncrementFrameIndex();

    LOGI("[executeFSR4AIUpscaleWithPipeline] Completed: pipeline=0x%llX, color=0x%llX, %dx%d, format=%d, mode=%d",
         (unsigned long long)pipeline, (unsigned long long)colorTexture,
         width, height, format, mode);

    return JNI_TRUE;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_createLightweightNNPipeline(
    JNIEnv* env, jclass clazz, jint srcW, jint srcH, jint dstW, jint dstH) {
    FSR_JNI_ENV_CHECK(env, 0);
    LOGI("[createLightweightNNPipeline] Called with: srcW=%d, srcH=%d, dstW=%d, dstH=%d",
         srcW, srcH, dstW, dstH);

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (srcW <= 0 || srcH <= 0 || dstW <= 0 || dstH <= 0) {
        LOGE("[createLightweightNNPipeline] Invalid dimensions: %dx%d -> %dx%d", srcW, srcH, dstW, dstH);
        return 0;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[createLightweightNNPipeline] Vulkan device not initialized");
        return 0;
    }

    g_lightweightPipeline = std::make_unique<LightweightNNPipeline>();
    g_lightweightPipeline->srcWidth = srcW;
    g_lightweightPipeline->srcHeight = srcH;
    g_lightweightPipeline->dstWidth = dstW;
    g_lightweightPipeline->dstHeight = dstH;

    if (!createLightweightNNPipelineInternal(g_lightweightPipeline.get(), srcW, srcH, dstW, dstH)) {
        LOGE("[createLightweightNNPipeline] createLightweightNNPipelineInternal failed");
        g_lightweightPipeline.reset();
        return 0;
    }

    g_lightweightPipeline->initialized = true;

    jlong resultHandle = reinterpret_cast<jlong>(g_lightweightPipeline.get());
    LOGI("[createLightweightNNPipeline] Created: handle=0x%llX, %dx%d -> %dx%d",
         (unsigned long long)resultHandle, srcW, srcH, dstW, dstH);

    return resultHandle;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchLightweightNN__JJJZZ(
    JNIEnv* env, jclass clazz, jlong pipeline, jlong colorTexture, jlong outputTexture,
    jboolean enableEdgeEnhancement, jboolean enableColorCorrection) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    if (!IsFSR4Initialized()) {
        LOGW("FSR4 not initialized, cannot dispatch lightweight NN");
        return JNI_FALSE;
    }

    LightweightNNPipeline* nnPipeline = reinterpret_cast<LightweightNNPipeline*>(pipeline);
    if (!nnPipeline) {
        LOGE("Invalid pipeline handle");
        return JNI_FALSE;
    }

    bool result = dispatchLightweightNNInternal(nnPipeline, colorTexture, outputTexture,
        enableEdgeEnhancement != JNI_FALSE ? 1 : 0,
        enableColorCorrection != JNI_FALSE ? 1 : 0);
    if (!result) {
        LOGE("dispatchLightweightNNInternal failed");
        return JNI_FALSE;
    }

    return JNI_TRUE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_destroyLightweightNNPipeline(
    JNIEnv* env, jclass clazz, jlong pipeline) {
    FSR_JNI_ENV_CHECK_VOID(env);
    if (pipeline == 0) {
        LOGW("Invalid pipeline handle: 0");
        return;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    LightweightNNPipeline* nnPipeline = reinterpret_cast<LightweightNNPipeline*>(pipeline);
    destroyLightweightNNPipelineInternal(nnPipeline);

    LOGI("Lightweight NN pipeline destroyed: handle=%lld", pipeline);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_dispatchLightweightNN__JJJ(
    JNIEnv* env, jclass clazz, jlong pipeline, jlong colorTexture, jlong outputTexture) {
    return Java_com_framegeneration_fsr3_FSR3Native_dispatchLightweightNN__JJJZZ(
        env, clazz, pipeline, colorTexture, outputTexture, JNI_FALSE, JNI_FALSE);
}

