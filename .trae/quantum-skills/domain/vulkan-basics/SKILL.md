---
name: "vulkan-basics"
description: "原子技能：Vulkan 开发核心要点。包含句柄管理、同步原语、错误处理、资源生命周期。适用于 Vulkan 图形开发。"
---

# Vulkan 开发核心要点

这是量子技能中的"Vulkan 开发基础"原子能力，专注于 Vulkan 特定的最佳实践。

## 核心原则

### 1. Vulkan 关键概念

```
Vulkan 开发四要素：
┌─────────────────────────────────────┐
│ 句柄管理  - VK_NULL_HANDLE 意识      │
├─────────────────────────────────────┤
│ 同步机制  - 正确使用同步原语         │
├─────────────────────────────────────┤
│ 资源生命周期 - 创建→使用→销毁      │
├─────────────────────────────────────┤
│ 错误处理  - VK_CHECKRESULT 模式     │
└─────────────────────────────────────┘
```

### 2. Vulkan 与 C++ 的差异

```cpp
// Vulkan 需要特别注意的点：

// 1. VK_NULL_HANDLE vs nullptr
VkDevice device = VK_NULL_HANDLE;     // Vulkan 句柄空值
void* ptr = nullptr;                    // C++ 指针空值

// 2. 所有函数返回 VkResult
VkResult result = vkCreateDevice(...);
if (result != VK_SUCCESS) {
    // 处理错误
}

// 3. 结构体需要设置 sType
VkInstanceCreateInfo info{};
info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;  // 必须设置

// 4. 结构体链（pNext 扩展）
VkApplicationInfo appInfo{};
VkInstanceCreateInfo instanceInfo{};
instanceInfo.pNext = &appInfo;  // 结构体链
```

## 句柄管理

### 1. 句柄初始化

```cpp
// ✅ 正确：所有 Vulkan 句柄初始化为 VK_NULL_HANDLE
class VulkanBackend {
private:
    VkInstance instance_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkQueue graphicsQueue_ = VK_NULL_HANDLE;
    
public:
    VulkanBackend() {
        // 构造函数中显式初始化
        instance_ = VK_NULL_HANDLE;
    }
};
```

### 2. 句柄检查

```cpp
// ✅ 检查句柄有效性
bool VulkanBackend::isValid() const {
    return instance_ != VK_NULL_HANDLE &&
           physicalDevice_ != VK_NULL_HANDLE &&
           device_ != VK_NULL_HANDLE;
}

// ✅ 在使用前检查
void VulkanBackend::createBuffer() {
    if (device_ == VK_NULL_HANDLE) {
        logError("Device not created");
        return false;
    }
    
    VkBufferCreateInfo info{};
    // ... 配置
    
    return vkCreateBuffer(device_, &info, nullptr, &buffer_) == VK_SUCCESS;
}
```

### 3. 句柄销毁

```cpp
// ✅ 销毁顺序（反向创建顺序）
void VulkanBackend::cleanup() {
    // 1. 等待设备空闲
    if (device_ != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device_);
    }
    
    // 2. 销毁命令池（会级联销毁命令缓冲）
    if (commandPool_ != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device_, commandPool_, nullptr);
        commandPool_ = VK_NULL_HANDLE;
    }
    
    // 3. 销毁设备
    if (device_ != VK_NULL_HANDLE) {
        vkDestroyDevice(device_, nullptr);
        device_ = VK_NULL_HANDLE;
    }
    
    // 4. 销毁实例（最后）
    if (instance_ != VK_NULL_HANDLE) {
        vkDestroyInstance(instance_, nullptr);
        instance_ = VK_NULL_HANDLE;
    }
}
```

## 同步机制

### 1. 基本同步模式

```cpp
// ✅ Fence：CPU-GPU 同步
VkFence fence;
vkCreateFence(device_, &fenceInfo, nullptr, &fence);

// 提交命令
vkQueueSubmit(graphicsQueue_, 1, &submitInfo, fence);

// CPU 等待
vkWaitForFences(device_, 1, &fence, VK_TRUE, UINT64_MAX);

// 重置 fence（重复使用前）
vkResetFences(device_, 1, &fence);

// ✅ Semaphore：GPU-GPU 同步
VkSemaphore semaphore;
vkCreateSemaphore(device_, &semaphoreInfo, nullptr, &semaphore);

// 渲染完成信号
submitInfo.pSignalSemaphores = &semaphore;

// 呈现等待信号
presentInfo.pWaitSemaphores = &semaphore;
```

