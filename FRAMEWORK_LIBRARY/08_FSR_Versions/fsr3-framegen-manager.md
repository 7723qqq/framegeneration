# FSR3 帧生成管理器

## 概述

`fsr3_frame_generation_manager.cpp` 实现了 FSR3 帧生成的核心管理功能，包括光流计算、帧插值和资源管理。

**源码位置**: `src/main/cpp/fsr3_frame_generation_manager.cpp`

---

## 初始化

```cpp
bool FrameGenerationManager::initialize(VulkanDevice* device, const CustomFrameGenConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!device) {
        LOG_ERROR("Vulkan device is null");
        return false;
    }

    device_ = device;
    config_ = config;

    LOG_INFO("[OK] FSR3 Frame Generation Manager initialized");
    LOG_INFO("  Render resolution: %dx%d", config.renderWidth, config.renderHeight);
    LOG_INFO("  Display resolution: %dx%d", config.displayWidth, config.displayHeight);
    LOG_INFO("  Optical flow: %s", config.enableOpticalFlow ? "enabled" : "disabled");
}
```

---

## 资源创建

### 光流图像

```cpp
    uint32_t flowWidth = config.renderWidth / 4;
    uint32_t flowHeight = config.renderHeight / 4;

    if (!VulkanDevice::createImage(
            device_,
            flowWidth, flowHeight,
            VK_FORMAT_R16G16_SFLOAT,
            VK_IMAGE_USAGE_STORAGE_BIT,
            &resources_.opticalFlowImage,
            &resources_.opticalFlowMemory,
            &resources_.opticalFlowView)) {
        return false;
    }
```

### 置信度图像

```cpp
    if (!VulkanDevice::createImage(
            device_,
            flowWidth, flowHeight,
            VK_FORMAT_R16_SFLOAT,
            VK_IMAGE_USAGE_STORAGE_BIT,
            &resources_.confidenceImage,
            &resources_.confidenceMemory,
            &resources_.confidenceView)) {
        return false;
    }
```

### 生成帧图像

```cpp
    if (!VulkanDevice::createImage(
            device_,
            config.displayWidth, config.displayHeight,
            VK_FORMAT_R16G16B16A16_SFLOAT,
            VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT,
            &resources_.generatedFrameImage,
            &resources_.generatedFrameMemory,
            &resources_.generatedFrameView)) {
        return false;
    }
```

### 上一帧图像

```cpp
    if (!VulkanDevice::createImage(
            device_,
            config.renderWidth, config.renderHeight,
            VK_FORMAT_R16G16B16A16_SFLOAT,
            VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT,
            &resources_.previousFrameImage,
            &resources_.previousFrameMemory,
            &resources_.previousFrameView)) {
        return false;
    }
```

---

## 管线创建

```cpp
    if (!createOpticalFlowPipeline()) {
        return false;
    }

    if (!createFrameInterpolationPipeline()) {
        return false;
    }

    if (!createDescriptorSet()) {
        return false;
    }

    if (!createCommandBuffer()) {
        return false;
    }

    initialized_ = true;
    return true;
```

---

## 清理

```cpp
void FrameGenerationManager::cleanup() {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!device_) {
        return;
    }

    if (resources_.opticalFlowPipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(device_->device, resources_.opticalFlowPipeline, nullptr);
        resources_.opticalFlowPipeline = VK_NULL_HANDLE;
    }

    if (resources_.frameInterpolationPipeline != VK_NULL_HANDLE) {
        vkDestroyPipeline(device_->device, resources_.frameInterpolationPipeline, nullptr);
        resources_.frameInterpolationPipeline = VK_NULL_HANDLE;
    }

    if (resources_.pipelineLayout != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(device_->device, resources_.pipelineLayout, nullptr);
        resources_.pipelineLayout = VK_NULL_HANDLE;
    }

    if (resources_.descriptorSetLayout != VK_NULL_HANDLE) {
        vkDestroyDescriptorSetLayout(device_->device, resources_.descriptorSetLayout, nullptr);
        resources_.descriptorSetLayout = VK_NULL_HANDLE;
    }

    if (resources_.descriptorPool != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_->device, resources_.descriptorPool, nullptr);
        resources_.descriptorPool = VK_NULL_HANDLE;
    }
}
```

---

## 资源结构

```cpp
struct FrameGenResources {
    VkImage opticalFlowImage;
    VkDeviceMemory opticalFlowMemory;
    VkImageView opticalFlowView;

    VkImage confidenceImage;
    VkDeviceMemory confidenceMemory;
    VkImageView confidenceView;

    VkImage generatedFrameImage;
    VkDeviceMemory generatedFrameMemory;
    VkImageView generatedFrameView;

    VkImage previousFrameImage;
    VkDeviceMemory previousFrameMemory;
    VkImageView previousFrameView;

    VkPipeline opticalFlowPipeline;
    VkPipeline frameInterpolationPipeline;
    VkPipelineLayout pipelineLayout;
    VkDescriptorSetLayout descriptorSetLayout;
    VkDescriptorPool descriptorPool;
    VkCommandPool commandPool;
    VkCommandBuffer commandBuffer;
};
```

---

## 配置结构

```cpp
struct CustomFrameGenConfig {
    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t displayWidth;
    uint32_t displayHeight;
    bool enableOpticalFlow;
    bool enableFrameInterpolation;
    float jitterX;
    float jitterY;
};
```

---

## 常量

```cpp
static constexpr uint64_t FRAMEGEN_FENCE_TIMEOUT = 5000000000ULL;  // 5秒超时
```

---

## 使用示例

```cpp
// 创建配置
CustomFrameGenConfig config{};
config.renderWidth = 960;
config.renderHeight = 540;
config.displayWidth = 1920;
config.displayHeight = 1080;
config.enableOpticalFlow = true;
config.enableFrameInterpolation = true;
config.jitterX = 0.0f;
config.jitterY = 0.0f;

// 创建管理器
FrameGenerationManager frameGenManager;

// 初始化
if (!frameGenManager.initialize(vulkanDevice, config)) {
    // 处理错误
}

// 执行帧生成
// ...

// 清理
frameGenManager.cleanup();
```

---

## 相关文档

- [FSR3 帧生成概述](fsr3-framegen.md)
- [异步帧同步](../11_Sync_Threading/frame-sync.md)
- [光流计算](../08_FSR_Versions/fsr3-dispatch-impl.md)
