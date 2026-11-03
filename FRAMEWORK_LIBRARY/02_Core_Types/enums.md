# 枚举定义

## FSR 返回结果

```cpp
// fsr3_common.h
namespace fsr3 {

enum class Result : i32 {
    Success = 0,          // 成功
    Error = -1,           // 通用错误
    InvalidArgument = -2, // 无效参数
    OutOfMemory = -3,     // 内存不足
    NotInitialized = -4,   // 未初始化
    AlreadyInitialized = -5, // 已初始化
    Unsupported = -6,      // 不支持
    DeviceLost = -7,       // 设备丢失
    OutOfDate = -8,       // 数据过期
};

} // namespace fsr3
```

---

## 质量档位

```cpp
enum class QualityMode : i32 {
    Native = 0,              // 原生分辨率
    Quality = 1,             // 质量模式 (0.77x)
    Balanced = 2,            // 平衡模式 (0.67x)
    Performance = 3,         // 性能模式 (0.59x)
    UltraPerformance = 4,    // 超性能模式 (0.50x)
};

// 质量缩放因子映射
// Quality:      1920x1080 → 1478x832  (0.77x)
// Balanced:     1920x1080 → 1286x720  (0.67x)
// Performance:  1920x1080 → 1132x636  (0.59x)
// UltraPerf:   1920x1080 → 960x540    (0.50x)
```

---

## FSR 版本

```cpp
enum class FSRVersion : i32 {
    FSR1 = 1,   // 空间上采样 (EASU/RCAS)
    FSR2 = 2,   // 时域上采样
    FSR3 = 3,   // 帧生成
    FSR4 = 4,   // ML 超分
};
```

---

## 日志级别

```cpp
enum class LogLevel : i32 {
    Trace = 0,   // 跟踪
    Debug = 1,    // 调试
    Info = 2,     // 信息
    Warning = 3,  // 警告
    Error = 4,    // 错误
    Fatal = 5,    // 致命
};

using LogCallback = std::function<void(LogLevel level, const char* message)>;
```

---

## Vulkan 错误码 (项目自定义)

```cpp
// 项目自定义错误码，与 Vulkan VkResult 不同
enum class FsrErrorCode : uint32_t {
    OK                      = 0,

    // 初始化错误 [0x1000-0x1FFF]
    ERR_NOT_INITIALIZED     = 0x1001,  // 未初始化
    ERR_ALREADY_INITIALIZED = 0x1002,  // 已初始化
    ERR_INVALID_CONFIG      = 0x1003,  // 无效配置
    ERR_VULKAN_NOT_SUPPORTED= 0x1004,  // Vulkan 不支持
    ERR_GPU_NOT_SUPPORTED   = 0x1005,  // GPU 不支持
    ERR_OUT_OF_MEMORY       = 0x1006,  // 内存不足
    ERR_PERMISSION_DENIED   = 0x1007,  // 权限拒绝

    // 渲染错误 [0x2000-0x2FFF]
    ERR_INVALID_IMAGE       = 0x2001,  // 无效图像
    ERR_INVALID_PARAM       = 0x2002,  // 无效参数
    ERR_LAYOUT_MISMATCH    = 0x2003,  // 布局不匹配
    ERR_SYNC_FAILED        = 0x2004,  // 同步失败
    ERR_PIPELINE_FAILED    = 0x2005,  // 管线失败

    // FSR 错误 [0x3000-0x3FFF]
    ERR_FSR_INIT_FAILED    = 0x3001,  // FSR 初始化失败
    ERR_FSR_VERSION_INVALID = 0x3002, // 无效 FSR 版本
    ERR_FSR_UNSUPPORTED   = 0x3003,  // FSR 不支持

    // 互操作错误 [0x4000-0x4FFF]
    ERR_GL_SHARE_FAILED   = 0x4001,  // GL 共享失败
    ERR_VK_IMPORT_FAILED  = 0x4002,  // VK 导入失败
    ERR_SYNC_CONFLICT    = 0x4003,  // 同步冲突

    // 未知错误
    ERR_UNKNOWN           = 0xFFFF,
};
```

---

## 渲染后端类型

```cpp
enum class RenderBackendType {
    AUTO    = 0,  // 自动选择最优后端
    VULKAN  = 1,  // 强制 Vulkan
    OPENGL  = 2,  // 强制 OpenGL
};
```

---

## 图像布局

```cpp
enum class ImageLayout : uint32_t {
    Undefined = 0,
    General = 1,
    ColorAttachment = 2,
    DepthAttachment = 3,
    DepthStencilAttachment = 4,
    ShaderReadOnly = 5,
    TransferSrc = 6,
    TransferDst = 7,
    PresentSrc = 8,
};
```

---

## 帧生成状态

```java
// Java: FSR3FrameGeneration.java
public enum FGState {
    IDLE,           // 空闲，未激活
    WARMING_UP,    // 预热中，建立帧历史
    ACTIVE,         // 活跃，正在生成帧
    SKIPPING,       // 跳过，条件不满足
    ERROR           // 错误，发生异常
}
```

---

## 模组状态

```java
// Java: FrameGenerationMod.java
public enum ModState {
    PREINIT,       // 预初始化
    INITIALIZING,  // 初始化中
    READY,        // 就绪，可渲染
    RENDERING,    // 渲染中
    SUSPENDED,    // 暂停
    ERROR,        // 错误
    DISPOSED      // 已释放
}
```

---

## 降级级别

```cpp
enum class DegradationLevel : uint32_t {
    NONE           = 0,   // 无降级，全特效
    EASU_CLASSIC   = 1,   // 仅 FSR1 EASU
    BILINEAR       = 2,   // 双线性上采样
    COPY_ONLY      = 3,   // 仅复制
    DISABLED       = 4    // 完全禁用
};
```

---

## 资源类型

```cpp
enum class ResourceType {
    IMAGE,           // Vulkan 图像
    BUFFER,         // Vulkan 缓冲
    MEMORY,         // Vulkan 内存
    SEMAPHORE,      // Vulkan 信号量
    FENCE,          // Vulkan 围栏
    PIPELINE,       // Vulkan 管线
    SHADER_MODULE,  // Shader 模块
    DESCRIPTOR_SET,  // 描述符集
};
```
