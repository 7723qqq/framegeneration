#ifdef _WIN32
#define VK_USE_PLATFORM_WIN32_KHR 1
#endif

#include "fsr3_resource_manager.h"
#include "fsr3_globals.h"
#include "fsr3_error_handling.h"
#include "fsr3_state_manager.h"
#include "vulkan_error_check.h"
#include "gl_error_check.h"
#include "gl_sync_gate.h"
#include "gl_ext_types.h"
#include "gl_constants.h"
#include "fsr3_contracts.h"
#include "ffx_opengl_backend.h"
#include <cstring>
#include <stdexcept>
#include <iostream>
#include <string>

#ifndef GLuint64
typedef unsigned __int64 GLuint64;
#endif

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif


FSR3ResourceManager& FSR3ResourceManager::getInstance() {
    static FSR3ResourceManager instance;
    return instance;
}

static uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (!deviceManager.getPhysicalDevice()) {
        std::cerr << "[FSR3ResourceManager] Physical device not initialized" << std::endl;
        return UINT32_MAX;
    }

    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(deviceManager.getPhysicalDevice(), &memProperties);

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((typeFilter & (1 << i)) && 
            (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }

    std::cerr << "[FSR3ResourceManager] Failed to find suitable memory type! typeFilter=0x" 
              << std::hex << typeFilter << ", properties=0x" << properties << std::dec << std::endl;
    return UINT32_MAX;
}

static size_t formatToBytesPerPixel(VkFormat format) {
    switch (format) {
        case VK_FORMAT_R8_UNORM:
        case VK_FORMAT_R8_UINT:
            return 1;
        case VK_FORMAT_R16_UNORM:
        case VK_FORMAT_R16_SNORM:
        case VK_FORMAT_R16_SFLOAT:
        case VK_FORMAT_R16_UINT:
        case VK_FORMAT_R8G8_UNORM:
        case VK_FORMAT_R8G8_UINT:
            return 2;
        case VK_FORMAT_R16G16_SFLOAT:
        case VK_FORMAT_R16G16_UINT:
        case VK_FORMAT_R16G16_SINT:
        case VK_FORMAT_D24_UNORM_S8_UINT:
        case VK_FORMAT_D32_SFLOAT:
        case VK_FORMAT_R32_SFLOAT:
        case VK_FORMAT_R32_UINT:
        case VK_FORMAT_B10G11R11_UFLOAT_PACK32:
        case VK_FORMAT_A2B10G10R10_UNORM_PACK32:
        case VK_FORMAT_R8G8B8A8_UNORM:
        case VK_FORMAT_R8G8B8A8_SRGB:
        case VK_FORMAT_R8G8B8A8_SNORM:
        case VK_FORMAT_B8G8R8A8_UNORM:
        case VK_FORMAT_B8G8R8A8_SRGB:
            return 4;
        case VK_FORMAT_R16G16B16A16_SFLOAT:
        case VK_FORMAT_R32G32_SFLOAT:
            return 8;
        case VK_FORMAT_R32G32B32A32_SFLOAT:
            return 16;
        default:
            std::cerr << "[FSR3ResourceManager] formatToBytesPerPixel: unknown format=" << format << ", defaulting to 4" << std::endl;
            return 4;
    }
}

