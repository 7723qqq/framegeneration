# Vulkan 后端实现详解

## 概述

Vulkan 后端是 FSR3 Frame Generation 的核心，负责管理 GPU 资源、执行计算管线、以及与 OpenGL 进行互操作。本文档详细描述实际实现代码。

---

## 核心组件

### VulkanBackend 完整实现

```cpp
// 实际实现: fsr3_vulkan_backend.cpp

#define FSR3_JNI_BUILD
#include <jni.h>
#include <vulkan/vulkan.h>
#include <mutex>
#include <cstdio>
#include <cstring>
#include <vector>

// 日志宏
#define LOG_INFO(fmt, ...) printf("[FSR3-VK-BACKEND][INFO]  " fmt "\n", ##__VA_ARGS__)
#define LOG_WARN(fmt, ...) printf("[FSR3-VK-BACKEND][WARN]  " fmt "\n", ##__VA_ARGS__)
#define LOG_ERROR(fmt, ...) printf("[FSR3-VK-BACKEND][ERROR] " fmt "\n", ##__VA_ARGS__)
```

### 全局状态

```cpp
// 全局互斥锁，保护所有 Vulkan 资源操作
static std::mutex g_backendMutex;

// Vulkan 核心对象
static VkDevice g_backendDevice = VK_NULL_HANDLE;
static VkPhysicalDevice g_backendPhysicalDevice = VK_NULL_HANDLE;
static VkCommandPool g_backendCommandPool = VK_NULL_HANDLE;
static VkQueue g_backendQueue = VK_NULL_HANDLE;
static bool g_backendInitialized = false;

// Vulkan 图像资源追踪
struct VulkanImageResource {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    uint32_t width = 0;
    uint32_t height = 0;
    VkFormat format = VK_FORMAT_UNDEFINED;
};

static std::vector<VulkanImageResource> g_imageResources;
```

---

## 内存类型查找

### findMemoryType 函数

```cpp
static uint32_t findMemoryType(
    VkPhysicalDevice physicalDevice, 
    uint32_t typeFilter, 
    VkMemoryPropertyFlags properties
) {
    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProps);
    
    for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
        // 检查类型位和属性标志
        if ((typeFilter & (1 << i)) && 
            (memProps.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }
    
    LOG_ERROR("findMemoryType: Failed to find suitable memory type");
    return UINT32_MAX;
}
```

### 内存类型查找算法

```
内存类型查找流程:

1. 获取物理设备内存属性
   └─ vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProps)

2. 遍历所有内存类型
   ┌─ for i = 0 to memProps.memoryTypeCount
   │   ├─ 检查 typeFilter 第 i 位是否为 1
   │   │   └─ typeFilter & (1 << i)
   │   ├─ 检查属性标志是否匹配
   │   │   └─ memProps.memoryTypes[i].propertyFlags & properties == properties
   │   └─ 两者都满足则返回 i
   └─ 遍历完没找到返回 UINT32_MAX

3. 常用属性组合
   ├─ VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT     → GPU 专用内存
   ├─ VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT     → CPU 可访问
   ├─ VK_MEMORY_PROPERTY_HOST_COHERENT_BIT   → 自动同步
   └─ VK_MEMORY_PROPERTY_HOST_CACHED_BIT      → CPU 缓存
```

---

## 图像创建

### createImageInternal 完整实现

