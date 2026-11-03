# 常量定义

## 渲染常量

### 分辨率限制

```cpp
namespace fsr3 {
namespace constants {

// 显示分辨率限制
constexpr u32 MAX_DISPLAY_WIDTH  = 7680;   // 8K
constexpr u32 MAX_DISPLAY_HEIGHT = 4320;
constexpr u32 MIN_DISPLAY_WIDTH  = 640;
constexpr u32 MIN_DISPLAY_HEIGHT = 480;

// 渲染分辨率限制
constexpr u32 MAX_RENDER_WIDTH  = 3840;
constexpr u32 MAX_RENDER_HEIGHT = 2160;
constexpr u32 MIN_RENDER_WIDTH  = 256;
constexpr u32 MIN_RENDER_HEIGHT = 144;

// 纹理限制
constexpr u32 MAX_TEXTURE_SIZE  = 16384;
constexpr u32 MAX_MIPMAP_LEVELS = 15;

// 数组层数
constexpr u32 MAX_ARRAY_LAYERS   = 256;

// 采样数
constexpr u32 MAX_SAMPLE_COUNT   = 16;

}} // namespace fsr3::constants
```

---

## 质量档位缩放因子

```cpp
namespace fsr3 {
namespace constants {

// 各质量档位的渲染缩放比例
constexpr f32 QUALITY_SCALE_NATIVE       = 1.00f;  // 原生
constexpr f32 QUALITY_SCALE_QUALITY       = 0.77f;  // 77%
constexpr f32 QUALITY_SCALE_BALANCED      = 0.67f;  // 67%
constexpr f32 QUALITY_SCALE_PERFORMANCE    = 0.59f;  // 59%
constexpr f32 QUALITY_SCALE_ULTRA_PERF   = 0.50f;  // 50%

// 对应分辨率示例 (1080p 显示)
constexpr u32 QUALITY_RENDER_W_1080P = 1478;  // 1920 * 0.77
constexpr u32 QUALITY_RENDER_H_1080P = 832;

constexpr u32 BALANCED_RENDER_W_1080P = 1286;  // 1920 * 0.67
constexpr u32 BALANCED_RENDER_H_1080P = 720;

constexpr u32 PERFORMANCE_RENDER_W_1080P = 1132; // 1920 * 0.59
constexpr u32 PERFORMANCE_RENDER_H_1080P = 636;

constexpr u32 ULTRA_PERF_RENDER_W_1080P = 960;   // 1920 * 0.50
constexpr u32 ULTRA_PERF_RENDER_H_1080P = 540;

}} // namespace fsr3::constants
```

---

## FSR 参数

### 锐度范围

```cpp
namespace fsr3 {
namespace constants {

constexpr f32 MIN_SHARPNESS = 0.0f;   // 最小锐度
constexpr f32 MAX_SHARPNESS = 2.0f;  // 最大锐度
constexpr f32 DEFAULT_SHARPNESS = 0.8f; // 默认锐度

// 锐度档位
constexpr f32 SHARPNESS_OFF     = 0.0f;
constexpr f32 SHARPNESS_LOW     = 0.3f;
constexpr f32 SHARPNESS_MEDIUM   = 0.5f;
constexpr f32 SHARPNESS_HIGH     = 0.7f;
constexpr f32 SHARPNESS_MAX      = 1.0f;

}}
```

### 帧生成参数

```cpp
namespace fsr3 {
namespace constants {

// 帧生成
constexpr u32 MAX_FRAMES_TO_GENERATE   = 3;   // 最大连续生成帧
constexpr u32 DEFAULT_MAX_FRAMES_TO_GEN = 3;
constexpr u32 MIN_FRAMES_TO_GENERATE   = 1;
constexpr u32 FRAME_HISTORY_LENGTH     = 4;   // 帧历史长度

// 阈值
constexpr f32 DEFAULT_MOTION_THRESHOLD    = 0.1f;  // 运动阈值
constexpr f32 DEFAULT_FRAME_DELTA_THRESHOLD = 0.05f; // 帧差阈值
constexpr f32 MOTION_VECTOR_SCALE        = 1.0f;   // MV 缩放

// 重置
constexpr u32 SCENE_CHANGE_RESET_FRAMES = 3;  // 场景切换重置帧数

}}
```

---

## 性能阈值

### 帧率目标