VulkanImage FSR3ResourceManager::createImage(VkFormat format, uint32_t width, uint32_t height, uint32_t) {
    FSR3_EXPECTS(width > 0 && height > 0);
    std::lock_guard<std::mutex> lock(resourceMutex);

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();

    VulkanImage image = {};
    image.format = format;
    image.width = width;
    image.height = height;
    image.image = VK_NULL_HANDLE;
    image.memory = VK_NULL_HANDLE;
    image.view = VK_NULL_HANDLE;

    if (!deviceManager.getDevice()) {
        std::cerr << "[FSR3ResourceManager] ERROR: Vulkan device not initialized" << std::endl;
        return image;
    }

    if (!deviceManager.getPhysicalDevice()) {
        std::cerr << "[FSR3ResourceManager] ERROR: Vulkan physical device not initialized" << std::endl;
        return image;
    }

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.format = format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT | 
                      VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkResult result = vkCreateImage(deviceManager.getDevice(), &imageInfo, nullptr, &image.image);
    if (result != VK_SUCCESS) {
        std::cerr << "[FSR3ResourceManager] ERROR: vkCreateImage failed, VkResult=" << result << std::endl;
        return image;
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(deviceManager.getDevice(), image.image, &memRequirements);

    uint32_t memoryTypeIndex = findMemoryType(memRequirements.memoryTypeBits, 
                                               VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    if (memoryTypeIndex == UINT32_MAX) {
        std::cerr << "[FSR3ResourceManager] ERROR: No suitable memory type found!" << std::endl;
        vkDestroyImage(deviceManager.getDevice(), image.image, nullptr);
        image.image = VK_NULL_HANDLE;
        return image;
    }

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    result = vkAllocateMemory(deviceManager.getDevice(), &allocInfo, nullptr, &image.memory);
    if (result != VK_SUCCESS) {
        std::cerr << "[FSR3ResourceManager] ERROR: vkAllocateMemory failed, VkResult=" << result 
                  << ", size=" << memRequirements.size << std::endl;
        vkDestroyImage(deviceManager.getDevice(), image.image, nullptr);
        image.image = VK_NULL_HANDLE;
        return image;
    }

    result = vkBindImageMemory(deviceManager.getDevice(), image.image, image.memory, 0);
    if (result != VK_SUCCESS) {
        std::cerr << "[FSR3ResourceManager] ERROR: vkBindImageMemory failed, VkResult=" << result << std::endl;
        vkFreeMemory(deviceManager.getDevice(), image.memory, nullptr);
        vkDestroyImage(deviceManager.getDevice(), image.image, nullptr);
        image.memory = VK_NULL_HANDLE;
        image.image = VK_NULL_HANDLE;
        return image;
    }

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = image.image;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    result = vkCreateImageView(deviceManager.getDevice(), &viewInfo, nullptr, &image.view);
    if (result != VK_SUCCESS) {
        std::cerr << "[FSR3ResourceManager] ERROR: vkCreateImageView failed, VkResult=" << result << std::endl;
        vkFreeMemory(deviceManager.getDevice(), image.memory, nullptr);
        vkDestroyImage(deviceManager.getDevice(), image.image, nullptr);
        image.memory = VK_NULL_HANDLE;
        image.image = VK_NULL_HANDLE;
        image.view = VK_NULL_HANDLE;
        return image;
    }

    std::cout << "[FSR3ResourceManager] Image created successfully: " << width << "x" << height 
              << ", format=" << format << ", memory=" << memRequirements.size << " bytes" << std::endl;

    return image;
}

void FSR3ResourceManager::destroyImage(VulkanImage& image) {
    FSR3_EXPECTS(image.image != VK_NULL_HANDLE || image.view != VK_NULL_HANDLE || image.memory != VK_NULL_HANDLE);
    std::lock_guard<std::mutex> lock(resourceMutex);

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    VkDevice device = deviceManager.getDevice();

    if (image.view != VK_NULL_HANDLE && device) {
        vkDestroyImageView(device, image.view, nullptr);
        image.view = VK_NULL_HANDLE;
    }
    if (image.image != VK_NULL_HANDLE && device) {
        vkDestroyImage(device, image.image, nullptr);
        image.image = VK_NULL_HANDLE;
    }
    if (image.memory != VK_NULL_HANDLE && device) {
        vkFreeMemory(device, image.memory, nullptr);
        image.memory = VK_NULL_HANDLE;
    }
}

void FSR3ResourceManager::uploadData(VulkanImage& image, const void* data, size_t size) {
    FSR3_EXPECTS_NOT_NULL(data);
    FSR3_EXPECTS(size > 0);
    FSR3_EXPECTS(image.image != VK_NULL_HANDLE);

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    VkDevice device = deviceManager.getDevice();

    if (!device || image.image == VK_NULL_HANDLE || !data || size == 0) {
        std::cerr << "[FSR3ResourceManager] uploadData: Invalid parameters" << std::endl;
        return;
    }

    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkBuffer stagingBuffer;
    VkResult result = vkCreateBuffer(device, &bufferInfo, nullptr, &stagingBuffer);
    if (result != VK_SUCCESS) {
        std::cerr << "[FSR3ResourceManager] vkCreateBuffer failed: " << result << std::endl;
        return;
    }

    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(device, stagingBuffer, &memRequirements);

    uint32_t memoryTypeIndex = findMemoryType(memRequirements.memoryTypeBits, 
                                               VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | 
                                               VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

    if (memoryTypeIndex == UINT32_MAX) {
        std::cerr << "[FSR3ResourceManager] ERROR: No suitable memory type found for staging buffer!" << std::endl;
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return;
    }

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    VkDeviceMemory stagingMemory = VK_NULL_HANDLE;
    result = vkAllocateMemory(device, &allocInfo, nullptr, &stagingMemory);
    if (result != VK_SUCCESS) {
        std::cerr << "[FSR3ResourceManager] vkAllocateMemory failed: " << result << std::endl;
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return;
    }
    
    result = vkBindBufferMemory(device, stagingBuffer, stagingMemory, 0);
    if (result != VK_SUCCESS) {
        std::cerr << "[FSR3ResourceManager] vkBindBufferMemory failed: " << result << std::endl;
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return;
    }

    void* mappedData = nullptr;
    result = vkMapMemory(device, stagingMemory, 0, size, 0, &mappedData);
    if (result != VK_SUCCESS || !mappedData) {
        std::cerr << "[FSR3ResourceManager] vkMapMemory failed: " << result << std::endl;
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return;
    }

    memcpy(mappedData, data, size);
    vkUnmapMemory(device, stagingMemory);

    executeOneTimeCommands([&](VkCommandBuffer cmdBuffer) {
        VkImageMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image.image;
        barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = 1;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount = 1;
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;

        vkCmdPipelineBarrier(cmdBuffer,
                            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
                            VK_PIPELINE_STAGE_TRANSFER_BIT,
                            0, 0, nullptr, 0, nullptr, 1, &barrier);

        VkBufferImageCopy region = {};
        region.bufferOffset = 0;
        region.bufferRowLength = 0;
        region.bufferImageHeight = 0;
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.mipLevel = 0;
        region.imageSubresource.baseArrayLayer = 0;
        region.imageSubresource.layerCount = 1;
        region.imageOffset = {0, 0, 0};
        region.imageExtent = {image.width, image.height, 1};

        vkCmdCopyBufferToImage(cmdBuffer, stagingBuffer, image.image,
                              VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

        vkCmdPipelineBarrier(cmdBuffer,
                            VK_PIPELINE_STAGE_TRANSFER_BIT,
                            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                            0, 0, nullptr, 0, nullptr, 1, &barrier);
    });

    vkFreeMemory(device, stagingMemory, nullptr);
    vkDestroyBuffer(device, stagingBuffer, nullptr);

    std::cout << "[FSR3ResourceManager] Successfully uploaded " << size << " bytes to image" << std::endl;
}

std::vector<uint8_t> FSR3ResourceManager::readImage(VulkanImage& image) {
    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    VkDevice device = deviceManager.getDevice();

    if (!device || image.image == VK_NULL_HANDLE || image.memory == VK_NULL_HANDLE) {
        std::cerr << "[FSR3ResourceManager] readImage: Invalid image or device" << std::endl;
        return std::vector<uint8_t>();
    }

    size_t bytesPerPixel = formatToBytesPerPixel(image.format);
    size_t widthSize = static_cast<size_t>(image.width);
    size_t heightSize = static_cast<size_t>(image.height);
    if (widthSize > 0 && heightSize > SIZE_MAX / widthSize) {
        std::cerr << "[FSR3ResourceManager] readImage: width*height overflow" << std::endl;
        return std::vector<uint8_t>();
    }
    size_t pixelCount = widthSize * heightSize;
    if (pixelCount > 0 && bytesPerPixel > SIZE_MAX / pixelCount) {
        std::cerr << "[FSR3ResourceManager] readImage: pixelCount*bytesPerPixel overflow" << std::endl;
        return std::vector<uint8_t>();
    }
    size_t imageSize = pixelCount * bytesPerPixel;
    std::vector<uint8_t> data(imageSize);

    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = imageSize;
    bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkBuffer stagingBuffer;
    VkResult result = vkCreateBuffer(device, &bufferInfo, nullptr, &stagingBuffer);
    if (result != VK_SUCCESS) {
        std::cerr << "[FSR3ResourceManager] vkCreateBuffer failed: " << result << std::endl;
        return std::vector<uint8_t>();
    }

    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(device, stagingBuffer, &memRequirements);

    uint32_t memoryTypeIndex = findMemoryType(memRequirements.memoryTypeBits,
                                               VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT |
                                               VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

    if (memoryTypeIndex == UINT32_MAX) {
        std::cerr << "[FSR3ResourceManager] ERROR: No suitable memory type found for image staging!" << std::endl;
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return std::vector<uint8_t>();
    }

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    VkDeviceMemory stagingMemory = VK_NULL_HANDLE;
    result = vkAllocateMemory(device, &allocInfo, nullptr, &stagingMemory);
    if (result != VK_SUCCESS) {
        std::cerr << "[FSR3ResourceManager] vkAllocateMemory failed: " << result << std::endl;
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return std::vector<uint8_t>();
    }

    result = vkBindBufferMemory(device, stagingBuffer, stagingMemory, 0);
    if (result != VK_SUCCESS) {
        std::cerr << "[FSR3ResourceManager] vkBindBufferMemory failed: " << result << std::endl;
        vkFreeMemory(device, stagingMemory, nullptr);
        vkDestroyBuffer(device, stagingBuffer, nullptr);
        return std::vector<uint8_t>();
    }

    executeOneTimeCommands([&](VkCommandBuffer cmdBuffer) {
        VkImageMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.oldLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image.image;
        barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = 1;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount = 1;
        barrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;

        vkCmdPipelineBarrier(cmdBuffer,
                            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                            VK_PIPELINE_STAGE_TRANSFER_BIT,
                            0, 0, nullptr, 0, nullptr, 1, &barrier);

        VkBufferImageCopy region = {};
        region.bufferOffset = 0;
        region.bufferRowLength = 0;
        region.bufferImageHeight = 0;
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.mipLevel = 0;
        region.imageSubresource.baseArrayLayer = 0;
        region.imageSubresource.layerCount = 1;
        region.imageOffset = {0, 0, 0};
        region.imageExtent = {image.width, image.height, 1};

        vkCmdCopyImageToBuffer(cmdBuffer, image.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                               stagingBuffer, 1, &region);

        barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

        vkCmdPipelineBarrier(cmdBuffer,
                            VK_PIPELINE_STAGE_TRANSFER_BIT,
                            VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                            0, 0, nullptr, 0, nullptr, 1, &barrier);
    });

    void* mappedData = nullptr;
    result = vkMapMemory(device, stagingMemory, 0, imageSize, 0, &mappedData);
    if (result == VK_SUCCESS && mappedData) {
        memcpy(data.data(), mappedData, imageSize);
        vkUnmapMemory(device, stagingMemory);
    } else {
        std::cerr << "[FSR3ResourceManager] vkMapMemory failed: " << result << std::endl;
    }

    vkFreeMemory(device, stagingMemory, nullptr);
    vkDestroyBuffer(device, stagingBuffer, nullptr);

    return data;
}

void FSR3ResourceManager::executeOneTimeCommands(std::function<void(VkCommandBuffer)> func) {
    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    VkDevice device = deviceManager.getDevice();
    VkQueue queue = deviceManager.getQueue();
    VkCommandPool commandPool = deviceManager.getCommandPool();

    if (!device || !commandPool || !queue) {
        std::cerr << "[FSR3ResourceManager] executeOneTimeCommands: Invalid Vulkan context" << std::endl;
        return;
    }

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer;
    VkResult result = vkAllocateCommandBuffers(device, &allocInfo, &commandBuffer);
    if (result != VK_SUCCESS) {
        std::cerr << "[FSR3ResourceManager] vkAllocateCommandBuffers failed: " << result << std::endl;
        return;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    result = vkBeginCommandBuffer(commandBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        std::cerr << "[FSR3ResourceManager] vkBeginCommandBuffer failed: " << result << std::endl;
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
        return;
    }

    func(commandBuffer);

    result = vkEndCommandBuffer(commandBuffer);
    if (result != VK_SUCCESS) {
        std::cerr << "[FSR3ResourceManager] vkEndCommandBuffer failed: " << result << std::endl;
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
        return;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;

    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    vkCreateFence(device, &fenceInfo, nullptr, &fence);
    result = vkQueueSubmit(queue, 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        std::cerr << "[FSR3ResourceManager] vkQueueSubmit failed: " << result << std::endl;
        vkDestroyFence(device, fence, nullptr);
        vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
        return;
    }
    vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
    vkDestroyFence(device, fence, nullptr);

    vkFreeCommandBuffers(device, commandPool, 1, &commandBuffer);
}

void FSR3ResourceManager::initialize(const VulkanContext& context) {
    std::lock_guard<std::mutex> lock(resourceMutex);

    if (initialized) {
        std::cout << "[FSR3ResourceManager] Already initialized" << std::endl;
        return;
    }

    std::cout << "[FSR3ResourceManager] Initializing resource manager..." << std::endl;

    vkContext = context;

    if (!vkContext.isValid()) {
        std::cerr << "[FSR3ResourceManager] ERROR: Invalid Vulkan context" << std::endl;
        return;
    }

    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = vkContext.graphicsQueueFamily;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;

    VkResult result = vkCreateCommandPool(vkContext.device, &poolInfo, nullptr, &commandPool);
    if (result != VK_SUCCESS) {
        std::cerr << "[FSR3ResourceManager] ERROR: Failed to create command pool: " << result << std::endl;
        return;
    }

    glExtensionsInitialized = false;
    glMemoryObjectSupported = false;
    glSemaphoreSupported = false;

    initialized = true;

    std::cout << "[FSR3ResourceManager] Resource manager initialized successfully" << std::endl;
    std::cout << "[FSR3ResourceManager] Device: " << vkContext.device << std::endl;
    std::cout << "[FSR3ResourceManager] Queue: " << vkContext.graphicsQueue << std::endl;
    std::cout << "[FSR3ResourceManager] Command pool: " << commandPool << std::endl;
}

void FSR3ResourceManager::shutdown() {
    std::lock_guard<std::mutex> lock(resourceMutex);

    if (!initialized) {
        std::cout << "[FSR3ResourceManager] Not initialized, nothing to shutdown" << std::endl;
        return;
    }

    std::cout << "[FSR3ResourceManager] Shutting down resource manager..." << std::endl;

    for (auto& memObj : sharedMemoryObjects) {
        if (memObj) {
            destroySharedMemoryObject(std::move(memObj));
        }
    }
    sharedMemoryObjects.clear();

    for (auto& img : images) {
        if (img) destroyImage(*img);
    }
    images.clear();
    imageMap.clear();

    if (commandPool != VK_NULL_HANDLE && vkContext.device != VK_NULL_HANDLE) {
        vkDestroyCommandPool(vkContext.device, commandPool, nullptr);
        commandPool = VK_NULL_HANDLE;
        std::cout << "[FSR3ResourceManager] Command pool destroyed" << std::endl;
    }

    vkContext = VulkanContext();

    glExtensionsInitialized = false;
    glMemoryObjectSupported = false;
    glSemaphoreSupported = false;

    vkGetMemoryWin32HandleKHR = nullptr;
    vkImportSemaphoreWin32HandleKHR = nullptr;
    vkGetSemaphoreWin32HandleKHR = nullptr;

    initialized = false;

    std::cout << "[FSR3ResourceManager] Resource manager shutdown complete" << std::endl;
}

bool FSR3ResourceManager::checkGLExtensionsSupport() {
    return glMemoryObjectSupported && glSemaphoreSupported;
}

bool FSR3ResourceManager::initializeGLExtensions() {
    std::lock_guard<std::mutex> lock(resourceMutex);

    if (glExtensionsInitialized) {
        return glMemoryObjectSupported;
    }

    std::cout << "[FSR3ResourceManager] Initializing OpenGL extensions..." << std::endl;

#ifdef _WIN32
    FSR3OpenGL::GLExtensions::Initialize();

    glMemoryObjectSupported = FSR3OpenGL::GLExtensions::memoryObjectSupported;
    glSemaphoreSupported = FSR3OpenGL::GLExtensions::semaphoreSupported;

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (deviceManager.getDevice()) {
        vkGetMemoryWin32HandleKHR = (PFN_vkGetMemoryWin32HandleKHR)
            vkGetDeviceProcAddr(deviceManager.getDevice(), "vkGetMemoryWin32HandleKHR");
        vkGetSemaphoreWin32HandleKHR = (PFN_vkGetSemaphoreWin32HandleKHR)
            vkGetDeviceProcAddr(deviceManager.getDevice(), "vkGetSemaphoreWin32HandleKHR");
    }

    glExtensionsInitialized = true;

    std::cout << "[FSR3ResourceManager] GL memory object support: " 
              << (glMemoryObjectSupported ? "YES" : "NO") << std::endl;
    std::cout << "[FSR3ResourceManager] GL semaphore support: " 
              << (glSemaphoreSupported ? "YES" : "NO") << std::endl;
    std::cout << "[FSR3ResourceManager] VK Win32 handle support: " 
              << (vkGetMemoryWin32HandleKHR ? "YES" : "NO") << std::endl;
#else
    std::cerr << "[FSR3ResourceManager] GL-Vulkan interop only supported on Windows" << std::endl;
    glMemoryObjectSupported = false;
    glSemaphoreSupported = false;
#endif

    return glMemoryObjectSupported;
}

std::vector<uint8_t> FSR3ResourceManager::readGLTexture(GLuint glTexture, int width, int height, int channels) {
    (void)channels;
    if (glTexture == 0) {
        std::cerr << "[FSR3ResourceManager] readGLTexture: Invalid GL texture" << std::endl;
        return std::vector<uint8_t>();
    }

    std::cout << "[FSR3ResourceManager] readGLTexture: GL=" << glTexture << std::endl;

    GLenum internalFormat, format, type;
    int actualWidth, actualHeight;
    queryGLTextureFormat(glTexture, internalFormat, format, type, actualWidth, actualHeight);

    if (width <= 0 || height <= 0) {
        width = actualWidth;
        height = actualHeight;
    }

    if (width <= 0 || height <= 0) {
        std::cerr << "[FSR3ResourceManager] readGLTexture: Invalid dimensions: " 
                  << width << "x" << height << std::endl;
        return std::vector<uint8_t>();
    }

    size_t bytesPerPixel = 4;
    if (format == GL_RED) bytesPerPixel = 1;
    else if (format == GL_RG) bytesPerPixel = 2;
    else if (format == GL_RGB) bytesPerPixel = 3;
    else if (format == GL_RGBA) bytesPerPixel = 4;

    if (type == GL_HALF_FLOAT || type == 0x8D61) bytesPerPixel *= 2;
    else if (type == GL_FLOAT) bytesPerPixel *= 4;

    size_t dataSize = width * height * bytesPerPixel;
    std::vector<uint8_t> data(dataSize);

    std::cout << "[FSR3ResourceManager] Reading texture: size=" << width << "x" << height 
              << ", format=0x" << std::hex << format << ", type=0x" << type << std::dec
              << ", bytes=" << dataSize << std::endl;

    glBindTexture(GL_TEXTURE_2D, glTexture);

    GLenum glError = glGetError();
    if (glError != GL_NO_ERROR) {
        std::cerr << "[FSR3ResourceManager] glBindTexture failed: 0x" 
                  << std::hex << glError << std::dec << std::endl;
        return std::vector<uint8_t>();
    }

    glGetTexImage(GL_TEXTURE_2D, 0, format, type, data.data());

    glError = glGetError();
    if (glError != GL_NO_ERROR) {
        std::cerr << "[FSR3ResourceManager] glGetTexImage failed: 0x" 
                  << std::hex << glError << std::dec << std::endl;
        glBindTexture(GL_TEXTURE_2D, 0);
        return std::vector<uint8_t>();
    }

    glBindTexture(GL_TEXTURE_2D, 0);

    std::cout << "[FSR3ResourceManager] Successfully read " << dataSize << " bytes from GL texture" << std::endl;
    return data;
}

void FSR3ResourceManager::queryGLTextureFormat(GLuint glTexture, GLenum& internalFormat, GLenum& format, GLenum& type, int& width, int& height) {
    if (glTexture == 0) {
        std::cerr << "[FSR3ResourceManager] queryGLTextureFormat: Invalid GL texture" << std::endl;
        internalFormat = 0;
        format = 0;
        type = 0;
        width = 0;
        height = 0;
        return;
    }

    std::cout << "[FSR3ResourceManager] queryGLTextureFormat: GL=" << glTexture << std::endl;

    glBindTexture(GL_TEXTURE_2D, glTexture);

    GLenum glError = glGetError();
    if (glError != GL_NO_ERROR) {
        std::cerr << "[FSR3ResourceManager] glBindTexture failed: 0x" 
                  << std::hex << glError << std::dec << std::endl;
        internalFormat = GL_RGBA8;
        format = GL_RGBA;
        type = GL_UNSIGNED_BYTE;
        width = 0;
        height = 0;
        return;
    }

GLint glWidth = 0, glHeight = 0, glInternalFormat = 0;

glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &glWidth);
glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &glHeight);
glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_INTERNAL_FORMAT, &glInternalFormat);

glError = glGetError();
if (glError != GL_NO_ERROR) {
    std::cerr << "[FSR3ResourceManager] glGetTexLevelParameteriv failed: 0x" 
              << std::hex << glError << std::dec << std::endl;
    glBindTexture(GL_TEXTURE_2D, 0);
    internalFormat = GL_RGBA8;
    format = GL_RGBA;
    type = GL_UNSIGNED_BYTE;
        width = 0;
        height = 0;
        return;
    }

    width = glWidth;
    height = glHeight;
    internalFormat = glInternalFormat;

    switch (glInternalFormat) {
        case GL_RGBA8: 
        case GL_SRGB8_ALPHA8: 
            format = GL_RGBA;
            type = GL_UNSIGNED_BYTE;
            break;
        case GL_RGBA16F: 
            format = GL_RGBA;
            type = GL_HALF_FLOAT;
            break;
        case GL_RGBA32F: 
            format = GL_RGBA;
            type = GL_FLOAT;
            break;
        case GL_RG16F: 
            format = GL_RG;
            type = GL_HALF_FLOAT;
            break;
        case GL_R8: 
            format = GL_RED;
            type = GL_UNSIGNED_BYTE;
            break;
        case GL_DEPTH_COMPONENT24: 
            format = GL_DEPTH_COMPONENT;
            type = GL_UNSIGNED_BYTE;
            break;
        default:
            format = GL_RGBA;
            type = GL_UNSIGNED_BYTE;
            break;
    }

    glBindTexture(GL_TEXTURE_2D, 0);

    std::cout << "[FSR3ResourceManager] Texture format: internal=0x" << std::hex << internalFormat 
              << ", format=0x" << format << ", type=0x" << type << std::dec
              << ", size=" << width << "x" << height << std::endl;
}

VulkanImage FSR3ResourceManager::transferGLTextureToVulkan(GLuint glTexture, int width, int height, int channels, VkFormat format) {
    VulkanImage vkImage = {};

    if (glTexture == 0) {
        std::cerr << "[FSR3ResourceManager] transferGLTextureToVulkan: Invalid GL texture" << std::endl;
        return vkImage;
    }

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (!deviceManager.getDevice()) {
        std::cerr << "[FSR3ResourceManager] transferGLTextureToVulkan: Vulkan device not initialized" << std::endl;
        return vkImage;
    }

    std::cout << "[FSR3ResourceManager] transferGLTextureToVulkan: GL=" << glTexture 
              << ", size=" << width << "x" << height << ", channels=" << channels << std::endl;

    std::vector<uint8_t> textureData = readGLTexture(glTexture, width, height, channels);
    if (textureData.empty()) {
        std::cerr << "[FSR3ResourceManager] Failed to read GL texture data" << std::endl;
        return vkImage;
    }

    vkImage = createImage(format, width, height, 1);
    if (vkImage.image == VK_NULL_HANDLE) {
        std::cerr << "[FSR3ResourceManager] Failed to create Vulkan image" << std::endl;
        return vkImage;
    }

    uploadData(vkImage, textureData.data(), textureData.size());

    std::cout << "[FSR3ResourceManager] Successfully transferred GL texture to Vulkan: VkImage=" 
              << vkImage.image << std::endl;

    return vkImage;
}

VulkanImage FSR3ResourceManager::transferGLTextureToVulkanShared(GLuint glTexture, int width, int height, VkFormat format) {
    VulkanImage vkImage = {};

    if (glTexture == 0) {
        std::cerr << "[FSR3ResourceManager] transferGLTextureToVulkanShared: Invalid GL texture" << std::endl;
        return vkImage;
    }

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (!deviceManager.getDevice()) {
        std::cerr << "[FSR3ResourceManager] transferGLTextureToVulkanShared: Vulkan device not initialized" << std::endl;
        return vkImage;
    }

    std::cout << "[FSR3ResourceManager] transferGLTextureToVulkanShared: GL=" << glTexture
              << ", size=" << width << "x" << height << std::endl;

    if (!initializeGLExtensions() || !glMemoryObjectSupported) {
        std::cout << "[FSR3ResourceManager] GL extensions not supported, falling back to copy mode" << std::endl;
        return transferGLTextureToVulkan(glTexture, width, height, 4, format);
    }

    if (!vkGetMemoryWin32HandleKHR) {
        std::cerr << "[FSR3ResourceManager] vkGetMemoryWin32HandleKHR not available" << std::endl;
        return transferGLTextureToVulkan(glTexture, width, height, 4, format);
    }

    GLuint glMemoryObject = 0;
    PFNGLGETTEXTUREPARAMETERUI64VAMDPROC glGetTextureParameterui64vAMD = (PFNGLGETTEXTUREPARAMETERUI64VAMDPROC)
        wglGetProcAddress("glGetTextureParameterui64vAMD");
    if (glGetTextureParameterui64vAMD) {
        GLuint64 memObj = 0;
        glGetTextureParameterui64vAMD(glTexture, GL_MEMORY_OBJECT_AMD, &memObj);
        glMemoryObject = static_cast<GLuint>(memObj);
    }
    GLenum glError = glGetError();
    if (glError != GL_NO_ERROR || glMemoryObject == 0) {
        std::cerr << "[FSR3ResourceManager] GL texture does not have memory object: 0x"
                  << std::hex << glError << std::dec << std::endl;
        return transferGLTextureToVulkan(glTexture, width, height, 4, format);
    }

    PFNGLGETMEMORYPARAMETERIVEXTPROC glGetMemoryParameterivEXT = (PFNGLGETMEMORYPARAMETERIVEXTPROC)
        wglGetProcAddress("glGetMemoryParameterivEXT");
    if (!glGetMemoryParameterivEXT) {
        std::cerr << "[FSR3ResourceManager] glGetMemoryParameterivEXT not available" << std::endl;
        return transferGLTextureToVulkan(glTexture, width, height, 4, format);
    }

    GLint glMemorySize = 0;
    glGetMemoryParameterivEXT(glMemoryObject, GL_MEMORY_OBJECT_SIZE_EXT, &glMemorySize);
    if (glMemorySize <= 0) {
        std::cerr << "[FSR3ResourceManager] Failed to get GL memory object size" << std::endl;
        return transferGLTextureToVulkan(glTexture, width, height, 4, format);
    }

    HANDLE win32Handle = nullptr;
    PFNGLGETMEMORYWIN32HANDLEEXTPROC glGetMemoryWin32HandleEXT = (PFNGLGETMEMORYWIN32HANDLEEXTPROC)
        wglGetProcAddress("glGetMemoryWin32HandleEXT");
    if (!glGetMemoryWin32HandleEXT) {
        std::cerr << "[FSR3ResourceManager] glGetMemoryWin32HandleEXT not available" << std::endl;
        return transferGLTextureToVulkan(glTexture, width, height, 4, format);
    }

    win32Handle = glGetMemoryWin32HandleEXT(glMemoryObject, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT);
    if (!win32Handle) {
        std::cerr << "[FSR3ResourceManager] Failed to get Win32 handle from GL memory object" << std::endl;
        return transferGLTextureToVulkan(glTexture, width, height, 4, format);
    }

    VkExternalMemoryImageCreateInfo externalInfo = {};
    externalInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    externalInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = static_cast<uint32_t>(width);
    imageInfo.extent.height = static_cast<uint32_t>(height);
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
                      VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.pNext = &externalInfo;

    VkResult result = vkCreateImage(deviceManager.getDevice(), &imageInfo, nullptr, &vkImage.image);
    if (result != VK_SUCCESS) {
        std::cerr << "[FSR3ResourceManager] vkCreateImage failed: " << result << std::endl;
        CloseHandle(win32Handle);
        return transferGLTextureToVulkan(glTexture, width, height, 4, format);
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(deviceManager.getDevice(), vkImage.image, &memRequirements);

    VkImportMemoryWin32HandleInfoKHR importInfo = {};
    importInfo.sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR;
    importInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    importInfo.handle = win32Handle;

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.pNext = &importInfo;

    result = vkAllocateMemory(deviceManager.getDevice(), &allocInfo, nullptr, &vkImage.memory);
    if (result != VK_SUCCESS) {
        std::cerr << "[FSR3ResourceManager] vkAllocateMemory failed: " << result << std::endl;
        vkDestroyImage(deviceManager.getDevice(), vkImage.image, nullptr);
        vkImage.image = VK_NULL_HANDLE;
        CloseHandle(win32Handle);
        return transferGLTextureToVulkan(glTexture, width, height, 4, format);
    }

    result = vkBindImageMemory(deviceManager.getDevice(), vkImage.image, vkImage.memory, 0);
    if (result != VK_SUCCESS) {
        std::cerr << "[FSR3ResourceManager] vkBindImageMemory failed: " << result << std::endl;
        vkFreeMemory(deviceManager.getDevice(), vkImage.memory, nullptr);
        vkDestroyImage(deviceManager.getDevice(), vkImage.image, nullptr);
        vkImage.image = VK_NULL_HANDLE;
        vkImage.memory = VK_NULL_HANDLE;
        CloseHandle(win32Handle);
        return transferGLTextureToVulkan(glTexture, width, height, 4, format);
    }

    vkImage.width = width;
    vkImage.height = height;
    vkImage.format = format;

    CloseHandle(win32Handle);

    std::cout << "[FSR3ResourceManager] Successfully shared GL texture with Vulkan using zero-copy: VkImage="
              << vkImage.image << std::endl;

    return vkImage;
}

void FSR3ResourceManager::transferVulkanToGLTexture(const VulkanImage& vkImage, GLuint glTexture) {
    if (vkImage.image == VK_NULL_HANDLE) {
        std::cerr << "[FSR3ResourceManager] transferVulkanToGLTexture: Invalid Vulkan image" << std::endl;
        return;
    }

    if (glTexture == 0) {
        std::cerr << "[FSR3ResourceManager] transferVulkanToGLTexture: Invalid GL texture" << std::endl;
        return;
    }

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (!deviceManager.getDevice()) {
        std::cerr << "[FSR3ResourceManager] transferVulkanToGLTexture: Vulkan device not initialized" << std::endl;
        return;
    }

    std::cout << "[FSR3ResourceManager] transferVulkanToGLTexture: VkImage=" << vkImage.image 
              << " -> GL=" << glTexture << std::endl;

    // VulkanImage's copy ctor is explicitly deleted (see fsr3_resource_manager.h);
    // use const_cast to drop const since readImage() logically needs a non-const ref
    // but in practice only reads the image data.
    VulkanImage& mutableImage = const_cast<VulkanImage&>(vkImage);
    std::vector<uint8_t> imageData = readImage(mutableImage);

    if (imageData.empty()) {
        std::cerr << "[FSR3ResourceManager] Failed to read Vulkan image data" << std::endl;
        return;
    }

    std::cout << "[FSR3ResourceManager] Read " << imageData.size() << " bytes from Vulkan image" << std::endl;

    GLenum glFormat = GL_RGBA;
    GLenum glType = GL_UNSIGNED_BYTE;
    vkFormatToGLFormat(vkImage.format, glFormat, glType);

    glBindTexture(GL_TEXTURE_2D, glTexture);

    GLenum glError = glGetError();
    if (glError != GL_NO_ERROR) {
        std::cerr << "[FSR3ResourceManager] glBindTexture failed: 0x" 
                  << std::hex << glError << std::dec << std::endl;
        return;
    }

    glTexImage2D(GL_TEXTURE_2D, 0, glFormat, vkImage.width, vkImage.height, 
                 0, glFormat, glType, imageData.data());

    glError = glGetError();
    if (glError != GL_NO_ERROR) {
        std::cerr << "[FSR3ResourceManager] glTexImage2D failed: 0x" 
                  << std::hex << glError << std::dec << std::endl;
        glBindTexture(GL_TEXTURE_2D, 0);
        return;
    }

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glBindTexture(GL_TEXTURE_2D, 0);

    std::cout << "[FSR3ResourceManager] Successfully transferred Vulkan image to GL texture using data copy" << std::endl;
}

void FSR3ResourceManager::transferVulkanToGLTextureShared(const VulkanImage& vkImage, GLuint glTexture) {
    if (vkImage.image == VK_NULL_HANDLE) {
        std::cerr << "[FSR3ResourceManager] transferVulkanToGLTextureShared: Invalid Vulkan image" << std::endl;
        return;
    }

    if (glTexture == 0) {
        std::cerr << "[FSR3ResourceManager] transferVulkanToGLTextureShared: Invalid GL texture" << std::endl;
        return;
    }

    std::cout << "[FSR3ResourceManager] transferVulkanToGLTextureShared: VkImage=" << vkImage.image 
              << " -> GL=" << glTexture << std::endl;

    if (!initializeGLExtensions() || !glMemoryObjectSupported) {
        std::cout << "[FSR3ResourceManager] GL extensions not supported, falling back to copy mode" << std::endl;
        transferVulkanToGLTexture(vkImage, glTexture);
        return;
    }

    if (!vkGetMemoryWin32HandleKHR) {
        std::cerr << "[FSR3ResourceManager] vkGetMemoryWin32HandleKHR not available" << std::endl;
        transferVulkanToGLTexture(vkImage, glTexture);
        return;
    }

    VkMemoryGetWin32HandleInfoKHR handleInfo = {};
    handleInfo.sType = VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR;
    handleInfo.memory = vkImage.memory;
    handleInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    HANDLE win32Handle = nullptr;
    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    VkResult result = vkGetMemoryWin32HandleKHR(deviceManager.getDevice(), &handleInfo, &win32Handle);
    if (result != VK_SUCCESS || !win32Handle) {
        std::cerr << "[FSR3ResourceManager] Failed to get Win32 handle: " << result << std::endl;
        transferVulkanToGLTexture(vkImage, glTexture);
        return;
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(deviceManager.getDevice(), vkImage.image, &memRequirements);

    GLuint glMemoryObject = 0;
    FSR3OpenGL::GLExtensions::glCreateMemoryObjectsEXT(1, &glMemoryObject);
    if (glMemoryObject == 0) {
        std::cerr << "[FSR3ResourceManager] Failed to create GL memory object" << std::endl;
        CloseHandle(win32Handle);
        transferVulkanToGLTexture(vkImage, glTexture);
        return;
    }

    FSR3OpenGL::GLExtensions::glImportMemoryWin32HandleEXT(glMemoryObject, memRequirements.size, 
                                   GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, win32Handle);

    GLenum glError = glGetError();
    if (glError != GL_NO_ERROR) {
        std::cerr << "[FSR3ResourceManager] glImportMemoryWin32HandleEXT failed: 0x" 
                  << std::hex << glError << std::dec << std::endl;
        FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &glMemoryObject);
        CloseHandle(win32Handle);
        transferVulkanToGLTexture(vkImage, glTexture);
        return;
    }

    GLint dedicated = GL_TRUE;
    FSR3OpenGL::GLExtensions::glMemoryObjectParameterivEXT(glMemoryObject, GL_DEDICATED_MEMORY_OBJECT_EXT, &dedicated);

    GLenum glInternalFormat = vkFormatToGLInternalFormat(vkImage.format);
    glBindTexture(GL_TEXTURE_2D, glTexture);
    FSR3OpenGL::GLExtensions::glTexStorageMem2DEXT(GL_TEXTURE_2D, 1, glInternalFormat, 
                           vkImage.width, vkImage.height, glMemoryObject, 0);

    glError = glGetError();
    if (glError != GL_NO_ERROR) {
        std::cerr << "[FSR3ResourceManager] glTexStorageMem2DEXT failed: 0x" 
                  << std::hex << glError << std::dec << std::endl;
        glBindTexture(GL_TEXTURE_2D, 0);
        FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &glMemoryObject);
        transferVulkanToGLTexture(vkImage, glTexture);
        return;
    }

    CloseHandle(win32Handle);
    glBindTexture(GL_TEXTURE_2D, 0);

    std::cout << "[FSR3ResourceManager] Successfully shared Vulkan memory with GL texture using zero-copy" << std::endl;
}

std::unique_ptr<GLMemoryObject> FSR3ResourceManager::createSharedMemoryObject(VkDeviceMemory vkMemory, VkDeviceSize size, bool dedicated) {
    std::lock_guard<std::mutex> lock(resourceMutex);

#ifndef _WIN32
    std::cerr << "[FSR3ResourceManager] Shared memory objects only supported on Windows" << std::endl;
    return nullptr;
#endif

    if (vkMemory == VK_NULL_HANDLE) {
        std::cerr << "[FSR3ResourceManager] createSharedMemoryObject: Invalid VkDeviceMemory" << std::endl;
        return nullptr;
    }

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (!deviceManager.getDevice()) {
        std::cerr << "[FSR3ResourceManager] createSharedMemoryObject: Vulkan device not initialized" << std::endl;
        return nullptr;
    }

    std::cout << "[FSR3ResourceManager] createSharedMemoryObject: memory=" << vkMemory 
              << ", size=" << size << ", dedicated=" << dedicated << std::endl;

    if (!initializeGLExtensions() || !glMemoryObjectSupported) {
        std::cerr << "[FSR3ResourceManager] GL memory object extensions not supported" << std::endl;
        return nullptr;
    }

    if (!vkGetMemoryWin32HandleKHR) {
        std::cerr << "[FSR3ResourceManager] vkGetMemoryWin32HandleKHR not available" << std::endl;
        return nullptr;
    }

    VkMemoryGetWin32HandleInfoKHR handleInfo = {};
    handleInfo.sType = VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR;
    handleInfo.memory = vkMemory;
    handleInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    HANDLE win32Handle = nullptr;
    VkResult result = vkGetMemoryWin32HandleKHR(deviceManager.getDevice(), &handleInfo, &win32Handle);
    if (result != VK_SUCCESS || !win32Handle) {
        std::cerr << "[FSR3ResourceManager] Failed to get Win32 handle: " << result << std::endl;
        return nullptr;
    }

    GLuint glMemoryObject = 0;
    FSR3OpenGL::GLExtensions::glCreateMemoryObjectsEXT(1, &glMemoryObject);
    if (glMemoryObject == 0) {
        std::cerr << "[FSR3ResourceManager] Failed to create GL memory object" << std::endl;
        CloseHandle(win32Handle);
        return nullptr;
    }

    FSR3OpenGL::GLExtensions::glImportMemoryWin32HandleEXT(glMemoryObject, size, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, win32Handle);

    GLenum glError = glGetError();
    if (glError != GL_NO_ERROR) {
        std::cerr << "[FSR3ResourceManager] glImportMemoryWin32HandleEXT failed: 0x" 
                  << std::hex << glError << std::dec << std::endl;
        FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &glMemoryObject);
        CloseHandle(win32Handle);
        return nullptr;
    }

    CloseHandle(win32Handle);

    if (dedicated) {
        GLint dedicatedFlag = GL_TRUE;
        FSR3OpenGL::GLExtensions::glMemoryObjectParameterivEXT(glMemoryObject, GL_DEDICATED_MEMORY_OBJECT_EXT, &dedicatedFlag);
    }

    auto memObj = std::make_unique<GLMemoryObject>();
    memObj->vkMemory = vkMemory;
    memObj->memoryObject = glMemoryObject;
    memObj->dedicated = dedicated;

    std::cout << "[FSR3ResourceManager] Successfully created shared memory object: GL=" 
              << glMemoryObject << std::endl;

    return memObj;
}

void FSR3ResourceManager::destroySharedMemoryObject(std::unique_ptr<GLMemoryObject> memObj) {
    if (!memObj) {
        return;
    }

    std::cout << "[FSR3ResourceManager] destroySharedMemoryObject: " << memObj.get() << std::endl;

    if (memObj->memoryObject != 0) {
        if (glMemoryObjectSupported && FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT) {
            FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &memObj->memoryObject);

            GLenum glError = glGetError();
            if (glError != GL_NO_ERROR) {
                std::cerr << "[FSR3ResourceManager] glDeleteMemoryObjectsEXT failed: 0x" 
                          << std::hex << glError << std::dec << std::endl;
            } else {
                std::cout << "[FSR3ResourceManager] Successfully destroyed GL memory object: " 
                          << memObj->memoryObject << std::endl;
            }
        }
    }

    memObj->vkMemory = VK_NULL_HANDLE;
    memObj->memoryObject = 0;
}

GLuint FSR3ResourceManager::createSharedSemaphore(VkSemaphore vkSemaphore) {
    std::lock_guard<std::mutex> lock(resourceMutex);

#ifndef _WIN32
    std::cerr << "[FSR3ResourceManager] Shared semaphores only supported on Windows" << std::endl;
    return 0;
#endif

    if (vkSemaphore == VK_NULL_HANDLE) {
        std::cerr << "[FSR3ResourceManager] createSharedSemaphore: Invalid VkSemaphore" << std::endl;
        return 0;
    }

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (!deviceManager.getDevice()) {
        std::cerr << "[FSR3ResourceManager] createSharedSemaphore: Vulkan device not initialized" << std::endl;
        return 0;
    }

    std::cout << "[FSR3ResourceManager] createSharedSemaphore: semaphore=" << vkSemaphore << std::endl;

    if (!initializeGLExtensions() || !glSemaphoreSupported) {
        std::cout << "[FSR3ResourceManager] GL semaphore extensions not supported" << std::endl;
        return 0;
    }

    if (!vkGetSemaphoreWin32HandleKHR) {
        std::cerr << "[FSR3ResourceManager] vkGetSemaphoreWin32HandleKHR not available" << std::endl;
        return 0;
    }

    VkSemaphoreGetWin32HandleInfoKHR handleInfo = {};
    handleInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_GET_WIN32_HANDLE_INFO_KHR;
    handleInfo.semaphore = vkSemaphore;
    handleInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    HANDLE win32Handle = nullptr;
    VkResult result = vkGetSemaphoreWin32HandleKHR(deviceManager.getDevice(), &handleInfo, &win32Handle);
    if (result != VK_SUCCESS || !win32Handle) {
        std::cerr << "[FSR3ResourceManager] Failed to get semaphore Win32 handle: " << result << std::endl;
        return 0;
    }

    GLuint glSemaphore = 0;
    FSR3OpenGL::GLExtensions::glGenSemaphoresEXT(1, &glSemaphore);
    if (glSemaphore == 0) {
        std::cerr << "[FSR3ResourceManager] Failed to create GL semaphore" << std::endl;
        CloseHandle(win32Handle);
        return 0;
    }

    FSR3OpenGL::GLExtensions::glImportSemaphoreWin32HandleEXT(glSemaphore, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, win32Handle);

    GLenum glError = glGetError();
    if (glError != GL_NO_ERROR) {
        std::cerr << "[FSR3ResourceManager] glImportSemaphoreWin32HandleEXT failed: 0x" 
                  << std::hex << glError << std::dec << std::endl;
        FSR3OpenGL::GLExtensions::glDeleteSemaphoresEXT(1, &glSemaphore);
        CloseHandle(win32Handle);
        return 0;
    }

    CloseHandle(win32Handle);

    std::cout << "[FSR3ResourceManager] Successfully created shared GL semaphore: " << glSemaphore << std::endl;
    return glSemaphore;
}

void FSR3ResourceManager::destroySharedSemaphore(GLuint glSemaphore) {
    if (glSemaphore == 0) {
        return;
    }

    std::cout << "[FSR3ResourceManager] destroySharedSemaphore: " << glSemaphore << std::endl;

    if (!glSemaphoreSupported || !FSR3OpenGL::GLExtensions::glDeleteSemaphoresEXT) {
        std::cerr << "[FSR3ResourceManager] GL semaphore extensions not available" << std::endl;
        return;
    }

    FSR3OpenGL::GLExtensions::glDeleteSemaphoresEXT(1, &glSemaphore);

    GLenum glError = glGetError();
    if (glError != GL_NO_ERROR) {
        std::cerr << "[FSR3ResourceManager] glDeleteSemaphoresEXT failed: 0x" 
                  << std::hex << glError << std::dec << std::endl;
    } else {
        std::cout << "[FSR3ResourceManager] Successfully destroyed GL semaphore" << std::endl;
    }
}

void FSR3ResourceManager::waitGLSemaphore(GLuint glSemaphore, VkSemaphore vkSemaphore) {
    if (glSemaphore == 0 || vkSemaphore == VK_NULL_HANDLE) {
        std::cerr << "[FSR3ResourceManager] waitGLSemaphore: Invalid semaphore handles" << std::endl;
        return;
    }

    std::cout << "[FSR3ResourceManager] waitGLSemaphore: GL=" << glSemaphore 
              << ", VK=" << vkSemaphore << std::endl;

    if (!glSemaphoreSupported || !FSR3OpenGL::GLExtensions::glWaitSemaphoreEXT) {
        std::cerr << "[FSR3ResourceManager] GL semaphore extensions not available, using glFinish" << std::endl;
        if (gl_sync_gate::ShouldCallGpuBlockingSync("waitGLSemaphore::no_ext")) glFinish();
        return;
    }

    FSR3OpenGL::GLExtensions::glWaitSemaphoreEXT(glSemaphore, 0, nullptr, 0, nullptr, nullptr);

    GLenum glError = glGetError();
    if (glError != GL_NO_ERROR) {
        std::cerr << "[FSR3ResourceManager] glWaitSemaphoreEXT failed: 0x" 
                  << std::hex << glError << std::dec << ", falling back to glFinish" << std::endl;
        if (gl_sync_gate::ShouldCallGpuBlockingSync("waitGLSemaphore::sem_fail")) glFinish();
    } else {
        std::cout << "[FSR3ResourceManager] Successfully waited on GL semaphore" << std::endl;
    }
}

void FSR3ResourceManager::signalGLSemaphore(GLuint glSemaphore, VkSemaphore vkSemaphore) {
    if (glSemaphore == 0 || vkSemaphore == VK_NULL_HANDLE) {
        std::cerr << "[FSR3ResourceManager] signalGLSemaphore: Invalid semaphore handles" << std::endl;
        return;
    }

    std::cout << "[FSR3ResourceManager] signalGLSemaphore: GL=" << glSemaphore 
              << ", VK=" << vkSemaphore << std::endl;

    if (!glSemaphoreSupported || !FSR3OpenGL::GLExtensions::glSignalSemaphoreEXT) {
        std::cerr << "[FSR3ResourceManager] GL semaphore extensions not available, using glFinish" << std::endl;
        if (gl_sync_gate::ShouldCallGpuBlockingSync("signalGLSemaphore::no_ext")) glFinish();
        return;
    }

    FSR3OpenGL::GLExtensions::glSignalSemaphoreEXT(glSemaphore, 0, nullptr, 0, nullptr, nullptr);

    GLenum glError = glGetError();
    if (glError != GL_NO_ERROR) {
        std::cerr << "[FSR3ResourceManager] glSignalSemaphoreEXT failed: 0x" 
                  << std::hex << glError << std::dec << ", falling back to glFinish" << std::endl;
        if (gl_sync_gate::ShouldCallGpuBlockingSync("signalGLSemaphore::sem_fail")) glFinish();
    } else {
        std::cout << "[FSR3ResourceManager] Successfully signaled GL semaphore" << std::endl;
    }
}

VulkanImage FSR3ResourceManager::createVulkanDepthFromGL(GLuint glDepthTexture, int width, int height) {
    VulkanImage vkImage = {};

    if (glDepthTexture == 0) {
        std::cerr << "[FSR3ResourceManager] createVulkanDepthFromGL: Invalid GL depth texture" << std::endl;
        return vkImage;
    }

    std::cout << "[FSR3ResourceManager] createVulkanDepthFromGL: GL=" << glDepthTexture 
              << ", size=" << width << "x" << height << std::endl;

    VkFormat depthFormat = VK_FORMAT_D24_UNORM_S8_UINT;

    return transferGLTextureToVulkanShared(glDepthTexture, width, height, depthFormat);
}

VulkanImage FSR3ResourceManager::createVulkanColorFromGL(GLuint glColorTexture, int width, int height) {
    VulkanImage vkImage = {};

    if (glColorTexture == 0) {
        std::cerr << "[FSR3ResourceManager] createVulkanColorFromGL: Invalid GL color texture" << std::endl;
        return vkImage;
    }

    std::cout << "[FSR3ResourceManager] createVulkanColorFromGL: GL=" << glColorTexture 
              << ", size=" << width << "x" << height << std::endl;

    VkFormat colorFormat = VK_FORMAT_R8G8B8A8_UNORM;  // VK_FORMAT_R8G8B8A8_UNORM

    return transferGLTextureToVulkanShared(glColorTexture, width, height, colorFormat);
}

GLenum FSR3ResourceManager::vkFormatToGLInternalFormat(VkFormat vkFormat) {
    switch (vkFormat) {
        case VK_FORMAT_R8G8B8A8_UNORM:
        case VK_FORMAT_R8G8B8A8_SRGB:
            return GL_RGBA8;
        case VK_FORMAT_R16G16B16A16_SFLOAT:
            return GL_RGBA16F;
        case VK_FORMAT_R32G32B32A32_SFLOAT:
            return GL_RGBA32F;
        case VK_FORMAT_R16G16_SFLOAT:
            return GL_RG16F;
        case VK_FORMAT_R8_UNORM:
            return GL_R8;
        case VK_FORMAT_R8G8_UNORM:
            return GL_RG8;
        case VK_FORMAT_D24_UNORM_S8_UINT:
            return GL_DEPTH24_STENCIL8;
        case VK_FORMAT_D32_SFLOAT:
            return GL_DEPTH_COMPONENT32F;
        default:
            return GL_RGBA8;
    }
}

void FSR3ResourceManager::vkFormatToGLFormat(VkFormat vkFormat, GLenum& glFormat, GLenum& glType) {
    switch (vkFormat) {
        case VK_FORMAT_R8G8B8A8_UNORM:
        case VK_FORMAT_R8G8B8A8_SRGB:
            glFormat = GL_RGBA;
            glType = GL_UNSIGNED_BYTE;
            break;
        case VK_FORMAT_R16G16B16A16_SFLOAT:
            glFormat = GL_RGBA;
            glType = GL_HALF_FLOAT;
            break;
        case VK_FORMAT_R32G32B32A32_SFLOAT:
            glFormat = GL_RGBA;
            glType = GL_FLOAT;
            break;
        case VK_FORMAT_R16G16_SFLOAT:
            glFormat = GL_RG;
            glType = GL_HALF_FLOAT;
            break;
        case VK_FORMAT_R8_UNORM:
            glFormat = GL_RED;
            glType = GL_UNSIGNED_BYTE;
            break;
        case VK_FORMAT_R8G8_UNORM:
            glFormat = GL_RG;
            glType = GL_UNSIGNED_BYTE;
            break;
        case VK_FORMAT_D24_UNORM_S8_UINT:
            glFormat = GL_DEPTH_STENCIL;
            glType = GL_UNSIGNED_INT_24_8;
            break;
        case VK_FORMAT_D32_SFLOAT:
            glFormat = GL_DEPTH_COMPONENT;
            glType = GL_FLOAT;
            break;
        default:
            glFormat = GL_RGBA;
            glType = GL_UNSIGNED_BYTE;
            break;
    }
}

FSR3ResourceManager::~FSR3ResourceManager() {
    std::cout << "[FSR3ResourceManager] Destroying resource manager..." << std::endl;

    for (auto& memObj : sharedMemoryObjects) {
        if (memObj) {
            destroySharedMemoryObject(std::move(memObj));
        }
    }
    sharedMemoryObjects.clear();

    for (auto& img : images) {
        if (img) destroyImage(*img);
    }
    images.clear();
    imageMap.clear();

    if (commandPool != VK_NULL_HANDLE && vkContext.device != VK_NULL_HANDLE) {
        vkDestroyCommandPool(vkContext.device, commandPool, nullptr);
        commandPool = VK_NULL_HANDLE;
    }

    std::cout << "[FSR3ResourceManager] Resource manager destroyed" << std::endl;
}

VulkanImage FSR3ResourceManager::createVulkanMotionVectorsFromGL(GLuint glMotionTexture, int width, int height) {
    VulkanImage vkImage = {};

    if (glMotionTexture == 0) {
        std::cerr << "[FSR3ResourceManager] createVulkanMotionVectorsFromGL: Invalid GL motion texture" << std::endl;
        return vkImage;
    }

    std::cout << "[FSR3ResourceManager] createVulkanMotionVectorsFromGL: GL=" << glMotionTexture 
              << ", size=" << width << "x" << height << std::endl;

    VkFormat motionFormat = VK_FORMAT_R16G16_SFLOAT;

    return transferGLTextureToVulkanShared(glMotionTexture, width, height, motionFormat);
}

VkFormat FSR3ResourceManager::glInternalFormatToVkFormat(GLenum internalFormat) {
    switch (internalFormat) {
        case GL_RGBA8: 
            return VK_FORMAT_R8G8B8A8_UNORM;
        case GL_SRGB8_ALPHA8: 
            return VK_FORMAT_R8G8B8A8_SRGB;
        case GL_RGBA16F: 
            return VK_FORMAT_R16G16B16A16_SFLOAT;
        case GL_RGBA32F: 
            return VK_FORMAT_R32G32B32A32_SFLOAT;
        case GL_RG16F: 
            return VK_FORMAT_R16G16_SFLOAT;
        case GL_R8: 
            return VK_FORMAT_R8_UNORM;
        case GL_RG8: 
            return VK_FORMAT_R8G8_UNORM;
        case GL_DEPTH24_STENCIL8: 
            return VK_FORMAT_D24_UNORM_S8_UINT;
        case GL_DEPTH_COMPONENT32F: 
            return VK_FORMAT_D32_SFLOAT;
        case GL_RGB8: 
            return VK_FORMAT_R8G8B8_UNORM;
        case GL_RGB16F: 
            return VK_FORMAT_R16G16B16_SFLOAT;
        default:
            std::cerr << "[FSR3ResourceManager] Unknown GL internal format: 0x" 
                      << std::hex << internalFormat << std::dec << std::endl;
            return VK_FORMAT_R8G8B8A8_UNORM;
    }
}

VkFormat FSR3ResourceManager::glFormatToVkFormat(GLenum glFormat, GLenum glType) {
    if (glFormat == GL_RGBA) {
        if (glType == GL_UNSIGNED_BYTE) return VK_FORMAT_R8G8B8A8_UNORM;
        if (glType == GL_HALF_FLOAT) return VK_FORMAT_R16G16B16A16_SFLOAT;
        if (glType == GL_FLOAT) return VK_FORMAT_R32G32B32A32_SFLOAT;
    } else if (glFormat == GL_RGB) {
        if (glType == GL_UNSIGNED_BYTE) return VK_FORMAT_R8G8B8_UNORM;
        if (glType == GL_HALF_FLOAT) return VK_FORMAT_R16G16B16_SFLOAT;
        if (glType == GL_FLOAT) return VK_FORMAT_R32G32B32_SFLOAT;
    } else if (glFormat == GL_RG) {
        if (glType == GL_UNSIGNED_BYTE) return VK_FORMAT_R8G8_UNORM;
        if (glType == GL_HALF_FLOAT) return VK_FORMAT_R16G16_SFLOAT;
        if (glType == GL_FLOAT) return VK_FORMAT_R32G32_SFLOAT;
    } else if (glFormat == GL_RED) {
        if (glType == GL_UNSIGNED_BYTE) return VK_FORMAT_R8_UNORM;
        if (glType == GL_HALF_FLOAT) return VK_FORMAT_R16_SFLOAT;
        if (glType == GL_FLOAT) return VK_FORMAT_R32_SFLOAT;
    } else if (glFormat == GL_DEPTH_COMPONENT) {
        if (glType == GL_FLOAT) return VK_FORMAT_D32_SFLOAT;
    } else if (glFormat == GL_DEPTH_STENCIL) {
        if (glType == GL_UNSIGNED_INT_24_8) return VK_FORMAT_D24_UNORM_S8_UINT;
    }

    std::cerr << "[FSR3ResourceManager] Unknown GL format/type combination: format=0x" 
              << std::hex << glFormat << ", type=0x" << glType << std::dec << std::endl;
    return VK_FORMAT_R8G8B8A8_UNORM;
}

void FSR3ResourceManager::transitionImageLayout(VulkanImage& image, VkImageLayout oldLayout, VkImageLayout newLayout) {
    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (!deviceManager.getDevice() || image.image == VK_NULL_HANDLE) {
        std::cerr << "[FSR3ResourceManager] transitionImageLayout: Invalid image or device" << std::endl;
        return;
    }

    std::cout << "[FSR3ResourceManager] transitionImageLayout: " << oldLayout << " -> " << newLayout << std::endl;

    executeOneTimeCommands([&](VkCommandBuffer cmdBuffer) {
        VkImageMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.oldLayout = oldLayout;
        barrier.newLayout = newLayout;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = image.image;
        barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = 1;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount = 1;

        VkPipelineStageFlags srcStage;
        VkPipelineStageFlags dstStage;

        if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
            barrier.srcAccessMask = 0;
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            dstStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        } else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            srcStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
            dstStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        } else if (oldLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL) {
            barrier.srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            srcStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
            dstStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        } else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
            barrier.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
            barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
            srcStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
            dstStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        } else {
            barrier.srcAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
            barrier.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
            srcStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
            dstStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        }

        vkCmdPipelineBarrier(cmdBuffer, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    });

    image.currentLayout = newLayout;
}

