// Extracted from fsr_jni_impl.cpp
#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"

// Line 5938-6096
JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_blendFSR4Outputs(
    JNIEnv* env, jclass clazz, jlong colorTexture, jlong outputTexture, jfloat blendFactor) {
    FSR_JNI_ENV_CHECK(env, 0);
    if (colorTexture == 0 || outputTexture == 0) {
        LOGE("[blendFSR4Outputs] Invalid textures: color=0x%llX, output=0x%llX",
             (unsigned long long)colorTexture, (unsigned long long)outputTexture);
        return outputTexture;
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE || fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getQueue() == VK_NULL_HANDLE) {
        LOGW("[blendFSR4Outputs] Vulkan not initialized");
        return outputTexture;
    }

    VkImage colorImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(colorTexture));
    VkImage outputImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(outputTexture));

    float clampedBlend = std::clamp(blendFactor, 0.0f, 1.0f);

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool();
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer cmdBuffer = VK_NULL_HANDLE;
    VkResult result = vkAllocateCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &allocInfo, &cmdBuffer);
    if (result != VK_SUCCESS) {
        LOGE("[blendFSR4Outputs] vkAllocateCommandBuffers failed: %d", result);
        return outputTexture;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    result = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        LOGE("[blendFSR4Outputs] vkBeginCommandBuffer failed: %d", result);
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        return outputTexture;
    }

    VkImageMemoryBarrier colorBarrier = {};
    colorBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    colorBarrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    colorBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    colorBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    colorBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    colorBarrier.image = colorImage;
    colorBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    colorBarrier.subresourceRange.baseMipLevel = 0;
    colorBarrier.subresourceRange.levelCount = 1;
    colorBarrier.subresourceRange.baseArrayLayer = 0;
    colorBarrier.subresourceRange.layerCount = 1;
    colorBarrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    colorBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    vkCmdPipelineBarrier(cmdBuffer,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &colorBarrier);

    VkImageMemoryBarrier outputBarrier = {};
    outputBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    outputBarrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    outputBarrier.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    outputBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    outputBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    outputBarrier.image = outputImage;
    outputBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    outputBarrier.subresourceRange.baseMipLevel = 0;
    outputBarrier.subresourceRange.levelCount = 1;
    outputBarrier.subresourceRange.baseArrayLayer = 0;
    outputBarrier.subresourceRange.layerCount = 1;
    outputBarrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    outputBarrier.dstAccessMask = VK_ACCESS_SHADER_WRITE_BIT;

    vkCmdPipelineBarrier(cmdBuffer,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &outputBarrier);

    VkImageBlit blitRegion = {};
    blitRegion.srcSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    blitRegion.srcSubresource.mipLevel = 0;
    blitRegion.srcSubresource.baseArrayLayer = 0;
    blitRegion.srcSubresource.layerCount = 1;
    blitRegion.srcOffsets[0] = {0, 0, 0};
    blitRegion.srcOffsets[1] = {static_cast<int32_t>(GetSwapchainExtent().width),
                                static_cast<int32_t>(GetSwapchainExtent().height), 1};
    blitRegion.dstSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    blitRegion.dstSubresource.mipLevel = 0;
    blitRegion.dstSubresource.baseArrayLayer = 0;
    blitRegion.dstSubresource.layerCount = 1;
    blitRegion.dstOffsets[0] = {0, 0, 0};
    blitRegion.dstOffsets[1] = {static_cast<int32_t>(GetSwapchainExtent().width),
                                static_cast<int32_t>(GetSwapchainExtent().height), 1};

    if (clampedBlend > 0.5f) {
        vkCmdBlitImage(cmdBuffer,
                       colorImage, VK_IMAGE_LAYOUT_GENERAL,
                       outputImage, VK_IMAGE_LAYOUT_GENERAL,
                       1, &blitRegion, VK_FILTER_LINEAR);
    }

    VkImageMemoryBarrier finalBarrier = {};
    finalBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    finalBarrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    finalBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    finalBarrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    finalBarrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    finalBarrier.image = outputImage;
    finalBarrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    finalBarrier.subresourceRange.baseMipLevel = 0;
    finalBarrier.subresourceRange.levelCount = 1;
    finalBarrier.subresourceRange.baseArrayLayer = 0;
    finalBarrier.subresourceRange.layerCount = 1;
    finalBarrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
    finalBarrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    vkCmdPipelineBarrier(cmdBuffer,
                         VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
                         VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                         0, 0, nullptr, 0, nullptr, 1, &finalBarrier);

    result = vkEndCommandBuffer(cmdBuffer);
    if (result != VK_SUCCESS) {
        LOGE("[blendFSR4Outputs] vkEndCommandBuffer failed: %d", result);
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        return outputTexture;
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
        LOGE("[blendFSR4Outputs] vkQueueSubmit failed: %d", result);
        vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);
        return outputTexture;
    }

    vkWaitForFences(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), 1, &fence, VK_TRUE, UINT64_MAX);
    vkDestroyFence(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fence, nullptr);

    vkFreeCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool(), 1, &cmdBuffer);

    LOGD("[blendFSR4Outputs] Blended: color=0x%llX, output=0x%llX, factor=%.3f",
         (unsigned long long)colorTexture, (unsigned long long)outputTexture, clampedBlend);

    return outputTexture;
}

// Line 6357-6363
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_blendFSR4OutputsBoolean(
    JNIEnv* env, jclass clazz,
    jlong colorTexture, jlong outputTexture, jfloat blendFactor) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    jlong result = Java_com_framegeneration_fsr3_FSR3Native_blendFSR4Outputs(env, clazz, colorTexture, outputTexture, blendFactor);
    return (result != 0) ? JNI_TRUE : JNI_FALSE;
}

