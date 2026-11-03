# FSR3 上下文

## 概述

`fsr3_context.cpp` 实现了 FSR3 上采样的核心上下文管理，包括上采样器上下文创建、调度和资源管理。

**源码位置**: `src/main/cpp/fsr3_context.cpp`

---

## 命名空间

```cpp
namespace fsr3 {
```

---

## 初始化

```cpp
bool FSR3Context::initialize(const ContextConfig& config, VkDevice device,
                              VkPhysicalDevice physicalDevice, VkQueue queue) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (initialized_.load(std::memory_order_acquire)) {
        return true;
    }

    config_ = config;
    device_ = device;
    physicalDevice_ = physicalDevice;
    queue_ = queue;

    if (!createUpscalerContext()) {
        return false;
    }

    initialized_.store(true, std::memory_order_release);
    return true;
}
```

---

## 上采样器上下文创建

```cpp
bool FSR3Context::createUpscalerContext() {
    FfxFsr3UpscalerContextDescription desc{};
    desc.flags = 0;

    if (config_.enableDepthInverted) {
        desc.flags |= FFX_FSR3UPSCALER_ENABLE_DEPTH_INVERTED;
    }
    if (config_.enableDepthInfinite) {
        desc.flags |= FFX_FSR3UPSCALER_ENABLE_DEPTH_INFINITE;
    }
    if (config_.enableAutoExposure) {
        desc.flags |= FFX_FSR3UPSCALER_ENABLE_AUTO_EXPOSURE;
    }
    if (config_.enableHDR) {
        desc.flags |= FFX_FSR3UPSCALER_ENABLE_HIGH_DYNAMIC_RANGE;
    }

    desc.maxRenderSize.width = config_.renderWidth;
    desc.maxRenderSize.height = config_.renderHeight;
    desc.displaySize.width = config_.displayWidth;
    desc.displaySize.height = config_.displayHeight;

    FfxErrorCode result = ffxFsr3UpscalerContextCreate(&upscalerContext_, &desc);
    return result == FFX_OK;
}
```

---

## 调度

```cpp
bool FSR3Context::dispatch(const FrameData& frameData, VkCommandBuffer cmd) {
    if (!initialized_.load(std::memory_order_acquire)) {
        return false;
    }

    FfxFsr3UpscalerDispatchDescription dispatchDesc{};
    dispatchDesc.commandList = cmd;

    dispatchDesc.color = createFfxResource(frameData.colorImage, VK_FORMAT_R8G8B8A8_UNORM, ...);
    dispatchDesc.depth = createFfxResource(frameData.depthImage, frameData.depthFormat, ...);
    dispatchDesc.motionVectors = createFfxResource(frameData.motionVectorImage, ...);
    dispatchDesc.reactive = createFfxResource(frameData.reactiveMaskImage, ...);
    dispatchDesc.output = createFfxResource(frameData.outputImage, ...);

    dispatchDesc.jitterOffset.x = frameData.jitterX;
    dispatchDesc.jitterOffset.y = frameData.jitterY;
    dispatchDesc.renderSize.width = configSnapshot.renderWidth;
    dispatchDesc.renderSize.height = configSnapshot.renderHeight;
    dispatchDesc.reset = frameData.resetHistory;
    dispatchDesc.frameTimeDelta = frameData.deltaTime * 1000.0f;
    dispatchDesc.enableSharpening = configSnapshot.sharpness > 0.0f;
    dispatchDesc.sharpness = configSnapshot.sharpness;

    FfxErrorCode result = ffxFsr3UpscalerContextDispatch(&upscalerContext_, &dispatchDesc);
    return result == FFX_OK;
}
```

---

## 格式转换

```cpp
static FfxSurfaceFormat VulkanFormatToFFX(VkFormat format) {
    if (format == VK_FORMAT_R8G8B8A8_UNORM || format == VK_FORMAT_B8G8R8A8_UNORM) {
        return FFX_SURFACE_FORMAT_R8G8B8A8_UNORM;
    } else if (format == VK_FORMAT_R16G16_SFLOAT) {
        return FFX_SURFACE_FORMAT_R16G16_FLOAT;
    } else if (format == VK_FORMAT_R16G16B16A16_SFLOAT) {
        return FFX_SURFACE_FORMAT_R16G16B16A16_FLOAT;
    } else if (format == VK_FORMAT_D32_SFLOAT) {
        return FFX_SURFACE_FORMAT_R32_FLOAT;
    }
    // ...
}
```

---

## 质量模式与渲染分辨率

```cpp
std::pair<uint32_t, uint32_t> getRenderResolutionForQuality(
    uint32_t displayWidth, uint32_t displayHeight, QualityMode mode) {

    float scale = 1.0f;
    switch (mode) {
        case QualityMode::Native:      scale = 1.0f; break;
        case QualityMode::Quality:     scale = 0.75f; break;
        case QualityMode::Balanced:    scale = 0.66f; break;
        case QualityMode::Performance: scale = 0.50f; break;
        case QualityMode::UltraPerformance: scale = 0.33f; break;
    }

    uint32_t renderWidth = static_cast<uint32_t>(displayWidth * scale);
    uint32_t renderHeight = static_cast<uint32_t>(displayHeight * scale);

    renderWidth = (renderWidth / constants::RESOLUTION_ALIGNMENT) * constants::RESOLUTION_ALIGNMENT;
    renderHeight = (renderHeight / constants::RESOLUTION_ALIGNMENT) * constants::RESOLUTION_ALIGNMENT;

    return {renderWidth, renderHeight};
}
```

---

## 抖动计算

```cpp
void FSR3Context::getJitterOffset(int frameId, float& jitterX, float& jitterY) {
    int index = frameId % constants::JITTER_SAMPLE_COUNT;
    fsr3::math::haltonJitter23(index + 1, jitterX, jitterY);
}
```

---

## 分辨率更新

```cpp
void FSR3Context::updateResolution(uint32_t renderWidth, uint32_t renderHeight,
                                    uint32_t displayWidth, uint32_t displayHeight) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (config_.renderWidth != renderWidth || ... ) {
        config_.renderWidth = renderWidth;
        // ...

        if (initialized_.load(std::memory_order_acquire)) {
            destroyUpscalerContext();
            if (!createUpscalerContext()) {
                initialized_.store(false, std::memory_order_release);
            }
        }
    }
}
```

---

## 公共接口

| 方法 | 说明 |
|------|------|
| `initialize()` | 初始化上下文 |
| `shutdown()` | 关闭上下文 |
| `dispatch()` | 执行 FSR3 调度 |
| `setSharpness()` | 设置锐度 |
| `setQualityMode()` | 设置质量模式 |
| `resetHistory()` | 重置历史 |
| `updateResolution()` | 更新分辨率 |
| `getJitterOffset()` | 获取抖动偏移 |

---

## 相关文档

- [FSR3 帧生成概述](../08_FSR_Versions/fsr3-framegen.md)
- [FSR3 调度实现](../08_FSR_Versions/fsr3-dispatch-impl.md)
- [Vulkan 后端实现](vulkan-backend-impl.md)
