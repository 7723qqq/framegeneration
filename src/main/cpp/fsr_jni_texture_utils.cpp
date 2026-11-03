/**
 * @file fsr_jni_texture_utils.cpp
 * @brief FSR JNI texture utilities
 * 
 * This file provides JNI texture mapping utilities.
 * These JNI functions are implemented in fsr_jni_impl.cpp.
 */

#include "fsr_jni_base.h"
#include "texture_mapper_utils.h"

namespace fsr3 {
namespace jni {
namespace texture {

// ============================================================================

// ============================================================================

/**
 * @brief  Vulkan 
 */
bool validateVkImageHandle(VkImage image, VkDevice device) {
    if (image == VK_NULL_HANDLE) {
        LOGW("[validateVkImageHandle] Invalid VK_NULL_HANDLE image");
        return false;
    }
    if (device == VK_NULL_HANDLE) {
        LOGW("[validateVkImageHandle] Invalid VK_NULL_HANDLE device");
        return false;
    }
    return true;
}

/**
 * @brief  Vulkan 
 */
VkImageView createImageView(VkDevice device, VkImage image, VkFormat format) {
    VkImageViewCreateInfo viewInfo{};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    VkImageView imageView;
    VkResult result = vkCreateImageView(device, &viewInfo, nullptr, &imageView);
    if (result != VK_SUCCESS) {
        LOGE("[createImageView] vkCreateImageView failed: %d", result);
        return VK_NULL_HANDLE;
    }

    return imageView;
}

/**
 * @brief  Vulkan 
 */
void destroyImageWithMemory(VkDevice device, VkImage image, VkDeviceMemory memory) {
    if (image != VK_NULL_HANDLE) {
        vkDestroyImage(device, image, nullptr);
    }
    if (memory != VK_NULL_HANDLE) {
        vkFreeMemory(device, memory, nullptr);
    }
}

/**
 * @brief 
 */
VkMemoryRequirements getImageMemoryRequirements(VkDevice device, VkImage image) {
    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(device, image, &memRequirements);
    return memRequirements;
}

/**
 * @brief Set default texture parameters
 * Set default parameters for Vulkan images, including image validation and logging
 * Note: Full image layout transition requires a command buffer; this function only sets basic validation and logging
 * @param device Vulkan device handle
 * @param image Vulkan image handle
 */
void setDefaultTextureParams(VkDevice device, VkImage image) {
    if (device == VK_NULL_HANDLE) {
        LOGW("[setDefaultTextureParams] Invalid VK_NULL_HANDLE device");
        return;
    }
    if (image == VK_NULL_HANDLE) {
        LOGW("[setDefaultTextureParams] Invalid VK_NULL_HANDLE image");
        return;
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(device, image, &memRequirements);

    VkImageAspectFlags aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    VkCommandPool commandPool = deviceManager.getCommandPool();
    VkQueue queue = deviceManager.getGraphicsQueue();

    if (commandPool == VK_NULL_HANDLE || queue == VK_NULL_HANDLE) {
        LOGW("[setDefaultTextureParams] No command pool or queue available, skipping layout transition");
        LOGI("[setDefaultTextureParams] Image params: size=%llu, alignment=%u, aspect=%u, format=%d",
             (unsigned long long)memRequirements.size,
             memRequirements.alignment,
             aspectMask,
             format);
        return;
    }

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer cmdBuffer;
    VkResult result = vkAllocateCommandBuffers(device, &allocInfo, &cmdBuffer);
    if (result != VK_SUCCESS) {
        LOGE("[setDefaultTextureParams] vkAllocateCommandBuffers failed: %d", result);
        return;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    result = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        LOGE("[setDefaultTextureParams] vkBeginCommandBuffer failed: %d", result);
        vkFreeCommandBuffers(device, commandPool, 1, &cmdBuffer);
        return;
    }

    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = aspectMask;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    vkCmdPipelineBarrier(
        cmdBuffer,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
        0,
        0, nullptr,
        0, nullptr,
        1, &barrier
    );

    result = vkEndCommandBuffer(cmdBuffer);
    if (result != VK_SUCCESS) {
        LOGE("[setDefaultTextureParams] vkEndCommandBuffer failed: %d", result);
        vkFreeCommandBuffers(device, commandPool, 1, &cmdBuffer);
        return;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;

    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence;
    result = vkCreateFence(device, &fenceInfo, nullptr, &fence);
    if (result != VK_SUCCESS) {
        LOGE("[setDefaultTextureParams] vkCreateFence failed: %d", result);
        vkFreeCommandBuffers(device, commandPool, 1, &cmdBuffer);
        return;
    }

    result = vkQueueSubmit(queue, 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        LOGE("[setDefaultTextureParams] vkQueueSubmit failed: %d", result);
        vkDestroyFence(device, fence, nullptr);
        vkFreeCommandBuffers(device, commandPool, 1, &cmdBuffer);
        return;
    }

    result = vkWaitForFences(device, 1, &fence, VK_TRUE, 1000000000ULL);
    if (result != VK_SUCCESS) {
        LOGE("[setDefaultTextureParams] vkWaitForFences failed: %d", result);
    }

    vkDestroyFence(device, fence, nullptr);
    vkFreeCommandBuffers(device, commandPool, 1, &cmdBuffer);

    LOGI("[setDefaultTextureParams] Layout transition: UNDEFINED -> SHADER_READ_ONLY_OPTIMAL, size=%llu, alignment=%u",
         (unsigned long long)memRequirements.size,
         memRequirements.alignment);
}

}  // namespace texture
}  // namespace jni
}  // namespace fsr3
