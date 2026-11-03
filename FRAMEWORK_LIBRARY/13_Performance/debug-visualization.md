# 调试可视化

## 概述

`fsr3_debug_visualization.cpp` 实现了 FSR3 调试可视化功能，支持运动矢量、深度、反应性遮罩等数据的可视化输出。

**源码位置**: `src/main/cpp/fsr3_debug_visualization.cpp`

---

## 命名空间

```cpp
namespace framegen {
namespace debug {
```

---

## 单例模式

```cpp
DebugVisualization& DebugVisualization::GetInstance() {
    static DebugVisualization instance;
    return instance;
}
```

---

## OpenGL 扩展加载

```cpp
static bool LoadGLExtensions() {
    #define LOAD_GL_PROC(name, type) \
        name##_ptr = reinterpret_cast<type>(wglGetProcAddress(#name)); \
        if (!name##_ptr) { \
            return false; \
        }

    LOAD_GL_PROC(glCreateShader, PFNGLCREATESHADERPROC)
    LOAD_GL_PROC(glShaderSource, PFNGLSHADERSOURCEPROC)
    LOAD_GL_PROC(glCompileShader, PFNGLCOMPILESHADERPROC)
    // ... 更多扩展

    #undef LOAD_GL_PROC

    g_glExtensionsLoaded = true;
    return true;
}
```

---

## 运动矢量可视化

```cpp
void DebugVisualization::VisualizeMotionVectors(const float* motionData, uint32_t width, uint32_t height,
                                                 uint8_t* outputData) {
    float scale = config_.motionVectorScale;

    for (uint32_t y = 0; y < height; ++y) {
        for (uint32_t x = 0; x < width; ++x) {
            size_t idx = (y * width + x);
            size_t motionIdx = idx * 2;
            size_t outIdx = idx * 4;

            float mvX = motionData[motionIdx];
            float mvY = motionData[motionIdx + 1];

            // 将运动矢量映射到 [0, 1] 范围
            float r = std::clamp(mvX * scale + 0.5f, 0.0f, 1.0f);
            float g = std::clamp(mvY * scale + 0.5f, 0.0f, 1.0f);

            // RG 通道存储运动矢量，B 通道固定为 128
            outputData[outIdx + 0] = static_cast<uint8_t>(r * 255.0f);
            outputData[outIdx + 1] = static_cast<uint8_t>(g * 255.0f);
            outputData[outIdx + 2] = static_cast<uint8_t>(128);
            outputData[outIdx + 3] = 255;
        }
    }
}
```

---

## 深度可视化

```cpp
void DebugVisualization::VisualizeDepth(const float* depthData, uint32_t width, uint32_t height,
                                         uint8_t* outputData) {
    // 查找最小和最大深度值
    float minDepth = 1.0f;
    float maxDepth = 0.0f;

    for (uint32_t i = 0; i < width * height; ++i) {
        if (depthData[i] < minDepth) minDepth = depthData[i];
        if (depthData[i] > maxDepth) maxDepth = depthData[i];
    }

    float depthRange = maxDepth - minDepth;
    if (depthRange < 0.0001f) depthRange = 0.0001f;

    // 归一化深度值并转换为灰度
    for (uint32_t i = 0; i < width * height; ++i) {
        float normalizedDepth = (depthData[i] - minDepth) / depthRange;
        uint8_t grayValue = static_cast<uint8_t>(normalizedDepth * 255.0f);

        outputData[i * 4 + 0] = grayValue;
        outputData[i * 4 + 1] = grayValue;
        outputData[i * 4 + 2] = grayValue;
        outputData[i * 4 + 3] = 255;
    }
}
```

---

## 反应性遮罩可视化

```cpp
void DebugVisualization::VisualizeReactivity(const float* reactivityData, uint32_t width, uint32_t height,
                                              uint8_t* outputData) {
    // 反应性值范围 [0, 1]
    // 映射到红色渐变
    for (uint32_t i = 0; i < width * height; ++i) {
        float reactivity = std::clamp(reactivityData[i], 0.0f, 1.0f);

        outputData[i * 4 + 0] = static_cast<uint8_t>(reactivity * 255.0f);  // R
        outputData[i * 4 + 1] = 0;  // G
        outputData[i * 4 + 2] = 0;  // B
        outputData[i * 4 + 3] = 255;  // A
    }
}
```

---

## 可视化配置

```cpp
struct VisualizationConfig {
    VisualizationMode mode = VisualizationMode::NONE;
    bool enabled = false;
    float motionVectorScale = 10.0f;
    float depthRangeMin = 0.0f;
    float depthRangeMax = 100.0f;
    float exposureScale = 1.0f;
};

enum class VisualizationMode {
    NONE,
    MOTION_VECTORS,
    DEPTH,
    REACTIVITY,
    EXPOSURE,
    LOCK_STATUS,
    UPSCALED_IMAGE,
    GENERATED_IMAGE
};
```

---

## 统计信息

```cpp
struct VisualizationStats {
    uint64_t framesRendered = 0;
    uint64_t visualizeCalls = 0;
    float lastRenderTimeMs = 0.0f;
    bool initialized = false;
};
```

---

## 可视化模式

| 模式 | 说明 | 输出格式 |
|------|------|----------|
| `MOTION_VECTORS` | 运动矢量 | RG: 矢量方向, B: 固定 128 |
| `DEPTH` | 深度缓冲 | 灰度图像 |
| `REACTIVITY` | 反应性遮罩 | 红色渐变 |
| `EXPOSURE` | 曝光度 | 灰度图像 |
| `LOCK_STATUS` | 锁定状态 | 二值图像 |
| `UPSCALED_IMAGE` | 上采样图像 | RGBA |
| `GENERATED_IMAGE` | 生成帧 | RGBA |

---

## 使用示例

```cpp
DebugVisualization& debug = DebugVisualization::GetInstance();
debug.Initialize();

VisualizationConfig config;
config.mode = VisualizationMode::MOTION_VECTORS;
config.enabled = true;
config.motionVectorScale = 10.0f;
debug.SetConfig(config);

// 可视化
std::vector<uint8_t> output(width * height * 4);
debug.VisualizeMotionVectors(motionData.data(), width, height, output.data());
```

---

## 相关文档

- [性能分析器](../13_Performance/profiler.md)
- [调试系统](../12_Error_Handling/error-handler.md)
- [FSR3 帧生成](../08_FSR_Versions/fsr3-framegen.md)
