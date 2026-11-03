#define FSR3_JNI_BUILD
#include <jni.h>
#include <vulkan/vulkan.h>
#include <mutex>
#include <cstdio>
#include <cstring>
#include <vector>

#define LOG_INFO(fmt, ...) printf("[FSR3-VK-BACKEND][INFO]  " fmt "\n", ##__VA_ARGS__)
#define LOG_WARN(fmt, ...) printf("[FSR3-VK-BACKEND][WARN]  " fmt "\n", ##__VA_ARGS__)
#define LOG_ERROR(fmt, ...) printf("[FSR3-VK-BACKEND][ERROR] " fmt "\n", ##__VA_ARGS__)

static std::mutex g_backendMutex;
static VkDevice g_backendDevice = VK_NULL_HANDLE;
static VkPhysicalDevice g_backendPhysicalDevice = VK_NULL_HANDLE;
static VkCommandPool g_backendCommandPool = VK_NULL_HANDLE;
static VkQueue g_backendQueue = VK_NULL_HANDLE;
static bool g_backendInitialized = false;

struct VulkanImageResource {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    uint32_t width = 0;
    uint32_t height = 0;
    VkFormat format = VK_FORMAT_UNDEFINED;
};

static std::vector<VulkanImageResource> g_imageResources;

static uint32_t findMemoryType(VkPhysicalDevice physicalDevice, uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProps);
    
    for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
        if ((typeFilter & (1 << i)) && 
            (memProps.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }
    
    LOG_ERROR("findMemoryType: Failed to find suitable memory type");
    return UINT32_MAX;
}

