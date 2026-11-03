# 结构体定义

## 基础数学类型

### Vec2 / Vec3 / Vec4

```cpp
struct Vec2 {
    f32 x, y;
    Vec2() : x(0), y(0) {}
    Vec2(f32 x_, f32 y_) : x(x_), y(y_) {}
};

struct Vec3 {
    f32 x, y, z;
    Vec3() : x(0), y(0), z(0) {}
    Vec3(f32 x_, f32 y_, f32 z_) : x(x_), y(y_), z(z_) {}
};

struct Vec4 {
    f32 x, y, z, w;
    Vec4() : x(0), y(0), z(0), w(0) {}
    Vec4(f32 x_, f32 y_, f32 z_, f32 w_) : x(x_), y(y_), z(z_), w(w_) {}
};
```

### Matrix4x4

```cpp
struct Matrix4x4 {
    f32 m[16];  // 列主序 4x4 矩阵

    Matrix4x4() {
        for (int i = 0; i < 16; i++) m[i] = 0.0f;
        m[0] = m[5] = m[10] = m[15] = 1.0f;  // 单位矩阵
    }

    static Matrix4x4 Identity() {
        Matrix4x4 result;
        return result;
    }

    // 其他方法: multiply, inverse, transpose 等
};
```

### Rect

```cpp
struct Rect {
    i32 x, y, width, height;
    Rect() : x(0), y(0), width(0), height(0) {}
    Rect(i32 x_, i32 y_, i32 w_, i32 h_) : x(x_), y(y_), width(w_), height(h_) {}
};
```

---

## 图像描述符

```cpp
struct ImageDesc {
    u32 width;       // 宽度 (像素)
    u32 height;      // 高度 (像素)
    u32 depth;      // 深度 (1 for 2D)
    u32 mipLevels;  // Mipmap 级别数
    u32 arrayLayers; // 数组层数
    u32 format;     // 格式 (VkFormat)
    u32 sampleCount; // 采样数 (1 for no MSAA)
};
```

---

## FsrConfiguration - 渲染配置

```cpp
struct FsrConfiguration {
    // ===== 显示参数 =====
    u32     displayWidth;       // 显示宽度 (如 1920)
    u32     displayHeight;      // 显示高度 (如 1080)

    // ===== 渲染参数 =====
    u32     renderWidth;        // 渲染宽度 (如 960)
    u32     renderHeight;       // 渲染高度 (如 540)
    f32     renderScale;        // 渲染缩放 (如 0.5f)

    // ===== FSR 参数 =====
    FSRVersion  fsrVersion;    // FSR 版本
    QualityMode qualityMode;   // 质量档位
    f32         sharpness;     // 锐度 [0.0, 2.0]，FSR1/RCAS 使用

    // ===== 帧生成参数 =====
    bool        enableFrameGen; // 启用帧生成 (FSR3)
    bool        enableLowLatency; // 启用低延迟模式
    u32         maxFramesToGenerate; // 最大连续生成帧数

    // ===== 动态分辨率 =====
    bool        enableDRS;      // 启用动态分辨率
    f32         minRenderScale; // 最小渲染缩放
    f32         maxRenderScale; // 最大渲染缩放

    // ===== 调试参数 =====
    bool        enableValidation;    // 启用验证层
    bool        enableDebugOverlay;  // 启用调试覆盖层
    LogCallback logCallback;          // 日志回调

    // ===== 性能参数 =====
    u32         targetFPS;      // 目标帧率
    u32         maxFPS;       // 最大帧率 (0 = 无限制)
};
```

**默认值:**
```cpp
constexpr FsrConfiguration DEFAULT_CONFIG = {
    .displayWidth     = 1920,
    .displayHeight    = 1080,
    .renderWidth      = 960,
    .renderHeight     = 540,
    .renderScale      = 0.5f,
    .fsrVersion       = FSRVersion::FSR3,
    .qualityMode       = QualityMode::Quality,
    .sharpness        = 0.8f,
    .enableFrameGen   = true,
    .enableLowLatency = false,
    .maxFramesToGenerate = 3,
    .enableDRS        = true,
    .minRenderScale   = 0.5f,
    .maxRenderScale   = 1.0f,
    .enableValidation  = false,
    .enableDebugOverlay = false,
    .logCallback      = nullptr,
    .targetFPS        = 60,
    .maxFPS           = 0,
};
```

---

## FsrFrameData - 帧数据

```cpp
struct FsrFrameData {
    // ===== 输入图像 =====
    ResourceHandle colorBuffer;      // 颜色缓冲句柄
    ResourceHandle depthBuffer;     // 深度缓冲句柄 (FSR2/3/4 需要)
    ResourceHandle motionVector;     // 运动向量缓冲 (FSR3/4 需要)
    ResourceHandle reactiveMask;    // 反应性掩码 (FSR3/4 推荐)

    // ===== 图像信息 =====
    u32     width;                  // 宽度
    u32     height;                 // 高度
    u32     format;                 // 格式 (VkFormat)
    u32     bpp;                   // 每像素字节数

    // ===== 时间戳 =====
    u64     frameIndex;            // 帧索引
    u64     timestamp;             // 时间戳 (纳秒)
    f32     deltaTime;             // 帧间隔 (秒)

    // ===== 相机参数 =====
    Vec3    cameraPos;             // 相机位置
    Vec4    cameraRot;            // 相机旋转 (四元数)
    Matrix4x4 projectionMatrix;   // 投影矩阵
    Matrix4x4 viewMatrix;        // 视图矩阵

    // ===== 抖动偏移 =====
    Vec2    jitterOffset;         // 抖动偏移 (用于帧生成)
    Vec2    resetJitter;         // 重置抖动

    // ===== 同步 =====
    u64     waitSemaphore;       // 等待信号量
    u64     signalSemaphore;     // 信号量
};
```