FfxResource FSR3ResourceManager::createFSR3Resource(VulkanImage& image, uint32_t state) {
    std::lock_guard<std::mutex> lock(resourceMutex);

    FfxResource resource = {};

    if (image.image == VK_NULL_HANDLE) {
        std::cerr << "[FSR3ResourceManager] createFSR3Resource: Invalid Vulkan image" << std::endl;
        return resource;
    }

    std::cout << "[FSR3ResourceManager] createFSR3Resource: VkImage=" << image.image 
              << ", state=" << state << std::endl;

    auto it = imageMap.find(image.image);
    if (it == imageMap.end()) {
        images.push_back(std::make_unique<VulkanImage>(std::move(image)));
        imageMap[images.back()->image] = images.back().get();
        std::cout << "[FSR3ResourceManager] Added VulkanImage to tracking: VkImage=" << images.back()->image << std::endl;
    } else {
        std::cout << "[FSR3ResourceManager] VulkanImage already tracked: VkImage=" << image.image << std::endl;
    }

    resource.resource = reinterpret_cast<void*>(static_cast<uintptr_t>(reinterpret_cast<uint64_t>(image.image)));
    resource.state = static_cast<FfxResourceStates>(state);
    resource.description.type = FFX_RESOURCE_TYPE_TEXTURE2D;
    resource.description.format = static_cast<FfxSurfaceFormat>(image.format);
    resource.description.width = image.width;
    resource.description.height = image.height;
    resource.description.depth = 1;
    resource.description.mipCount = 1;
    resource.description.flags = FFX_RESOURCE_FLAGS_NONE;

    fsr3Resources.push_back(resource);

    std::cout << "[FSR3ResourceManager] FSR3 resource created: " << image.width << "x" << image.height 
              << ", total FSR3 resources: " << fsr3Resources.size() << std::endl;

    return resource;
}