static bool createImageInternal(uint32_t width, uint32_t height, VkFormat format, 
                                VkImageUsageFlags usage, VkImage* outImage, 
                                VkDeviceMemory* outMemory, VkImageView* outView) {
    
    if (g_backendDevice == VK_NULL_HANDLE || g_backendPhysicalDevice == VK_NULL_HANDLE) {
        LOG_ERROR("createImageInternal: Vulkan not initialized");
        return false;
    }
    
    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = usage;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    
    VkResult result = vkCreateImage(g_backendDevice, &imageInfo, nullptr, outImage);
    if (result != VK_SUCCESS) {
        LOG_ERROR("createImageInternal: vkCreateImage failed with %d", result);
        return false;
    }
    
    VkMemoryRequirements memReqs;
    vkGetImageMemoryRequirements(g_backendDevice, *outImage, &memReqs);
    
    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.memoryTypeIndex = findMemoryType(g_backendPhysicalDevice, memReqs.memoryTypeBits,
                                                VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    
    if (allocInfo.memoryTypeIndex == UINT32_MAX) {
        vkDestroyImage(g_backendDevice, *outImage, nullptr);
        *outImage = VK_NULL_HANDLE;
        LOG_ERROR("createImageInternal: Failed to find memory type");
        return false;
    }
    
    result = vkAllocateMemory(g_backendDevice, &allocInfo, nullptr, outMemory);
    if (result != VK_SUCCESS) {
        vkDestroyImage(g_backendDevice, *outImage, nullptr);
        *outImage = VK_NULL_HANDLE;
        *outMemory = VK_NULL_HANDLE;
        LOG_ERROR("createImageInternal: vkAllocateMemory failed with %d", result);
        return false;
    }
    
    result = vkBindImageMemory(g_backendDevice, *outImage, *outMemory, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(g_backendDevice, *outMemory, nullptr);
        vkDestroyImage(g_backendDevice, *outImage, nullptr);
        *outImage = VK_NULL_HANDLE;
        *outMemory = VK_NULL_HANDLE;
        LOG_ERROR("createImageInternal: vkBindImageMemory failed with %d", result);
        return false;
    }
    
    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = *outImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;
    
    result = vkCreateImageView(g_backendDevice, &viewInfo, nullptr, outView);
    if (result != VK_SUCCESS) {
        vkFreeMemory(g_backendDevice, *outMemory, nullptr);
        vkDestroyImage(g_backendDevice, *outImage, nullptr);
        *outImage = VK_NULL_HANDLE;
        *outMemory = VK_NULL_HANDLE;
        LOG_ERROR("createImageInternal: vkCreateImageView failed with %d", result);
        return false;
    }
    
    return true;
}

static void destroyImageInternal(VkImage* image, VkDeviceMemory* memory, VkImageView* view) {
    if (g_backendDevice == VK_NULL_HANDLE) {
        return;
    }
    
    if (view && *view != VK_NULL_HANDLE) {
        vkDestroyImageView(g_backendDevice, *view, nullptr);
        *view = VK_NULL_HANDLE;
    }
    if (image && *image != VK_NULL_HANDLE) {
        vkDestroyImage(g_backendDevice, *image, nullptr);
        *image = VK_NULL_HANDLE;
    }
    if (memory && *memory != VK_NULL_HANDLE) {
        vkFreeMemory(g_backendDevice, *memory, nullptr);
        *memory = VK_NULL_HANDLE;
    }
}

static VkCommandBuffer beginSingleTimeCommands() {
    if (g_backendDevice == VK_NULL_HANDLE || g_backendCommandPool == VK_NULL_HANDLE) {
        LOG_ERROR("beginSingleTimeCommands: Vulkan not initialized");
        return VK_NULL_HANDLE;
    }
    
    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandPool = g_backendCommandPool;
    allocInfo.commandBufferCount = 1;
    
    VkCommandBuffer commandBuffer;
    VkResult result = vkAllocateCommandBuffers(g_backendDevice, &allocInfo, &commandBuffer);
    if (result != VK_SUCCESS) {
        LOG_ERROR("beginSingleTimeCommands: vkAllocateCommandBuffers failed with %d", result);
        return VK_NULL_HANDLE;
    }
    
    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    
    result = vkBeginCommandBuffer(commandBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        vkFreeCommandBuffers(g_backendDevice, g_backendCommandPool, 1, &commandBuffer);
        LOG_ERROR("beginSingleTimeCommands: vkBeginCommandBuffer failed with %d", result);
        return VK_NULL_HANDLE;
    }
    
    return commandBuffer;
}

static void endSingleTimeCommands(VkCommandBuffer commandBuffer) {
    if (commandBuffer == VK_NULL_HANDLE) {
        return;
    }
    
    VkResult result = vkEndCommandBuffer(commandBuffer);
    if (result != VK_SUCCESS) {
        LOG_ERROR("endSingleTimeCommands: vkEndCommandBuffer failed with %d", result);
        vkFreeCommandBuffers(g_backendDevice, g_backendCommandPool, 1, &commandBuffer);
        return;
    }
    
    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    
    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    vkCreateFence(g_backendDevice, &fenceInfo, nullptr, &fence);
    result = vkQueueSubmit(g_backendQueue, 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        LOG_ERROR("endSingleTimeCommands: vkQueueSubmit failed with %d", result);
        vkDestroyFence(g_backendDevice, fence, nullptr);
        vkFreeCommandBuffers(g_backendDevice, g_backendCommandPool, 1, &commandBuffer);
        return;
    }
    
    result = vkWaitForFences(g_backendDevice, 1, &fence, VK_TRUE, UINT64_MAX);
    if (result != VK_SUCCESS) {
        LOG_WARN("endSingleTimeCommands: vkWaitForFences returned %d", result);
    }
    vkDestroyFence(g_backendDevice, fence, nullptr);
    
    vkFreeCommandBuffers(g_backendDevice, g_backendCommandPool, 1, &commandBuffer);
}

static void transitionImageLayout(VkImage image, VkImageLayout oldLayout, VkImageLayout newLayout) {
    VkCommandBuffer commandBuffer = beginSingleTimeCommands();
    if (commandBuffer == VK_NULL_HANDLE) {
        LOG_ERROR("transitionImageLayout: Failed to begin command buffer");
        return;
    }
    
    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    
    VkPipelineStageFlags srcStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    VkPipelineStageFlags dstStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    
    if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        dstStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) {
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        dstStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        srcStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dstStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_GENERAL) {
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        dstStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    }
    
    vkCmdPipelineBarrier(commandBuffer, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    
    endSingleTimeCommands(commandBuffer);
}

extern "C" {

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeVulkanBackend(
    JNIEnv* env, jclass clazz, jlong device, jlong physicalDevice) {
    
    if (env == nullptr) {
        LOG_ERROR("initializeVulkanBackend: JNIEnv is null");
        return JNI_FALSE;
    }
    
    std::lock_guard<std::mutex> lock(g_backendMutex);
    
    VkDevice vkDevice = reinterpret_cast<VkDevice>(device);
    VkPhysicalDevice vkPhysicalDevice = reinterpret_cast<VkPhysicalDevice>(physicalDevice);
    
    if (vkDevice == VK_NULL_HANDLE) {
        LOG_ERROR("initializeVulkanBackend: Invalid VkDevice handle");
        return JNI_FALSE;
    }
    if (vkPhysicalDevice == VK_NULL_HANDLE) {
        LOG_ERROR("initializeVulkanBackend: Invalid VkPhysicalDevice handle");
        return JNI_FALSE;
    }
    
    if (g_backendInitialized) {
        if (g_backendDevice == vkDevice && g_backendPhysicalDevice == vkPhysicalDevice) {
            LOG_INFO("initializeVulkanBackend: Already initialized with same handles");
            return JNI_TRUE;
        }
        LOG_WARN("initializeVulkanBackend: Re-initializing with different handles");
    }
    
    VkPhysicalDeviceProperties deviceProps;
    vkGetPhysicalDeviceProperties(vkPhysicalDevice, &deviceProps);
    
    LOG_INFO("initializeVulkanBackend: Device: %s", deviceProps.deviceName);
    LOG_INFO("initializeVulkanBackend: API Version: %u.%u.%u",
             VK_VERSION_MAJOR(deviceProps.apiVersion),
             VK_VERSION_MINOR(deviceProps.apiVersion),
             VK_VERSION_PATCH(deviceProps.apiVersion));
    
    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(vkPhysicalDevice, &queueFamilyCount, nullptr);
    if (queueFamilyCount == 0) {
        LOG_ERROR("initializeVulkanBackend: No queue families found");
        return JNI_FALSE;
    }
    
    std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(vkPhysicalDevice, &queueFamilyCount, queueFamilies.data());
    
    uint32_t graphicsQueueFamily = UINT32_MAX;
    for (uint32_t i = 0; i < queueFamilyCount; ++i) {
        if (queueFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
            graphicsQueueFamily = i;
            break;
        }
    }
    
    if (graphicsQueueFamily == UINT32_MAX) {
        LOG_ERROR("initializeVulkanBackend: No graphics queue family found");
        return JNI_FALSE;
    }
    
    VkQueue queue;
    vkGetDeviceQueue(vkDevice, graphicsQueueFamily, 0, &queue);
    if (queue == VK_NULL_HANDLE) {
        LOG_ERROR("initializeVulkanBackend: Failed to get graphics queue");
        return JNI_FALSE;
    }
    
    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = graphicsQueueFamily;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    
    VkCommandPool commandPool;
    VkResult result = vkCreateCommandPool(vkDevice, &poolInfo, nullptr, &commandPool);
    if (result != VK_SUCCESS) {
        LOG_ERROR("initializeVulkanBackend: vkCreateCommandPool failed with %d", result);
        return JNI_FALSE;
    }
    
    g_backendDevice = vkDevice;
    g_backendPhysicalDevice = vkPhysicalDevice;
    g_backendCommandPool = commandPool;
    g_backendQueue = queue;
    g_backendInitialized = true;
    
    LOG_INFO("initializeVulkanBackend: Vulkan backend initialized successfully");
    return JNI_TRUE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_shutdown(JNIEnv* env, jclass clazz) {
    
    if (env == nullptr) {
        LOG_ERROR("shutdown: JNIEnv is null");
        return;
    }
    
    std::lock_guard<std::mutex> lock(g_backendMutex);
    
    if (!g_backendInitialized) {
        LOG_WARN("shutdown: Not initialized, nothing to shutdown");
        return;
    }
    
    for (auto& res : g_imageResources) {
        destroyImageInternal(&res.image, &res.memory, &res.view);
    }
    g_imageResources.clear();
    
    if (g_backendDevice != VK_NULL_HANDLE) {
        VkResult waitResult = vkDeviceWaitIdle(g_backendDevice);
        if (waitResult != VK_SUCCESS) {
            LOG_WARN("shutdown: vkDeviceWaitIdle returned %d", waitResult);
        }
    }
    
    if (g_backendCommandPool != VK_NULL_HANDLE && g_backendDevice != VK_NULL_HANDLE) {
        vkDestroyCommandPool(g_backendDevice, g_backendCommandPool, nullptr);
    }
    
    g_backendDevice = VK_NULL_HANDLE;
    g_backendPhysicalDevice = VK_NULL_HANDLE;
    g_backendCommandPool = VK_NULL_HANDLE;
    g_backendQueue = VK_NULL_HANDLE;
    g_backendInitialized = false;
    
    LOG_INFO("shutdown: Vulkan backend shutdown complete");
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_createImage(
    JNIEnv* env, jclass clazz, jint width, jint height, jint format, jint usage) {
    
    if (env == nullptr) {
        LOG_ERROR("createImage: JNIEnv is null");
        return 0;
    }
    
    if (width <= 0 || height <= 0) {
        LOG_ERROR("createImage: Invalid dimensions %dx%d", width, height);
        return 0;
    }
    
    std::lock_guard<std::mutex> lock(g_backendMutex);
    
    if (!g_backendInitialized) {
        LOG_ERROR("createImage: Vulkan not initialized");
        return 0;
    }
    
    VulkanImageResource resource;
    resource.width = static_cast<uint32_t>(width);
    resource.height = static_cast<uint32_t>(height);
    resource.format = static_cast<VkFormat>(format);
    
    if (!createImageInternal(resource.width, resource.height, resource.format,
                             static_cast<VkImageUsageFlags>(usage),
                             &resource.image, &resource.memory, &resource.view)) {
        LOG_ERROR("createImage: Failed to create image");
        return 0;
    }

    g_imageResources.push_back(std::move(resource));
    VulkanImageResource* resourcePtr = &g_imageResources.back();

    LOG_INFO("createImage: Created image %ux%u format=%d", resourcePtr->width, resourcePtr->height, format);
    return reinterpret_cast<jlong>(resourcePtr);
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_destroyImage(
    JNIEnv* env, jclass clazz, jlong imageHandle) {
    
    if (env == nullptr) {
        LOG_ERROR("destroyImage: JNIEnv is null");
        return;
    }
    
    if (imageHandle == 0) {
        return;
    }
    
    std::lock_guard<std::mutex> lock(g_backendMutex);

    VulkanImageResource* resource = reinterpret_cast<VulkanImageResource*>(imageHandle);
    if (resource == nullptr || resource->image == VK_NULL_HANDLE) {
        LOG_ERROR("destroyImage: Invalid image handle");
        return;
    }
    
    destroyImageInternal(&resource->image, &resource->memory, &resource->view);
    
    for (auto it = g_imageResources.begin(); it != g_imageResources.end(); ++it) {
        if (&(*it) == resource) {
            g_imageResources.erase(it);
            break;
        }
    }
    
    LOG_INFO("destroyImage: Image destroyed");
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_transitionImageLayout(
    JNIEnv* env, jclass clazz, jlong imageHandle, jint oldLayout, jint newLayout) {
    
    if (env == nullptr) {
        LOG_ERROR("transitionImageLayout: JNIEnv is null");
        return JNI_FALSE;
    }
    
    if (imageHandle == 0) {
        LOG_ERROR("transitionImageLayout: Invalid image handle");
        return JNI_FALSE;
    }
    
    std::lock_guard<std::mutex> lock(g_backendMutex);
    
    if (!g_backendInitialized) {
        LOG_ERROR("transitionImageLayout: Vulkan not initialized");
        return JNI_FALSE;
    }
    
    VulkanImageResource* resource = reinterpret_cast<VulkanImageResource*>(imageHandle);
    if (resource == nullptr || resource->image == VK_NULL_HANDLE) {
        LOG_ERROR("transitionImageLayout: Invalid resource");
        return JNI_FALSE;
    }
    
    transitionImageLayout(resource->image, 
                          static_cast<VkImageLayout>(oldLayout),
                          static_cast<VkImageLayout>(newLayout));
    
    return JNI_TRUE;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVkImage(
    JNIEnv* env, jclass clazz, jlong imageHandle) {
    
    if (env == nullptr || imageHandle == 0) {
        return 0;
    }
    
    std::lock_guard<std::mutex> lock(g_backendMutex);
    
    VulkanImageResource* resource = reinterpret_cast<VulkanImageResource*>(imageHandle);
    if (resource == nullptr) {
        return 0;
    }
    
    return reinterpret_cast<jlong>(resource->image);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVkImageView(
    JNIEnv* env, jclass clazz, jlong imageHandle) {
    
    if (env == nullptr || imageHandle == 0) {
        return 0;
    }
    
    std::lock_guard<std::mutex> lock(g_backendMutex);
    
    VulkanImageResource* resource = reinterpret_cast<VulkanImageResource*>(imageHandle);
    if (resource == nullptr) {
        return 0;
    }
    
    return reinterpret_cast<jlong>(resource->view);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isVulkanBackendInitialized(
    JNIEnv* env, jclass clazz) {
    
    if (env == nullptr) {
        return JNI_FALSE;
    }
    
    std::lock_guard<std::mutex> lock(g_backendMutex);
    return g_backendInitialized ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVkDevice(
    JNIEnv* env, jclass clazz) {
    
    if (env == nullptr) {
        return 0;
    }
    
    std::lock_guard<std::mutex> lock(g_backendMutex);
    return reinterpret_cast<jlong>(g_backendDevice);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVkPhysicalDevice(
    JNIEnv* env, jclass clazz) {
    
    if (env == nullptr) {
        return 0;
    }
    
    std::lock_guard<std::mutex> lock(g_backendMutex);
    return reinterpret_cast<jlong>(g_backendPhysicalDevice);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVkCommandPool(
    JNIEnv* env, jclass clazz) {
    
    if (env == nullptr) {
        return 0;
    }
    
    std::lock_guard<std::mutex> lock(g_backendMutex);
    return reinterpret_cast<jlong>(g_backendCommandPool);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVkQueue(
    JNIEnv* env, jclass clazz) {
    
    if (env == nullptr) {
        return 0;
    }
    
    std::lock_guard<std::mutex> lock(g_backendMutex);
    return reinterpret_cast<jlong>(g_backendQueue);
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_findMemoryType(
    JNIEnv* env, jclass clazz, jint typeFilter, jint properties) {
    
    if (env == nullptr) {
        return -1;
    }
    
    std::lock_guard<std::mutex> lock(g_backendMutex);
    
    if (!g_backendInitialized || g_backendPhysicalDevice == VK_NULL_HANDLE) {
        LOG_ERROR("findMemoryType: Vulkan not initialized");
        return -1;
    }
    
    uint32_t result = findMemoryType(g_backendPhysicalDevice, 
                                      static_cast<uint32_t>(typeFilter),
                                      static_cast<VkMemoryPropertyFlags>(properties));
    
    if (result == UINT32_MAX) {
        return -1;
    }
    
    return static_cast<jint>(result);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_deviceWaitIdle(
    JNIEnv* env, jclass clazz) {
    
    if (env == nullptr) {
        return JNI_FALSE;
    }
    
    std::lock_guard<std::mutex> lock(g_backendMutex);
    
    if (!g_backendInitialized || g_backendDevice == VK_NULL_HANDLE) {
        LOG_WARN("deviceWaitIdle: Vulkan not initialized");
        return JNI_FALSE;
    }
    
    VkResult result = vkDeviceWaitIdle(g_backendDevice);
    if (result != VK_SUCCESS) {
        LOG_ERROR("deviceWaitIdle: vkDeviceWaitIdle failed with %d", result);
        return JNI_FALSE;
    }
    
    return JNI_TRUE;
}

}