---

## FsrPerformanceStats - 性能统计

```cpp
struct FsrPerformanceStats {
    // ===== 帧时间统计 (毫秒) =====
    f32     totalFrameTime;      // 总帧时间
    f32     renderTime;         // 渲染时间
    f32     upscaleTime;        // 上采样时间
    f32     frameGenTime;      // 帧生成时间
    f32     interopTime;       // 互操作时间
    f32     queueWaitTime;     // 队列等待时间

    // ===== GPU 统计 =====
    u64     gpuMemoryUsed;     // GPU 内存使用 (字节)
    u64     gpuMemoryPeak;    // GPU 内存峰值
    f32     gpuUtilization;    // GPU 利用率 [%]

    // ===== 帧率统计 =====
    u32     currentFPS;        // 当前 FPS
    u32     averageFPS;        // 平均 FPS
    u32     minFPS;           // 最低 FPS
    u32     maxFPS;           // 最高 FPS

    // ===== 帧生成统计 =====
    u32     framesGenerated;   // 生成的帧数
    u32     framesDropped;     // 丢弃的帧数
    f32     frameGenRatio;     // 帧生成比率 [%]
    u32     consecutiveGen;    // 连续生成帧数

    // ===== 延迟统计 (毫秒) =====
    f32     inputLag;          // 输入延迟
    f32     presentationLatency; // 呈现延迟

    // ===== 统计计数 =====
    u64     totalFrames;      // 总帧数
    u64     framesSinceLastUpdate; // 上次更新后的帧数
};
```

---

## FsrErrorInfo - 错误信息

```cpp
struct FsrErrorInfo {
    FsrErrorCode  code;           // 错误码
    const char*   message;        // 错误消息
    const char*   function;       // 函数名
    const char*   file;           // 文件名
    u32          line;           // 行号
    u64          timestamp;      // 时间戳
    void*        context;       // 额外上下文
};
```

---

## RenderBackendCapabilities - 后端能力

```cpp
struct RenderBackendCapabilities {
    // ===== 扩展支持 =====
    bool supportsExternalMemory        : 1;  // 外部内存
    bool supportsTimelineSemaphore     : 1;  // Timeline 信号量
    bool supportsDedicatedAllocation    : 1;  // 专用分配
    bool supportsCooperativeMatrix     : 1;  // 协作矩阵
    bool supportsDeviceGeneratedCommands: 1;  // 设备生成命令
    bool supportsASyncCompute          : 1;  // 异步计算

    // ===== 格式支持 =====
    bool supportsRGBA16F               : 1;  // Float16 颜色
    bool supportsRGBA8                 : 1;  // UNorm 颜色
    bool supportsDepth24               : 1;  // 深度 24
    bool supportsDepth32F              : 1;  // 深度 32F

    // ===== 限制 =====
    u32     maxSamplerLodBias;         // 最大采样器 LOD 偏移
    u32     maxComputeWorkgroupSize[3]; // 计算工作组大小
    u32     maxImageDimension2D;        // 最大 2D 图像尺寸
    u64     timestampPeriod;            // 时间戳周期 (纳秒)
    u32     memoryHeapCount;            // 内存堆数量
};
```

---

## SyncFrame - 同步帧

```cpp
struct SyncFrame {
    ResourceHandle image;           // 图像句柄
    u64         renderSemaphore;  // 渲染完成信号量
    u64         fsrSemaphore;     // FSR 完成信号量
    u64         fence;           // 围栏
    u32         frameIndex;      // 帧索引
    bool        isGenerated;      // 是否生成的帧
    f32         presentTime;     // 呈现时间
};
```

---

## ImageImportInfo - 图像导入信息

```cpp
struct ImageImportInfo {
    void*       externalHandle;  // 外部句柄 (Win32 Handle)
    u32         handleType;      // 句柄类型
    u32         width;          // 宽度
    u32         height;         // 高度
    u32         format;         // 格式
    u32         tiling;         // 排列方式
    u64         allocatedSize;  // 分配大小
    void*       memory;         // 内存指针
};
```

---

## 辅助函数

```cpp
// 计算渲染分辨率
inline void ComputeRenderResolution(
    u32 displayWidth,
    u32 displayHeight,
    QualityMode mode,
    u32& renderWidth,
    u32& renderHeight
) {
    f32 scale = 1.0f;
    switch (mode) {
        case QualityMode::Quality:        scale = 0.77f; break;
        case QualityMode::Balanced:      scale = 0.67f; break;
        case QualityMode::Performance:    scale = 0.59f; break;
        case QualityMode::UltraPerformance: scale = 0.50f; break;
        default: scale = 1.0f;
    }
    renderWidth = static_cast<u32>(displayWidth * scale);
    renderHeight = static_cast<u32>(displayHeight * scale);
}

// 计算抖动偏移 (Halton 序列)
inline void ComputeJitterOffset(u32 frameIndex, f32& jitterX, f32& jitterY) {
    // 使用 Halton 序列 (base 2 for X, base 3 for Y)
    jitterX = (HaltonSequence(frameIndex + 1, 2) - 0.5f) * 2.0f;
    jitterY = (HaltonSequence(frameIndex + 1, 3) - 0.5f) * 2.0f;
}
```