### 2. Timeline Semaphore（Vulkan 1.2+）

```cpp
// ✅ 推荐的现代同步方式
VkSemaphoreTypeCreateInfo timelineInfo{};
timelineInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
timelineInfo.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;

VkSemaphoreCreateInfo semaphoreInfo{};
semaphoreInfo.pNext = &timelineInfo;

VkSemaphore timelineSemaphore;
vkCreateSemaphore(device_, &semaphoreInfo, nullptr, &timelineSemaphore);

// 信号
VkSemaphoreSignalInfo signalInfo{};
signalInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO;
signalInfo.semaphore = timelineSemaphore;
signalInfo.value = 1;
vkSignalSemaphore(device_, &signalInfo);

// 等待
VkSemaphoreWaitInfo waitInfo{};
waitInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
waitInfo.semaphoreCount = 1;
waitInfo.pSemaphores = &timelineSemaphore;
waitInfo.pValues = &expectedValue;
vkWaitSemaphores(device_, &waitInfo, UINT64_MAX);
```

### 3. 资源屏障

```cpp
// ✅ 内存屏障
VkMemoryBarrier barrier{};
barrier.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER;
barrier.srcAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT;
barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

vkCmdPipelineBarrier(
    commandBuffer,
    VK_PIPELINE_STAGE_VERTEX_INPUT_SHADER,
    VK_PIPELINE_STAGE_FRAGMENT_SHADER,
    0,
    1, &barrier,
    0, nullptr,
    0, nullptr
);

// ✅ 图像布局转换
VkImageMemoryBarrier imageBarrier{};
imageBarrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
imageBarrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
imageBarrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
imageBarrier.image = image;
imageBarrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

vkCmdPipelineBarrier(
    commandBuffer,
    VK_PIPELINE_STAGE_TOP_OF_PIPE,
    VK_PIPELINE_STAGE_FRAGMENT_SHADER,
    0,
    0, nullptr,
    0, nullptr,
    1, &imageBarrier
);
```

## 资源生命周期

### 1. Buffer 创建和销毁

```cpp
// ✅ 创建
bool createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer* pBuffer, VkDeviceMemory* pMemory) {
    // 创建 Buffer
    VkBufferCreateInfo bufferInfo{};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    
    if (vkCreateBuffer(device_, &bufferInfo, nullptr, pBuffer) != VK_SUCCESS) {
        logError("Failed to create buffer");
        return false;
    }
    
    // 分配内存
    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(device_, *pBuffer, &memRequirements);
    
    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = findMemoryType(
        memRequirements.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );
    
    if (vkAllocateMemory(device_, &allocInfo, nullptr, pMemory) != VK_SUCCESS) {
        logError("Failed to allocate buffer memory");
        vkDestroyBuffer(device_, *pBuffer, nullptr);
        *pBuffer = VK_NULL_HANDLE;
        return false;
    }
    
    // 绑定
    if (vkBindBufferMemory(device_, *pBuffer, *pMemory, 0) != VK_SUCCESS) {
        logError("Failed to bind buffer memory");
        vkFreeMemory(device_, *pMemory, nullptr);
        vkDestroyBuffer(device_, *pBuffer, nullptr);
        *pBuffer = VK_NULL_HANDLE;
        *pMemory = VK_NULL_HANDLE;
        return false;
    }
    
    return true;
}

// ✅ 销毁
void destroyBuffer(VkBuffer buffer, VkDeviceMemory memory) {
    if (buffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, buffer, nullptr);
        buffer = VK_NULL_HANDLE;
    }
    
    if (memory != VK_NULL_HANDLE) {
        vkFreeMemory(device_, memory, nullptr);
        memory = VK_NULL_HANDLE;
    }
}
```

### 2. 图像创建和销毁