```cpp
namespace fsr3 {
namespace constants {

constexpr u32 DEFAULT_TARGET_FPS  = 60;
constexpr u32 MAX_TARGET_FPS      = 240;
constexpr u32 MIN_TARGET_FPS      = 30;
constexpr u32 NO_FPS_LIMIT        = 0;     // 无限制

}}
```

### 延迟目标 (毫秒)

```cpp
namespace fsr3 {
namespace constants {

constexpr f32 TARGET_FRAME_TIME        = 16.67f;   // 60 FPS = 16.67ms
constexpr f32 MAX_FRAME_TIME           = 33.33f;   // 30 FPS 底线

constexpr f32 FSR_PROCESSING_LATENCY   = 5.0f;     // FSR 处理延迟
constexpr f32 TEXTURE_TRANSFER_LATENCY  = 2.0f;    // 纹理传输延迟
constexpr f32 TOTAL_FRAME_LATENCY       = 16.0f;    // 总帧延迟
constexpr f32 VERSION_SWITCH_LATENCY    = 50.0f;    // 版本切换延迟

constexpr f32 INPUT_LAG_THRESHOLD      = 50.0f;    // 输入延迟警告阈值

}}
```

### 内存限制 (字节)

```cpp
namespace fsr3 {
namespace constants {

constexpr u64 MAX_GPU_MEMORY_USAGE = 512ULL * 1024 * 1024;      // 512 MB
constexpr u64 MAX_CPU_MEMORY_USAGE = 256ULL * 1024 * 1024;      // 256 MB

constexpr u64 TEXTURE_BUFFER_SIZE_4K   = 32ULL * 1024 * 1024;    // 32 MB for 4K
constexpr u64 TEXTURE_BUFFER_SIZE_1080P = 8ULL * 1024 * 1024;   // 8 MB for 1080p

constexpr u64 STAGING_BUFFER_SIZE     = 16ULL * 1024 * 1024;    // 16 MB staging

}}
```

---

## 质量指标

### PSNR / SSIM 目标

```cpp
namespace fsr3 {
namespace constants {

// PSNR 目标 (dB)
constexpr f32 PSNR_TARGET_FSR1   = 32.0f;  // FSR1 空间上采样
constexpr f32 PSNR_TARGET_FSR2   = 37.0f;  // FSR2 时域上采样
constexpr f32 PSNR_TARGET_FSR3   = 40.0f;  // FSR3 帧生成
constexpr f32 PSNR_TARGET_FSR4   = 42.0f;  // FSR4 ML

// SSIM 目标
constexpr f32 SSIM_TARGET_FSR1   = 0.92f;
constexpr f32 SSIM_TARGET_FSR2   = 0.96f;
constexpr f32 SSIM_TARGET_FSR3   = 0.98f;
constexpr f32 SSIM_TARGET_FSR4   = 0.99f;

// RCAS 锐化提升
constexpr f32 RCAS_EDGE_BOOST_MIN = 5.0f;   // [%]
constexpr f32 RCAS_EDGE_BOOST_MAX = 10.0f;  // [%]

}}
```

---

## 超时和间隔

### 时间超时 (纳秒)

```cpp
namespace fsr3 {
namespace constants {

constexpr u64 DEFAULT_SYNC_TIMEOUT_NS  = 1'000'000'000ULL;   // 1 秒
constexpr u64 DEFAULT_INIT_TIMEOUT_NS = 5'000'000'000ULL;   // 5 秒
constexpr u64 FENCE_TIMEOUT_NS       = 2'000'000'000ULL;    // 2 秒
constexpr u64 SEMAPHORE_WAIT_NS       = 1'000'000'000ULL;    // 1 秒

constexpr u64 FRAME_TIMEOUT_NS        = 50'000'000ULL;       // 50 ms

// 轮询间隔
constexpr u64 POLL_INTERVAL_SHORT_NS   = 1'000'000ULL;       // 1 ms
constexpr u64 POLL_INTERVAL_LONG_NS    = 10'000'000ULL;      // 10 ms

}}
```

### 帧间隔 (毫秒)

```cpp
namespace fsr3 {
namespace constants {

constexpr f32 FRAME_INTERVAL_60FPS = 16.67f;    // 60 FPS
constexpr f32 FRAME_INTERVAL_120FPS = 8.33f;    // 120 FPS
constexpr f32 FRAME_INTERVAL_144FPS = 6.94f;     // 144 FPS

constexpr u32 AUTO_FRAME_SKIP_THRESHOLD_MS = 50;  // 自动跳帧阈值

}}
```