```cpp
static bool createImageInternal(
    uint32_t width, uint32_t height, 
    VkFormat format, 
    VkImageUsageFlags usage, 
    VkImage* outImage, 
    VkDeviceMemory* outMemory, 
    VkImageView* outView
) {
    // 1. 验证初始化状态
    if (g_backendDevice == VK_NULL_HANDLE || g_backendPhysicalDevice == VK_NULL_HANDLE) {
        LOG_ERROR("createImageInternal: Vulkan not initialized");
        return false;
    }
    
    // 2. 构建 VkImageCreateInfo
    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;           // 2D 图像
    imageInfo.extent.width = width;                     // 宽度
    imageInfo.extent.height = height;                   // 高度
    imageInfo.extent.depth = 1;                         // 深度为 1
    imageInfo.mipLevels = 1;                           // 不使用 mipmap
    imageInfo.arrayLayers = 1;                          // 非数组纹理
    imageInfo.format = format;                          // 像素格式
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;        // GPU 最优布局
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED; // 初始布局
    imageInfo.usage = usage;                           // 使用标志
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;         // 单采样
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE; // 独占访问
    
    // 3. 创建图像
    VkResult result = vkCreateImage(g_backendDevice, &imageInfo, nullptr, outImage);
    if (result != VK_SUCCESS) {
        LOG_ERROR("createImageInternal: vkCreateImage failed with %d", result);
        return false;
    }
    
    // 4. 获取内存需求
    VkMemoryRequirements memReqs;
    vkGetImageMemoryRequirements(g_backendDevice, *outImage, &memReqs);
    
    // 5. 分配内存
    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.memoryTypeIndex = findMemoryType(
        g_backendPhysicalDevice, 
        memReqs.memoryTypeBits,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT  // GPU 本地内存
    );
    
    if (allocInfo.memoryTypeIndex == UINT32_MAX) {
        vkDestroyImage(g_backendDevice, *outImage, nullptr);
        *outImage = VK_NULL_HANDLE;
        LOG_ERROR("createImageInternal: Failed to find memory type");
        return false;
    }
    
    // 6. 分配设备内存
    result = vkAllocateMemory(g_backendDevice, &allocInfo, nullptr, outMemory);
    if (result != VK_SUCCESS) {
        vkDestroyImage(g_backendDevice, *outImage, nullptr);
        *outImage = VK_NULL_HANDLE;
        *outMemory = VK_NULL_HANDLE;
        LOG_ERROR("createImageInternal: vkAllocateMemory failed with %d", result);
        return false;
    }
    
    // 7. 绑定内存到图像
    result = vkBindImageMemory(g_backendDevice, *outImage, *outMemory, 0);
    if (result != VK_SUCCESS) {
        vkFreeMemory(g_backendDevice, *outMemory, nullptr);
        vkDestroyImage(g_backendDevice, *outImage, nullptr);
        *outImage = VK_NULL_HANDLE;
        *outMemory = VK_NULL_HANDLE;
        LOG_ERROR("createImageInternal: vkBindImageMemory failed with %d", result);
        return false;
    }
    
    // 8. 创建图像视图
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
```

---

## 命令缓冲管理

### 单次命令缓冲模式

Vulkan 后端使用"单次命令缓冲"模式，所有操作都在一次性命令缓冲中执行：

```cpp
// 获取一次性命令缓冲
static VkCommandBuffer beginSingleTimeCommands() {
    if (g_backendDevice == VK_NULL_HANDLE || g_backendCommandPool == VK_NULL_HANDLE) {
        LOG_ERROR("beginSingleTimeCommands: Vulkan not initialized");
        return VK_NULL_HANDLE;
    }
    
    // 分配命令缓冲
    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;  // 主命令缓冲
    allocInfo.commandPool = g_backendCommandPool;
    allocInfo.commandBufferCount = 1;
    
    VkCommandBuffer commandBuffer;
    VkResult result = vkAllocateCommandBuffers(g_backendDevice, &allocInfo, &commandBuffer);
    if (result != VK_SUCCESS) {
        LOG_ERROR("beginSingleTimeCommands: vkAllocateCommandBuffers failed with %d", result);
        return VK_NULL_HANDLE;
    }
    
    // 开始记录命令
    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;  // 一次性提交
    
    result = vkBeginCommandBuffer(commandBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        vkFreeCommandBuffers(g_backendDevice, g_backendCommandPool, 1, &commandBuffer);
        LOG_ERROR("beginSingleTimeCommands: vkBeginCommandBuffer failed with %d", result);
        return VK_NULL_HANDLE;
    }
    
    return commandBuffer;
}

// 结束并提交命令缓冲
static void endSingleTimeCommands(VkCommandBuffer commandBuffer) {
    if (commandBuffer == VK_NULL_HANDLE) return;
    
    // 结束命令录制
    VkResult result = vkEndCommandBuffer(commandBuffer);
    if (result != VK_SUCCESS) {
        LOG_ERROR("endSingleTimeCommands: vkEndCommandBuffer failed with %d", result);
        vkFreeCommandBuffers(g_backendDevice, g_backendCommandPool, 1, &commandBuffer);
        return;
    }
    
    // 构建提交信息
    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;
    
    // 提交到队列
    result = vkQueueSubmit(g_backendQueue, 1, &submitInfo, VK_NULL_HANDLE);
    if (result != VK_SUCCESS) {
        LOG_ERROR("endSingleTimeCommands: vkQueueSubmit failed with %d", result);
        vkFreeCommandBuffers(g_backendDevice, g_backendCommandPool, 1, &commandBuffer);
        return;
    }
    
    // 等待队列完成
    result = vkQueueWaitIdle(g_backendQueue);
    if (result != VK_SUCCESS) {
        LOG_WARN("endSingleTimeCommands: vkQueueWaitIdle returned %d", result);
    }
    
    // 释放命令缓冲
    vkFreeCommandBuffers(g_backendDevice, g_backendCommandPool, 1, &commandBuffer);
}
```