void FSR3ResourceManager::destroyFSR3Resource(FfxResource& resource) {
    std::lock_guard<std::mutex> lock(resourceMutex);

    if (resource.resource == nullptr) {
        return;
    }

    std::cout << "[FSR3ResourceManager] destroyFSR3Resource: " << resource.resource << std::endl;

    VkImage vkImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(reinterpret_cast<uint64_t>(resource.resource)));

    auto resIt = std::find_if(fsr3Resources.begin(), fsr3Resources.end(),
        [&resource](const FfxResource& res) { return res.resource == resource.resource; });
    if (resIt != fsr3Resources.end()) {
        fsr3Resources.erase(resIt);
        std::cout << "[FSR3ResourceManager] Removed from FSR3 resources list, remaining: " 
                  << fsr3Resources.size() << std::endl;
    }

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    VkDevice device = deviceManager.getDevice();

    auto it = imageMap.find(vkImage);
    if (it != imageMap.end()) {
        VulkanImage* vulkanImage = it->second;
        if (vulkanImage) {
            std::cout << "[FSR3ResourceManager] Found VulkanImage for VkImage=" << vkImage 
                      << ", destroying..." << std::endl;

            if (vulkanImage->view != VK_NULL_HANDLE && device) {
                vkDestroyImageView(device, vulkanImage->view, nullptr);
                vulkanImage->view = VK_NULL_HANDLE;
            }
            if (vulkanImage->image != VK_NULL_HANDLE && device) {
                vkDestroyImage(device, vulkanImage->image, nullptr);
                vulkanImage->image = VK_NULL_HANDLE;
            }
            if (vulkanImage->memory != VK_NULL_HANDLE && device) {
                vkFreeMemory(device, vulkanImage->memory, nullptr);
                vulkanImage->memory = VK_NULL_HANDLE;
            }

            imageMap.erase(it);

            auto imgIt = std::find_if(images.begin(), images.end(),
                [vkImage](const std::unique_ptr<VulkanImage>& img) { return img && img->image == vkImage; });
            if (imgIt != images.end()) {
                images.erase(imgIt);
                std::cout << "[FSR3ResourceManager] Removed from images vector, remaining: " 
                          << images.size() << std::endl;
            }
        }
    } else {
        std::cerr << "[FSR3ResourceManager] WARNING: VkImage=" << vkImage 
                  << " not found in imageMap, cannot destroy underlying resource" << std::endl;
    }

    resource.resource = nullptr;
    resource.state = FFX_RESOURCE_STATE_UNORDERED_ACCESS;
    resource.description = {};

    std::cout << "[FSR3ResourceManager] FSR3 resource destroyed" << std::endl;
}