---

## Vulkan 常量

### 命令缓冲

```cpp
namespace fsr3 {
namespace vk {

constexpr u32 DEFAULT_COMMAND_BUFFER_COUNT = 16;
constexpr u32 MAX_COMMAND_BUFFER_COUNT = 64;
constexpr u32 COMMAND_BUFFER_TIMEOUT_MS = 1000;

}}
```

### 描述符

```cpp
namespace fsr3 {
namespace vk {

constexpr u32 MAX_DESCRIPTOR_SETS = 64;
constexpr u32 MAX_DESCRIPTORS_PER_POOL = 256;

// 描述符类型限制
constexpr u32 MAX_SAMPLED_IMAGES = 100;
constexpr u32 MAX_UNIFORM_BUFFERS = 50;
constexpr u32 MAX_STORAGE_BUFFERS = 50;
constexpr u32 MAX_SAMPLERS = 20;

}}
```

### 管线

```cpp
namespace fsr3 {
namespace vk {

constexpr u32 MAX_PIPELINE_CACHE_SIZE = 16 * 1024 * 1024;  // 16 MB
constexpr u32 MAX_SHADER_STAGES = 6;

}}
```

---

## 同步常量

### 信号量

```cpp
namespace fsr3 {
namespace sync {

constexpr u64 SEMAPHORE_SIGNALED = 1;
constexpr u64 SEMAPHORE_MAX_VALUE = UINT64_MAX;

// Timeline 信号量初始值
constexpr u64 TIMELINE_INITIAL_VALUE = 0;

// 帧围栏超时
constexpr u64 FRAME_FENCE_TIMEOUT_MS = 2000;

}}
```

### 三缓冲

```cpp
namespace fsr3 {
namespace sync {

constexpr u32 NUM_BUFFERS = 3;         // 三缓冲
constexpr u32 BUFFER_SLOT_RENDER = 0;
constexpr u32 BUFFER_SLOT_FSR = 1;
constexpr u32 BUFFER_SLOT_DISPLAY = 2;

}}
```

---

## 错误重试

### 重试次数

```cpp
namespace fsr3 {
namespace retry {

constexpr u32 MAX_INIT_RETRIES = 3;
constexpr u32 MAX_MEMORY_ALLOC_RETRIES = 2;
constexpr u32 MAX_PIPELINE_CREATE_RETRIES = 2;

constexpr u32 RETRY_DELAY_MS = 100;

}}
```

### 连续错误限制

```cpp
namespace fsr3 {
namespace error {

constexpr u32 MAX_CONSECUTIVE_ERRORS = 5;
constexpr u32 DEGRADATION_CHECK_INTERVAL_FRAMES = 60;

// 降级检查间隔
constexpr u64 DEGRADATION_CHECK_INTERVAL_MS = 5000;

}}
```

---

## Java 常量

```java
// FSR3Constants.java
public class FSR3Constants {
    // 版本
    public static final int MAX_FSR_VERSION = 4;
    public static final int MIN_FSR_VERSION = 1;

    // 渲染缩放
    public static final double MIN_RENDER_SCALE = 0.25;
    public static final double MAX_RENDER_SCALE = 1.0;
    public static final double DEFAULT_RENDER_SCALE = 0.5;

    // 锐度
    public static final float MIN_SHARPNESS = 0.0f;
    public static final float MAX_SHARPNESS = 2.0f;
    public static final float DEFAULT_SHARPNESS = 0.8f;

    // 帧生成
    public static final int DEFAULT_MAX_FRAMES_TO_GENERATE = 3;
    public static final float DEFAULT_FRAME_DELTA_THRESHOLD = 0.05f;
    public static final float DEFAULT_MOTION_THRESHOLD = 0.1f;

    // 超时 (毫秒)
    public static final long DEFAULT_SYNC_TIMEOUT_MS = 1000;
    public static final long DEFAULT_INIT_TIMEOUT_MS = 5000;

    // 内存限制 (MB)
    public static final long MAX_GPU_MEMORY_MB = 512;
    public static final long MAX_CPU_MEMORY_MB = 256;
}
```