---

## 图像布局转换

### transitionImageLayout 函数

```cpp
static void transitionImageLayout(
    VkImage image, 
    VkImageLayout oldLayout, 
    VkImageLayout newLayout
) {
    VkCommandBuffer commandBuffer = beginSingleTimeCommands();
    if (commandBuffer == VK_NULL_HANDLE) {
        LOG_ERROR("transitionImageLayout: Failed to begin command buffer");
        return;
    }
    
    // 构建图像内存屏障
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
    
    // 根据布局转换设置访问标志和管线阶段
    VkPipelineStageFlags srcStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    VkPipelineStageFlags dstStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    
    if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && 
        newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        // 未定义 → 着色器只读
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        dstStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        
    } else if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && 
               newLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL) {
        // 未定义 → 颜色附件
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        dstStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        
    } else if (oldLayout == VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL && 
               newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        // 颜色附件 → 着色器只读
        barrier.srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        srcStage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        dstStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        
    } else if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && 
               newLayout == VK_IMAGE_LAYOUT_GENERAL) {
        // 未定义 → 通用计算
        barrier.srcAccessMask = 0;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
        srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        dstStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
    }
    
    // 插入流水线屏障
    vkCmdPipelineBarrier(
        commandBuffer, 
        srcStage, dstStage, 
        0, 0, nullptr, 
        0, nullptr, 
        1, &barrier
    );
    
    endSingleTimeCommands(commandBuffer);
}
```

---

## 初始化流程

### initializeVulkanBackend 完整实现

```cpp
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_initializeVulkanBackend(
    JNIEnv* env, jclass clazz, jlong device, jlong physicalDevice) {
    
    if (env == nullptr) {
        LOG_ERROR("initializeVulkanBackend: JNIEnv is null");
        return JNI_FALSE;
    }
    
    std::lock_guard<std::mutex> lock(g_backendMutex);
    
    VkDevice vkDevice = reinterpret_cast<VkDevice>(device);
    VkPhysicalDevice vkPhysicalDevice = reinterpret_cast<VkPhysicalDevice>(physicalDevice);
    
    // 验证设备句柄
    if (vkDevice == VK_NULL_HANDLE) {
        LOG_ERROR("initializeVulkanBackend: Invalid VkDevice handle");
        return JNI_FALSE;
    }
    if (vkPhysicalDevice == VK_NULL_HANDLE) {
        LOG_ERROR("initializeVulkanBackend: Invalid VkPhysicalDevice handle");
        return JNI_FALSE;
    }
    
    // 如果已初始化且句柄相同，跳过
    if (g_backendInitialized) {
        if (g_backendDevice == vkDevice && g_backendPhysicalDevice == vkPhysicalDevice) {
            LOG_INFO("initializeVulkanBackend: Already initialized with same handles");
            return JNI_TRUE;
        }
        LOG_WARN("initializeVulkanBackend: Re-initializing with different handles");
    }
    
    // 获取设备属性
    VkPhysicalDeviceProperties deviceProps;
    vkGetPhysicalDeviceProperties(vkPhysicalDevice, &deviceProps);
    
    LOG_INFO("initializeVulkanBackend: Device: %s", deviceProps.deviceName);
    LOG_INFO("initializeVulkanBackend: API Version: %u.%u.%u",
             VK_VERSION_MAJOR(deviceProps.apiVersion),
             VK_VERSION_MINOR(deviceProps.apiVersion),
             VK_VERSION_PATCH(deviceProps.apiVersion));
    
    // 获取队列族信息
    uint32_t queueFamilyCount = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(vkPhysicalDevice, &queueFamilyCount, nullptr);
    if (queueFamilyCount == 0) {
        LOG_ERROR("initializeVulkanBackend: No queue families found");
        return JNI_FALSE;
    }
    
    std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
    vkGetPhysicalDeviceQueueFamilyProperties(vkPhysicalDevice, &queueFamilyCount, queueFamilies.data());
    
    // 查找图形队列族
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
    
    // 获取队列句柄
    VkQueue queue;
    vkGetDeviceQueue(vkDevice, graphicsQueueFamily, 0, &queue);
    if (queue == VK_NULL_HANDLE) {
        LOG_ERROR("initializeVulkanBackend: Failed to get graphics queue");
        return JNI_FALSE;
    }
    
    // 创建命令池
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
    
    // 保存全局状态
    g_backendDevice = vkDevice;
    g_backendPhysicalDevice = vkPhysicalDevice;
    g_backendCommandPool = commandPool;
    g_backendQueue = queue;
    g_backendInitialized = true;
    
    LOG_INFO("initializeVulkanBackend: Vulkan backend initialized successfully");
    return JNI_TRUE;
}
```