```cpp
// ✅ 创建
bool createImage(
    uint32_t width, uint32_t height, VkFormat format,
    VkImageTiling tiling, VkImageUsageFlags usage,
    VkImage* pImage, VkDeviceMemory* pMemory
) {
    VkImageCreateInfo imageInfo{};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = format;
    imageInfo.tiling = tiling;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = usage;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    
    if (vkCreateImage(device_, &imageInfo, nullptr, pImage) != VK_SUCCESS) {
        return false;
    }
    
    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(device_, *pImage, &memRequirements);
    
    VkMemoryAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = findMemoryType(
        memRequirements.memoryTypeBits,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
    );
    
    if (vkAllocateMemory(device_, &allocInfo, nullptr, pMemory) != VK_SUCCESS) {
        vkDestroyImage(device_, *pImage, nullptr);
        *pImage = VK_NULL_HANDLE;
        return false;
    }
    
    vkBindImageMemory(device_, *pImage, *pMemory, 0);
    return true;
}

// ✅ 销毁
void destroyImage(VkImage image, VkDeviceMemory memory) {
    if (image != VK_NULL_HANDLE) {
        vkDestroyImage(device_, image, nullptr);
        image = VK_NULL_HANDLE;
    }
    
    if (memory != VK_NULL_HANDLE) {
        vkFreeMemory(device_, memory, nullptr);
        memory = VK_NULL_HANDLE;
    }
}
```

### 3. 命令缓冲管理

```cpp
class CommandBuffer {
public:
    bool initialize(VkDevice device, VkCommandPool pool) {
        device_ = device;
        commandPool_ = pool;
        
        VkCommandBufferAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = commandPool_;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = 1;
        
        return vkAllocateCommandBuffers(device_, &allocInfo, &commandBuffer_) == VK_SUCCESS;
    }
    
    bool begin() {
        if (commandBuffer_ == VK_NULL_HANDLE) {
            return false;
        }
        
        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        
        return vkBeginCommandBuffer(commandBuffer_, &beginInfo) == VK_SUCCESS;
    }
    
    bool end() {
        if (commandBuffer_ == VK_NULL_HANDLE) {
            return false;
        }
        
        return vkEndCommandBuffer(commandBuffer_) == VK_SUCCESS;
    }
    
    bool submit(VkQueue queue) {
        if (commandBuffer_ == VK_NULL_HANDLE) {
            return false;
        }
        
        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &commandBuffer_;
        
        return vkQueueSubmit(queue, 1, &submitInfo, VK_NULL_HANDLE) == VK_SUCCESS;
    }
    
    void cleanup() {
        if (commandBuffer_ != VK_NULL_HANDLE) {
            vkFreeCommandBuffers(device_, commandPool_, 1, &commandBuffer_);
            commandBuffer_ = VK_NULL_HANDLE;
        }
    }
    
private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkCommandBuffer commandBuffer_ = VK_NULL_HANDLE;
};
```

## 错误处理

### 1. VK_CHECKRESULT 宏

```cpp
// ✅ 标准错误检查宏
#define VK_CHECKRESULT(call) \
    do { \
        VkResult result = call; \
        if (result != VK_SUCCESS) { \
            std::cerr << "Vulkan error: " << result << " at " << __FILE__ << ":" << __LINE__ << std::endl; \
            return false; \
        } \
    } while(0)

// ✅ 使用示例
bool createDevice() {
    VK_CHECKRESULT(vkCreateDevice(physicalDevice_, &deviceInfo, nullptr, &device_));
    return true;
}
```

### 2. Result 字符串转换

```cpp
// ✅ VkResult 到字符串
const char* vkResultToString(VkResult result) {
    switch (result) {
        case VK_SUCCESS: return "Success";
        case VK_NOT_READY: return "Not ready";
        case VK_TIMEOUT: return "Timeout";
        case VK_EVENT_SET: return "Event set";
        case VK_EVENT_RESET: return "Event reset";
        case VK_INCOMPLETE: return "Incomplete";
        case VK_ERROR_OUT_OF_HOST_MEMORY: return "Out of host memory";
        case VK_ERROR_OUT_OF_DEVICE_MEMORY: return "Out of device memory";
        case VK_ERROR_INITIALIZATION_FAILED: return "Initialization failed";
        case VK_ERROR_DEVICE_LOST: return "Device lost";
        case VK_ERROR_MEMORY_MAP_FAILED: return "Memory map failed";
        case VK_ERROR_LAYER_NOT_PRESENT: return "Layer not present";
        case VK_ERROR_EXTENSION_NOT_PRESENT: return "Extension not present";
        case VK_ERROR_FEATURE_NOT_PRESENT: return "Feature not present";
        case VK_ERROR_INCOMPATIBLE_DRIVER: return "Incompatible driver";
        default: return "Unknown error";
    }
}
```

