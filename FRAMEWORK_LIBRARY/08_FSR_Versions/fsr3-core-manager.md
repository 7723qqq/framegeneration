# FSR3 核心管理器

## 概述

`fsr3_core_manager.cpp` 实现了 FSR3 的核心管理功能，负责 FSR3 上采样器上下文的创建、销毁和调度。

**源码位置**: `src/main/cpp/fsr3_core_manager.cpp`

---

## 命名空间

```cpp
namespace framegen {
namespace fsr3 {
```

---

## 单例模式

```cpp
FSR3CoreManager* FSR3CoreManager::s_instance = nullptr;

FSR3CoreManager& FSR3CoreManager::GetInstance() {
    if (!s_instance) {
        s_instance = new FSR3CoreManager();
    }
    return *s_instance;
}
```

---

## 初始化流程

```cpp
bool FSR3CoreManager::Initialize(VkInstance instance, VkPhysicalDevice physicalDevice,
                                  VkDevice device, VkQueue graphicsQueue, VkCommandPool commandPool,
                                  const FSR3Config& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    // 验证参数
    if (instance == VK_NULL_HANDLE || physicalDevice == VK_NULL_HANDLE ||
        device == VK_NULL_HANDLE || graphicsQueue == VK_NULL_HANDLE ||
        commandPool == VK_NULL_HANDLE) {
        return false;
    }

    vkInstance_ = instance;
    vkPhysicalDevice_ = physicalDevice;
    vkDevice_ = device;
    vkQueue_ = graphicsQueue;
    vkCommandPool_ = commandPool;
    config_ = config;

    // 检查 Vulkan 版本
    if (deviceProps.apiVersion < VK_API_VERSION_1_2) {
        SetError("Vulkan API version is too low, requires at least 1.2");
        return false;
    }

    // 创建后端接口
    if (!CreateBackendInterface()) {
        return false;
    }

    // 创建 Scratch Buffer
    if (!CreateScratchBuffer()) {
        return false;
    }

    // 创建 FSR3 上下文
    if (!CreateFSR3Context()) {
        return false;
    }

    initialized_ = true;
    return true;
}
```

---

## 后端接口创建

```cpp
bool FSR3CoreManager::CreateBackendInterface() {
    // 获取 FidelityFX Scratch Memory 大小
    size_t backendSize = ffxGetScratchMemorySizeVK(vkPhysicalDevice_, FFX_FSR3_CONTEXT_COUNT);

    void* backendMemory = malloc(backendSize);
    memset(backendMemory, 0, backendSize);

    // 构建设备上下文
    VkDeviceContext deviceContext = {};
    deviceContext.vkDevice = vkDevice_;
    deviceContext.vkPhysicalDevice = vkPhysicalDevice_;
    deviceContext.vkDeviceProcAddr = vkGetDeviceProcAddr;

    FfxDevice ffxDevice = ffxGetDeviceVK(&deviceContext);

    // 获取 FFX 接口
    FfxErrorCode result = ffxGetInterfaceVK(
        &backendInterface_,
        ffxDevice,
        backendMemory,
        backendSize,
        FFX_FSR3_CONTEXT_COUNT
    );

    if (result != FFX_OK) {
        return false;
    }

    backendCreated_ = true;
    return true;
}
```

---

## FSR3 上下文创建

```cpp
bool FSR3CoreManager::CreateFSR3Context() {
    memset(&fsr3Desc_, 0, sizeof(fsr3Desc_));

    // 配置标志
    fsr3Desc_.flags = 0;

    if (config_.enableHDR) {
        fsr3Desc_.flags |= FFX_FSR3_ENABLE_HIGH_DYNAMIC_RANGE;
    }
    if (config_.displayResolutionMotionVectors) {
        fsr3Desc_.flags |= FFX_FSR3_ENABLE_DISPLAY_RESOLUTION_MOTION_VECTORS;
    }
    if (config_.motionVectorsJitterCancellation) {
        fsr3Desc_.flags |= FFX_FSR3_ENABLE_MOTION_VECTORS_JITTER_CANCELLATION;
    }
    if (config_.depthInverted) {
        fsr3Desc_.flags |= FFX_FSR3_ENABLE_DEPTH_INVERTED;
    }
    if (config_.depthInfinite) {
        fsr3Desc_.flags |= FFX_FSR3_ENABLE_DEPTH_INFINITE;
    }
    if (config_.enableAutoExposure) {
        fsr3Desc_.flags |= FFX_FSR3_ENABLE_AUTO_EXPOSURE;
    }
    if (!config_.enableFrameGeneration) {
        fsr3Desc_.flags |= FFX_FSR3_ENABLE_UPSCALING_ONLY;
    }

    // 设置分辨率
    fsr3Desc_.maxRenderSize.width = config_.renderWidth;
    fsr3Desc_.maxRenderSize.height = config_.renderHeight;
    fsr3Desc_.upscaleOutputSize.width = config_.displayWidth;
    fsr3Desc_.upscaleOutputSize.height = config_.displayHeight;
    fsr3Desc_.displaySize.width = config_.displayWidth;
    fsr3Desc_.displaySize.height = config_.displayHeight;

    // 设置后端接口
    fsr3Desc_.backendInterfaceUpscaling = backendInterface_;
    fsr3Desc_.backendInterfaceSharedResources = backendInterface_;
    fsr3Desc_.backendInterfaceFrameInterpolation = backendInterface_;

    // 创建上下文
    FfxErrorCode result = ffxFsr3ContextCreate(&fsr3Context_, &fsr3Desc_);

    if (result != FFX_OK) {
        return false;
    }

    contextCreated_ = true;
    return true;
}
```