---

## 图像资源管理

### 创建图像

```cpp
JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_createImage(
    JNIEnv* env, jclass clazz, jint width, jint height, jint format, jint usage) {
    
    if (env == nullptr) {
        LOG_ERROR("createImage: JNIEnv is null");
        return 0;
    }
    
    // 验证尺寸
    if (width <= 0 || height <= 0) {
        LOG_ERROR("createImage: Invalid dimensions %dx%d", width, height);
        return 0;
    }
    
    std::lock_guard<std::mutex> lock(g_backendMutex);
    
    if (!g_backendInitialized) {
        LOG_ERROR("createImage: Vulkan not initialized");
        return 0;
    }
    
    // 构建资源结构
    VulkanImageResource resource;
    resource.width = static_cast<uint32_t>(width);
    resource.height = static_cast<uint32_t>(height);
    resource.format = static_cast<VkFormat>(format);
    
    // 创建内部图像
    if (!createImageInternal(resource.width, resource.height, resource.format,
                             static_cast<VkImageUsageFlags>(usage),
                             &resource.image, &resource.memory, &resource.view)) {
        LOG_ERROR("createImage: Failed to create image");
        return 0;
    }

    // 添加到追踪列表
    g_imageResources.push_back(std::move(resource));
    VulkanImageResource* resourcePtr = &g_imageResources.back();

    LOG_INFO("createImage: Created image %ux%u format=%d", 
             resourcePtr->width, resourcePtr->height, format);
    
    // 返回指向资源的指针
    return reinterpret_cast<jlong>(resourcePtr);
}
```

### 销毁图像

```cpp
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
    
    // 销毁资源
    destroyImageInternal(&resource->image, &resource->memory, &resource->view);
    
    // 从追踪列表移除
    for (auto it = g_imageResources.begin(); it != g_imageResources.end(); ++it) {
        if (&(*it) == resource) {
            g_imageResources.erase(it);
            break;
        }
    }
    
    LOG_INFO("destroyImage: Image destroyed");
}

static void destroyImageInternal(
    VkImage* image, 
    VkDeviceMemory* memory, 
    VkImageView* view
) {
    if (g_backendDevice == VK_NULL_HANDLE) {
        return;
    }
    
    // 销毁视图
    if (view && *view != VK_NULL_HANDLE) {
        vkDestroyImageView(g_backendDevice, *view, nullptr);
        *view = VK_NULL_HANDLE;
    }
    // 销毁图像
    if (image && *image != VK_NULL_HANDLE) {
        vkDestroyImage(g_backendDevice, *image, nullptr);
        *image = VK_NULL_HANDLE;
    }
    // 释放内存
    if (memory && *memory != VK_NULL_HANDLE) {
        vkFreeMemory(g_backendDevice, *memory, nullptr);
        *memory = VK_NULL_HANDLE;
    }
}
```

---

## 关闭流程