### 3. 错误恢复策略

```cpp
class VulkanBackend {
public:
    enum class State {
        Uninitialized,
        Initialized,
        DeviceLost,
        Error
    };
    
    bool initialize() {
        if (state_ == State::Initialized) {
            return true;
        }
        
        if (state_ == State::DeviceLost) {
            // 尝试恢复
            if (!recover()) {
                return false;
            }
        }
        
        if (!createInstance()) return false;
        if (!pickPhysicalDevice()) return false;
        if (!createDevice()) return false;
        
        state_ = State::Initialized;
        return true;
    }
    
    void checkDeviceLost() {
        if (state_ != State::Initialized) {
            return;
        }
        
        VkResult result = vkDeviceWaitIdle(device_);
        if (result == VK_ERROR_DEVICE_LOST) {
            logError("Device lost");
            state_ = State::DeviceLost;
        }
    }
    
private:
    bool recover() {
        logInfo("Attempting to recover from device lost");
        
        // 清理旧资源
        cleanup();
        
        // 重新初始化
        if (!pickPhysicalDevice()) {
            return false;
        }
        
        if (!createDevice()) {
            return false;
        }
        
        state_ = State::Initialized;
        return true;
    }
    
    State state_ = State::Uninitialized;
};
```

## 常见错误与避免

### ❌ 错误 1：未检查 VKResult

```cpp
// ❌ 错误：忽略返回值
vkCreateBuffer(device_, &info, nullptr, &buffer);

// ✅ 正确：检查返回值
VkResult result = vkCreateBuffer(device_, &info, nullptr, &buffer);
if (result != VK_SUCCESS) {
    logError("Failed to create buffer: {}", vkResultToString(result));
    return false;
}
```

### ❌ 错误 2：销毁顺序错误

```cpp
// ❌ 错误：在设备销毁后销毁子资源
vkDestroyDevice(device_, nullptr);  // 设备销毁
vkDestroyBuffer(device_, buffer, nullptr);  // ❌ 设备已销毁

// ✅ 正确：先销毁子资源，再销毁设备
vkDestroyBuffer(device_, buffer, nullptr);  // 先销毁 buffer
vkDestroyDevice(device_, nullptr);  // 再销毁 device
```

### ❌ 错误 3：忘记设置 sType

```cpp
// ❌ 错误：忘记设置 sType
VkInstanceCreateInfo info{};
info.pApplicationInfo = &appInfo;  // ❌ 忘记 sType

// ✅ 正确：总是设置 sType
VkInstanceCreateInfo info{};
info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;  // 必须
info.pApplicationInfo = &appInfo;
```

### ❌ 错误 4：内存泄漏

```cpp
// ❌ 错误：多个失败路径未清理
bool createResources() {
    if (vkCreateBuffer(...) != VK_SUCCESS) return false;  // 无泄漏
    
    if (vkAllocateMemory(...) != VK_SUCCESS) {
        vkDestroyBuffer(...);  // 清理 buffer
        return false;
    }
    
    return true;
}

// ✅ 正确：使用 RAII 或所有路径清理
class Buffer {
public:
    bool create() {
        return createBuffer(...) && allocateMemory(...);
    }
    
    ~Buffer() {
        if (buffer_ != VK_NULL_HANDLE) {
            vkDestroyBuffer(device_, buffer_, nullptr);
        }
        if (memory_ != VK_NULL_HANDLE) {
            vkFreeMemory(device_, memory_, nullptr);
        }
    }
};
```

### ❌ 错误 5：同步不当

