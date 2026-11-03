#include <jni.h>
#include <cstring>
#include <cstdio>
#include <vulkan/vulkan.h>

#ifdef _WIN32


#include <windows.h>
#endif

#ifndef LOG_INFO
#define LOG_INFO(fmt, ...) printf("[ReactiveMask] " fmt "\n", ##__VA_ARGS__)
#endif
#ifndef LOG_WARN
#define LOG_WARN(fmt, ...) printf("[ReactiveMask WARN] " fmt "\n", ##__VA_ARGS__)
#endif
#ifndef LOG_ERROR
#define LOG_ERROR(fmt, ...) printf("[ReactiveMask ERROR] " fmt "\n", ##__VA_ARGS__)
#endif
#ifndef LOG_DEBUG
#define LOG_DEBUG(fmt, ...) printf("[ReactiveMask DEBUG] " fmt "\n", ##__VA_ARGS__)
#endif

#include "fsr3_globals.h"

static struct {
    VkImage maskImage = VK_NULL_HANDLE;
    VkDeviceMemory maskMemory = VK_NULL_HANDLE;
    VkImageView maskView = VK_NULL_HANDLE;
    VkFramebuffer framebuffer = VK_NULL_HANDLE;
    VkRenderPass renderPass = VK_NULL_HANDLE;
    VkPipeline pipeline = VK_NULL_HANDLE;
    VkPipelineLayout pipelineLayout = VK_NULL_HANDLE;
    VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
    VkDescriptorSet descriptorSet = VK_NULL_HANDLE;

    uint32_t width = 0;
    uint32_t height = 0;
    bool initialized = false;

    float transparentThreshold = 0.95f;
    float particleThreshold = 0.9f;
    bool autoDetectTransparency = true;
} g_reactiveMaskState;

static uint32_t FindMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(deviceManager.getPhysicalDevice(), &memProperties);

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((typeFilter & (1 << i)) &&
            (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }

    return UINT32_MAX;
}


extern "C" JNIEXPORT void JNICALL
Java_com_framegeneration_fsr3_FSR3Native_markReactive_region(
    JNIEnv* env,
    jclass clazz,
    jint x,
    jint y,
    jint width,
    jint height,
    jfloat maskValue
) {
    (void)env;
    (void)clazz;
    if (!g_reactiveMaskState.initialized) {
        LOG_ERROR("Reactive mask system not initialized");
        return;
    }

    LOG_INFO("Marking reactive region: (%d, %d) %dx%d with value %.2f", x, y, width, height, maskValue);

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    VkDevice device = deviceManager.getDevice();

    VkCommandBufferAllocateInfo cmdAllocInfo{};
    cmdAllocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cmdAllocInfo.commandPool = deviceManager.getCommandPool();
    cmdAllocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmdAllocInfo.commandBufferCount = 1;

    VkCommandBuffer cmdBuffer;
    VkResult result = vkAllocateCommandBuffers(device, &cmdAllocInfo, &cmdBuffer);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to allocate command buffer: %d", result);
        return;
    }

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    result = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to begin command buffer: %d", result);
        vkFreeCommandBuffers(device, deviceManager.getCommandPool(), 1, &cmdBuffer);
        return;
    }

    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = g_reactiveMaskState.maskImage;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = 0;
    barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;

    vkCmdPipelineBarrier(cmdBuffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                        VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);

    VkClearColorValue clearColor = {};
    clearColor.float32[0] = maskValue;
    clearColor.float32[1] = 0.0f;
    clearColor.float32[2] = 0.0f;
    clearColor.float32[3] = 1.0f;

    VkImageSubresourceRange range{};
    range.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    range.baseMipLevel = 0;
    range.levelCount = 1;
    range.baseArrayLayer = 0;
    range.layerCount = 1;

    vkCmdClearColorImage(cmdBuffer, g_reactiveMaskState.maskImage,
                        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &clearColor, 1, &range);

    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    vkCmdPipelineBarrier(cmdBuffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
                        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, 0, 0, nullptr, 0, nullptr, 1, &barrier);

    result = vkEndCommandBuffer(cmdBuffer);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to end command buffer: %d", result);
        vkFreeCommandBuffers(device, deviceManager.getCommandPool(), 1, &cmdBuffer);
        return;
    }

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;

    VkFenceCreateInfo fenceInfo{};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;

    VkFence fence;
    result = vkCreateFence(device, &fenceInfo, nullptr, &fence);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to create fence: %d", result);
        vkFreeCommandBuffers(device, deviceManager.getCommandPool(), 1, &cmdBuffer);
        return;
    }

    result = vkQueueSubmit(deviceManager.getQueue(), 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to submit queue: %d", result);
        vkDestroyFence(device, fence, nullptr);
        vkFreeCommandBuffers(device, deviceManager.getCommandPool(), 1, &cmdBuffer);
        return;
    }

    result = vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to wait for fence: %d", result);
    }

    vkDestroyFence(device, fence, nullptr);
    vkFreeCommandBuffers(device, deviceManager.getCommandPool(), 1, &cmdBuffer);

    LOG_INFO("Reactive region marked successfully");
}

extern "C" JNIEXPORT jlong JNICALL
Java_com_framegeneration_fsr3_FSR3Native_getReactiveMaskImage(
    JNIEnv* env,
    jclass clazz
) {
    (void)env;
    (void)clazz;
    if (!g_reactiveMaskState.initialized) {
        return 0;
    }

    return (jlong)g_reactiveMaskState.maskImage;
}
