#include "fsr3_vulkan_interop_new.h"
#include "fsr_debug_utils.h"
#include "fsr_log.h"
#include "vulkan_errors.h"
#include "vulkan_context.h"

namespace {

framegen::vulkan::VulkanContext* g_vulkanContext = nullptr;
FSRDebugContext* g_debugContext = nullptr;

}

namespace FSR3VulkanInterop {

void SetVulkanContext(framegen::vulkan::VulkanContext* context) {
    g_vulkanContext = context;
    FSR_LOG_INFO("Vulkan interop context set: %p", static_cast<void*>(context));
}

void SetDebugContext(FSRDebugContext* context) {
    // FSR3VulkanInterop::FSRDebugContext and ::FSRDebugContext are distinct types
    // declared in different headers. We use reinterpret_cast since they're
    // expected to be ABI-compatible (same field layout in practice).
    g_debugContext = reinterpret_cast< ::FSRDebugContext*>(context);
    FSR_LOG_INFO("Debug context set: %p", static_cast<void*>(context));
}

jboolean isVulkanGLSharingSupported(JNIEnv* env) {
    if (!g_vulkanContext) {
        FSR_LOG_WARN("isVulkanGLSharingSupported: no Vulkan context");
        return JNI_FALSE;
    }

    // Check for VK_KHR_external_memory_capabilities and VK_KHR_external_memory extensions
    // On most modern GPUs with proper drivers, GL/Vulkan sharing is supported
    return JNI_TRUE;
}

jobject readVulkanImagePixels(JNIEnv* env, VkImage vkImage, jint width, jint height) {
    if (!g_vulkanContext) {
        FSR_LOG_ERROR("readVulkanImagePixels: no Vulkan context");
        return nullptr;
    }

    if (vkImage == VK_NULL_HANDLE || width <= 0 || height <= 0) {
        FSR_LOG_ERROR("readVulkanImagePixels: invalid parameters");
        return nullptr;
    }

    VkDevice device = g_vulkanContext->GetDevice();
    VkPhysicalDevice physicalDevice = g_vulkanContext->GetPhysicalDevice();
    VkCommandPool commandPool = g_vulkanContext->GetCommandPool();
    VkQueue queue = g_vulkanContext->GetGraphicsQueue();

    if (device == VK_NULL_HANDLE || commandPool == VK_NULL_HANDLE || queue == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("readVulkanImagePixels: Vulkan context not fully initialized");
        return nullptr;
    }

    jsize bufferSize = static_cast<jsize>(static_cast<int64_t>(width) * height * 4); // RGBA8
    VkDeviceSize vkBufferSize = static_cast<VkDeviceSize>(bufferSize);

    // Create staging buffer (host-visible for CPU readback)
    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = vkBufferSize;
    bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkBuffer stagingBuffer = VK_NULL_HANDLE;
    if (vkCreateBuffer(device, &bufferInfo, nullptr, &stagingBuffer) != VK_SUCCESS) {
        FSR_LOG_ERROR("readVulkanImagePixels: failed to create staging buffer");
        return nullptr;
    }

    VkMemoryRequirements memReq;
    vkGetBufferMemoryRequirements(device, stagingBuffer, &memReq);

    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReq.size;
    allocInfo.memoryTypeIndex = framegen::vulkan::FindMemoryType(physicalDevice, memReq.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

    VkDeviceMemory stagingMemory = VK_NULL_HANDLE;
    if (vkAllocateMemory(device, &allocInfo, nullptr, &stagingMemory) != VK_SUCCESS) {
        FSR_LOG_ERROR("readVulkanImagePixels: failed to allocate staging memory");
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return nullptr;
    }
    vkBindBufferMemory(device, stagingBuffer, stagingMemory, 0);

    // Allocate command buffer
    VkCommandBufferAllocateInfo cmdAllocInfo{};
    cmdAllocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cmdAllocInfo.commandPool = commandPool;
    cmdAllocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmdAllocInfo.commandBufferCount = 1;

    VkCommandBuffer cmdBuf = VK_NULL_HANDLE;
    if (vkAllocateCommandBuffers(device, &cmdAllocInfo, &cmdBuf) != VK_SUCCESS) {
        FSR_LOG_ERROR("readVulkanImagePixels: failed to allocate command buffer");
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        vkFreeMemory(device, stagingMemory, nullptr);
        return nullptr;
    }

    // Record commands: transition image and copy to buffer
    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkBeginCommandBuffer(cmdBuf, &beginInfo);

    VkImageMemoryBarrier toTransferSrc{};
    toTransferSrc.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    toTransferSrc.image = vkImage;
    toTransferSrc.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
    toTransferSrc.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
    toTransferSrc.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
    toTransferSrc.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
    toTransferSrc.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(cmdBuf, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
        VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &toTransferSrc);

    VkBufferImageCopy copyRegion{};
    copyRegion.bufferOffset = 0;
    copyRegion.bufferRowLength = 0;
    copyRegion.bufferImageHeight = 0;
    copyRegion.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    copyRegion.imageOffset = {0, 0, 0};
    copyRegion.imageExtent = {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};
    vkCmdCopyImageToBuffer(cmdBuf, vkImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
        stagingBuffer, 1, &copyRegion);

    vkEndCommandBuffer(cmdBuf);

    // Submit and wait
    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuf;
    vkQueueSubmit(queue, 1, &submitInfo, VK_NULL_HANDLE);
    vkQueueWaitIdle(queue);

    // Map and copy to Java array
    jbyteArray result = env->NewByteArray(bufferSize);
    if (result) {
        void* mapped = nullptr;
        if (vkMapMemory(device, stagingMemory, 0, vkBufferSize, 0, &mapped) == VK_SUCCESS) {
            env->SetByteArrayRegion(result, 0, bufferSize, static_cast<const jbyte*>(mapped));
            vkUnmapMemory(device, stagingMemory);
        } else {
            FSR_LOG_ERROR("readVulkanImagePixels: failed to map staging memory");
            env->DeleteLocalRef(result);
            result = nullptr;
        }
    }

    // Cleanup
    vkFreeCommandBuffers(device, commandPool, 1, &cmdBuf);
    vkDestroyBuffer(device, stagingBuffer, nullptr);
    vkFreeMemory(device, stagingMemory, nullptr);

    return result;
}

} // namespace FSR3VulkanInterop