```cpp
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
    
    // 销毁所有追踪的图像资源
    for (auto& res : g_imageResources) {
        destroyImageInternal(&res.image, &res.memory, &res.view);
    }
    g_imageResources.clear();
    
    // 等待设备空闲
    if (g_backendDevice != VK_NULL_HANDLE) {
        VkResult waitResult = vkDeviceWaitIdle(g_backendDevice);
        if (waitResult != VK_SUCCESS) {
            LOG_WARN("shutdown: vkDeviceWaitIdle returned %d", waitResult);
        }
    }
    
    // 销毁命令池
    if (g_backendCommandPool != VK_NULL_HANDLE && g_backendDevice != VK_NULL_HANDLE) {
        vkDestroyCommandPool(g_backendDevice, g_backendCommandPool, nullptr);
    }
    
    // 重置全局状态
    g_backendDevice = VK_NULL_HANDLE;
    g_backendPhysicalDevice = VK_NULL_HANDLE;
    g_backendCommandPool = VK_NULL_HANDLE;
    g_backendQueue = VK_NULL_HANDLE;
    g_backendInitialized = false;
    
    LOG_INFO("shutdown: Vulkan backend shutdown complete");
}
```

---

## 常用 Vulkan 操作

### 等待设备空闲

```cpp
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDeviceWaitIdle(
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
```

### 查找内存类型

```cpp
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
    
    uint32_t result = findMemoryType(
        g_backendPhysicalDevice, 
        static_cast<uint32_t>(typeFilter),
        static_cast<VkMemoryPropertyFlags>(properties)
    );
    
    if (result == UINT32_MAX) {
        return -1;
    }
    
    return static_cast<jint>(result);
}
```

---

## 错误处理策略

### 错误码与恢复

```cpp
// 常见 Vulkan 错误码
enum class VulkanError {
    SUCCESS = 0,
    NOT_INITIALIZED = -1,
    INVALID_DEVICE = -2,
    INVALID_HANDLE = -3,
    MEMORY_ALLOCATION_FAILED = -4,
    IMAGE_CREATE_FAILED = -5,
    COMMAND_BUFFER_FAILED = -6,
    QUEUE_SUBMIT_FAILED = -7,
    DEVICE_LOST = -8,
    TIMEOUT = -9
};

// 恢复策略
bool handleVulkanError(VkResult result) {
    switch (result) {
        case VK_SUCCESS:
            return true;
            
        case VK_ERROR_DEVICE_LOST:
            LOG_ERROR("Vulkan device lost - requires full reinitialization");
            // 需要重新初始化整个 Vulkan 后端
            return false;
            
        case VK_ERROR_OUT_OF_DATE_KHR:
            LOG_WARN("Vulkan surface out of date - need to recreate swapchain");
            // 需要重新创建交换链
            return false;
            
        case VK_TIMEOUT:
            LOG_WARN("Vulkan operation timeout");
            return false;
            
        case VK_ERROR_OUT_OF_HOST_MEMORY:
        case VK_ERROR_OUT_OF_DEVICE_MEMORY:
            LOG_ERROR("Vulkan out of memory");
            // 触发内存回收
            return false;
            
        default:
            LOG_ERROR("Vulkan error: %d", result);
            return false;
    }
}
```

---

## 性能优化建议

### 命令缓冲重用

```cpp
// 命令缓冲重用模式
class CommandBufferPool {
    std::vector<VkCommandBuffer> available_;
    std::vector<VkCommandBuffer> inUse_;
    VkCommandPool pool_;
    
public:
    VkCommandBuffer acquire() {
        if (!available_.empty()) {
            VkCommandBuffer buf = available_.back();
            available_.pop_back();
            inUse_.push_back(buf);
            
            // 重置命令缓冲
            vkResetCommandBuffer(buf, VK_COMMAND_BUFFER_RESET_RELEASE_RESOURCES_BIT);
            return buf;
        }
        // 分配新的
        // ...
    }
    
    void release(VkCommandBuffer buf) {
        // 移回可用列表
        // ...
    }
};
```

---

## 线程安全

所有 Vulkan 后端操作都通过 `g_backendMutex` 互斥锁保护：

```cpp
static std::mutex g_backendMutex;

// 所有公共函数
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_createImage(...) {
    std::lock_guard<std::mutex> lock(g_backendMutex);
    // ... 操作受保护
}

// 所有静态辅助函数内部已加锁
static bool createImageInternal(...) {
    // 假设调用者已持有锁
    // ... 直接操作
}
```

---

## 相关文档

- [上下文管理](context.md) - Vulkan 上下文初始化
- [命令缓冲池](command-pool.md) - 命令缓冲管理
- [描述符池](descriptor-pool.md) - 描述符管理