```cpp
// ❌ 错误：未等待操作完成
vkQueueSubmit(queue, 1, &submitInfo, VK_NULL_HANDLE);  // 无 fence
vkDestroyBuffer(device_, buffer, nullptr);  // ❌ 可能还在使用

// ✅ 正确：使用同步
VkFence fence;
vkCreateFence(device_, &fenceInfo, nullptr, &fence);
vkQueueSubmit(queue, 1, &submitInfo, fence);
vkWaitForFences(device_, 1, &fence, VK_TRUE, UINT64_MAX);
vkDestroyFence(device_, fence, nullptr);
vkDestroyBuffer(device_, buffer, nullptr);  // 现在可以安全销毁
```

## 验证清单

Vulkan 开发后，检查：

- [ ] 所有句柄初始化为 VK_NULL_HANDLE？
- [ ] 所有 vkCreate* 调用检查了返回值？
- [ ] 销毁顺序正确（反向创建顺序）？
- [ ] 所有结构体设置了 sType？
- [ ] 图像使用了正确的布局转换？
- [ ] 命令缓冲正确 begin/end？
- [ ] 提交命令前等待设备空闲？
- [ ] 资源未使用前未销毁？
- [ ] 使用了适当的同步原语？
- [ ] 错误消息包含 VkResult 字符串？

## 应用场景

### 场景 1：完整的 Vulkan 初始化

```cpp
class VulkanContext {
public:
    bool initialize() {
        if (!createInstance()) return false;
        if (!enumeratePhysicalDevices()) return false;
        if (!createDevice()) return false;
        if (!createCommandPool()) return false;
        if (!getQueues()) return false;
        
        return true;
    }
    
    void shutdown() {
        if (device_ != VK_NULL_HANDLE) {
            vkDeviceWaitIdle(device_);
        }
        
        if (commandPool_ != VK_NULL_HANDLE) {
            vkDestroyCommandPool(device_, commandPool_, nullptr);
        }
        
        if (device_ != VK_NULL_HANDLE) {
            vkDestroyDevice(device_, nullptr);
        }
        
        if (instance_ != VK_NULL_HANDLE) {
            vkDestroyInstance(instance_, nullptr);
        }
    }
    
private:
    bool createInstance() {
        VkApplicationInfo appInfo{};
        appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        appInfo.pApplicationName = "FSR4";
        appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
        appInfo.pEngineName = "FSR4 Engine";
        appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
        appInfo.apiVersion = VK_API_VERSION_1_2;
        
        VkInstanceCreateInfo instanceInfo{};
        instanceInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        instanceInfo.pApplicationInfo = &appInfo;
        
        uint32_t glfwExtensionCount = 0;
        const char** glfwExtensions = glfwGetRequiredInstanceExtensions(&glfwExtensionCount);
        instanceInfo.enabledExtensionCount = glfwExtensionCount;
        instanceInfo.ppEnabledExtensionNames = glfwExtensions;
        
        VkResult result = vkCreateInstance(&instanceInfo, nullptr, &instance_);
        if (result != VK_SUCCESS) {
            std::cerr << "Failed to create instance: " << vkResultToString(result) << std::endl;
            return false;
        }
        
        return true;
    }
    
    bool enumeratePhysicalDevices() {
        uint32_t deviceCount = 0;
        if (vkEnumeratePhysicalDevices(instance_, &deviceCount, nullptr) != VK_SUCCESS) {
            return false;
        }
        
        if (deviceCount == 0) {
            std::cerr << "Failed to find GPUs with Vulkan support" << std::endl;
            return false;
        }
        
        std::vector<VkPhysicalDevice> devices(deviceCount);
        vkEnumeratePhysicalDevices(instance_, &deviceCount, devices.data());
        
        physicalDevice_ = devices[0];  // 选择第一个设备
        return true;
    }
    
    bool createDevice() {
        VkPhysicalDeviceFeatures features{};
        vkGetPhysicalDeviceFeatures(physicalDevice_, &features);
        
        uint32_t queueFamilyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice_, &queueFamilyCount, nullptr);
        
        std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice_, &queueFamilyCount, queueFamilies.data());
        
        int graphicsFamily = -1;
        for (uint32_t i = 0; i < queueFamilyCount; i++) {
            if (queueFamilies[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
                graphicsFamily = i;
                break;
            }
        }
        
        float queuePriority = 1.0f;
        VkDeviceQueueCreateInfo queueInfo{};
        queueInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        queueInfo.queueFamilyIndex = graphicsFamily;
        queueInfo.queueCount = 1;
        queueInfo.pQueuePriorities = &queuePriority;
        
        VkDeviceCreateInfo deviceInfo{};
        deviceInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        deviceInfo.queueCreateInfoCount = 1;
        deviceInfo.pQueueCreateInfos = &queueInfo;
        deviceInfo.pEnabledFeatures = &features;
        
        VkResult result = vkCreateDevice(physicalDevice_, &deviceInfo, nullptr, &device_);
        if (result != VK_SUCCESS) {
            return false;
        }
        
        graphicsQueueFamily_ = graphicsFamily;
        return true;
    }
    
    bool createCommandPool() {
        VkCommandPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolInfo.queueFamilyIndex = graphicsQueueFamily_;
        
        return vkCreateCommandPool(device_, &poolInfo, nullptr, &commandPool_) == VK_SUCCESS;
    }
    
    bool getQueues() {
        vkGetDeviceQueue(device_, graphicsQueueFamily_, 0, &graphicsQueue_);
        return true;
    }
    
    VkInstance instance_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    VkQueue graphicsQueue_ = VK_NULL_HANDLE;
    uint32_t graphicsQueueFamily_ = 0;
};
```