---

## 清理流程

```cpp
void FSR3CoreManager::Cleanup() {
    std::lock_guard<std::mutex> lock(mutex_);

    if (!initialized_) {
        return;
    }

    vkQueueWaitIdle(vkQueue_);

    DestroyFSR3Context();
    DestroyScratchBuffer();
    DestroyBackendInterface();

    initialized_ = false;
}

void FSR3CoreManager::DestroyFSR3Context() {
    if (contextCreated_) {
        ffxFsr3ContextDestroy(&fsr3Context_);
        contextCreated_ = false;
    }
}
```

---

## 分辨率更新

```cpp
bool FSR3CoreManager::UpdateResolution(uint32_t renderWidth, uint32_t renderHeight,
                                        uint32_t displayWidth, uint32_t displayHeight) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (config_.renderWidth == renderWidth && config_.renderHeight == renderHeight &&
        config_.displayWidth == displayWidth && config_.displayHeight == displayHeight) {
        return true;
    }

    config_.renderWidth = renderWidth;
    config_.renderHeight = renderHeight;
    config_.displayWidth = displayWidth;
    config_.displayHeight = displayHeight;

    DestroyFSR3Context();

    fsr3Desc_.maxRenderSize.width = renderWidth;
    fsr3Desc_.maxRenderSize.height = renderHeight;
    fsr3Desc_.upscaleOutputSize.width = displayWidth;
    fsr3Desc_.upscaleOutputSize.height = displayHeight;

    if (!CreateFSR3Context()) {
        return false;
    }

    ResetHistory();
    return true;
}
```

---

## 抖动计算

```cpp
void FSR3CoreManager::GetJitterOffset(float& jitterX, float& jitterY) {
    // Halton 序列计算抖动偏移
    // frameId_ % 14 获取当前帧的抖动相位
}
```

---

## 统计信息

```cpp
struct FSR3Stats {
    uint64_t totalFrames = 0;
    uint64_t upscaledFrames = 0;
    uint64_t interpolatedFrames = 0;
    float averageFrameTimeMs = 0.0f;
    float lastFrameTimeMs = 0.0f;
    bool contextCreated = false;
    bool frameGenerationSupported = false;
};
```

---

## 配置结构

```cpp
struct FSR3Config {
    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t displayWidth;
    uint32_t displayHeight;
    bool enableFrameGeneration;
    bool enableHDR;
    bool displayResolutionMotionVectors;
    bool motionVectorsJitterCancellation;
    bool depthInverted;
    bool depthInfinite;
    bool enableAutoExposure;
    bool enableDebugChecking;
};
```

---

## 初始化流程图

```
Initialize()
    │
    ├── 验证 Vulkan handles
    │
    ├── CreateBackendInterface()
    │       │
    │       └── ffxGetInterfaceVK()
    │
    ├── CreateScratchBuffer()
    │       │
    │       └── malloc(FFX_FSR3_CONTEXT_SIZE)
    │
    └── CreateFSR3Context()
            │
            ├── 配置 fsr3Desc_ 标志
            ├── 设置分辨率
            └── ffxFsr3ContextCreate()
```

---

## 相关文档

- [FSR3 帧生成概述](fsr3-framegen.md)
- [FSR3 调度实现](fsr3-dispatch-impl.md)
- [Vulkan 后端实现](../06_Vulkan_Backend/vulkan-backend-impl.md)