## 进阶主题

### 1. Vulkan Validation Layers

```cpp
// ✅ 启用验证层
const std::vector<const char*> validationLayers = {
    "VK_LAYER_KHRONOS_validation"
};

bool checkValidationLayerSupport() {
    uint32_t layerCount;
    vkEnumerateInstanceLayerProperties(&layerCount, nullptr);
    
    std::vector<VkLayerProperties> availableLayers(layerCount);
    vkEnumerateInstanceLayerProperties(&layerCount, availableLayers.data());
    
    for (const char* layerName : validationLayers) {
        bool layerFound = false;
        for (const auto& layerProperties : availableLayers) {
            if (strcmp(layerName, layerProperties.layerName) == 0) {
                layerFound = true;
                break;
            }
        }
        if (!layerFound) {
            return false;
        }
    }
    
    return true;
}
```

### 2. Vulkan 扩展查询

```cpp
// ✅ 查询可用扩展
bool queryExtensions() {
    uint32_t extensionCount = 0;
    vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, nullptr);
    
    std::vector<VkExtensionProperties> extensions(extensionCount);
    vkEnumerateInstanceExtensionProperties(nullptr, &extensionCount, extensions.data());
    
    std::cout << "Available extensions:\n";
    for (const auto& extension : extensions) {
        std::cout << "\t" << extension.extensionName << "\n";
    }
    
    return true;
}
```

### 3. Vulkan 内存对齐

```cpp
// ✅ 正确的内存对齐
struct UniformBufferObject {
    glm::mat4 model;
    glm::mat4 view;
    glm::mat4 proj;
};

// 确保对齐
static_assert(sizeof(UniformBufferObject) % 16 == 0, 
    "UniformBufferObject must be aligned to 16 bytes");

// 使用 alignas
alignas(16) struct AlignedUniformBuffer {
    glm::mat4 model;
    glm::mat4 view;
    glm::mat4 proj;
};
```

## 总结

Vulkan 开发的关键要点：

1. **句柄管理** - 初始化为 VK_NULL_HANDLE，使用前检查，正确的销毁顺序
2. **错误处理** - 总是检查 VkResult，使用 VK_CHECKRESULT 宏
3. **同步机制** - 使用 Fence/Semaphore，避免数据竞争
4. **资源生命周期** - 创建→绑定→使用→销毁，遵循 RAII
5. **结构体设置** - 总是设置 sType，正确使用 pNext 链
6. **内存管理** - 正确的内存类型选择，对齐要求
7. **验证层** - 开发时启用验证层
8. **最佳实践** - 等待设备空闲后再销毁，使用现代 API

这就是"量子技能"的原子能力之一：Vulkan 开发核心要点。
