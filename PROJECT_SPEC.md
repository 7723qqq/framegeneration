# FSR3 Frame Generation Mod - 项目规范

**版本**: v1.0  
**创建日期**: 2026-04-16  
**最后更新**: 2026-04-16  
**适用范围**: 所有项目开发、审查、构建、部署

---

## 目录

1. [核心规则 (P0)](#一核心规则-p0)
2. [编码规范](#二编码规范)
3. [架构设计](#三架构设计)
4. [FSR 开发规范](#四fsr-开发规范)
5. [Vulkan 开发规范](#五vulkan-开发规范)
6. [OpenGL-Vulkan 互操作](#六opengl-vulkan-互操作)
7. [JNI 桥接规范](#七jni-桥接规范)
8. [性能指标](#八性能指标)
9. [错误处理](#九错误处理)
10. [线程安全](#十线程安全)
11. [资源管理](#十一资源管理)
12. [构建规范](#十二构建规范)
13. [测试规范](#十三测试规范)
14. [代码审查](#十四代码审查)
15. [Git 工作流](#十五git-工作流)
16. [CI/CD 规范](#十六cicd-规范)
17. [文档规范](#十七文档规范)
18. [技术债务管理](#十八技术债务管理)
19. [问题追踪](#十九问题追踪)
20. [部署规范](#二十部署规范)

---

## 一、核心规则 (P0)

### 规则1: 保护隐私
- **禁止**在代码、配置文件、日志中包含任何个人信息（姓名、IP、邮箱、电话、地址、QQ、微信等）
- 所有占位符使用通用术语（如 `yourname`、`user@example.com`）

### 规则2: 原创性
- **禁止**直接复制其他开源项目的代码
- 可参考思路，但实现必须独立编写
- 若需借鉴，必须保留原注释并遵守原许可证，且仅限少量片段

### 规则3: 真实可运行
- **禁止**任何占位符、TODO注释、模拟实现
- 所有函数必须有具体实现，不得为空函数或返回固定值
- 所有代码必须可编译、可运行

### 规则4: 每步可验证
- 每个功能模块必须有明确的验证方法（日志输出、可视化效果、性能对比）
- 验证过程可重复

### 规则5: 完整错误处理
- 所有API调用必须检查返回值
- 失败时输出详细错误信息（错误码、函数名、文件名、行号）
- 提供降级机制

### 规则6: 正确资源释放
- 严格遵循RAII原则
- 销毁顺序与创建顺序相反

### 规则7: 线程安全保证
- 所有共享数据必须用互斥锁保护
- FSR3上下文调用必须加锁

---

## 二、编码规范

### 2.1 代码质量要求

- **函数长度**：单个函数不超过 **200 行**
- **代码拆分**：超过 200 行的文件应拆分
- **禁止内容**：
  - ❌ TODO/FIXME/XXX/HACK 注释
  - ❌ 空函数或返回固定值
  - ❌ 硬编码路径（如 `C:\Users\...`）
  - ❌ 个人信息
  - ❌ 未使用的导入/变量
  - ❌ 未检查的 API 调用
  - ❌ 资源泄漏

### 2.2 命名规范

#### C++ 命名
- **JNI函数**：`Java_com_package_Class_nativeMethodName`
- **Vulkan对象**：`g_vkObjectName` 或 `_objectName`
- **常量**：`MAX_*`, `VK_*`, `GL_*` 前缀
- **布尔变量**：`m_is*`, `m_has*`, `bEnabled`
- **成员变量**：使用 `_` 后缀或 `m_` 前缀
- **函数名**：驼峰命名（`camelCase`）或下划线命名（`snake_case`），项目内保持一致

#### Java 命名
- **类名**：大驼峰（`PascalCase`）
- **方法/变量**：小驼峰（`camelCase`）
- **常量**：全大写+下划线（`UPPER_SNAKE_CASE`）
- **包名**：全小写，反向域名（`com.framegeneration.fsr3`）

### 2.3 日志规范

#### C++ 日志
```cpp
LOG_INFO("初始化成功，版本=%s", version);
LOG_DEBUG("调试信息：参数=%d", param);
LOG_WARN("警告：资源未释放");
LOG_ERROR("错误：VK 初始化失败，错误码=%d", vkResult);
```

#### Java 日志
```java
LOGGER.info("FSR3 初始化成功");
LOGGER.debug("渲染分辨率：{}x{}", width, height);
LOGGER.warn("GPU 内存使用率超过 80%");
LOGGER.error("纹理导入失败", exception);
```

#### 日志前缀规范
- `[FSR4 Vulkan]` - Vulkan 后端
- `[FSR4 ONNX]` - ONNX 推理
- `[GL-VK Interop]` - OpenGL/Vulkan 互操作
- `[ZeroCopy]` - 零拷贝模块

### 2.4 注释规范

- **公共 API** 使用 Javadoc/Doxygen
- **注释解释"为什么"而非"做什么"**
- **中文注释**用于核心逻辑说明
- **禁止无意义注释**：`// 结束`、`// 返回` 等

### 2.5 命名空间

```cpp
namespace framegen {
    namespace vulkan { /* Vulkan相关 */ }
    namespace fsr3 { /* FSR3相关 */ }
    namespace fsr4 { /* FSR4相关 */ }
    namespace zerocopy { /* ZeroCopy相关 */ }
    namespace jni { /* JNI桥接 */ }
    namespace utils { /* 工具函数 */ }
}
```

---

## 三、架构设计

### 3.1 项目结构

```
framegeneration/
├── src/main/
│   ├── java/                    # Java 源码
│   │   └── com/framegeneration/
│   │       ├── FSR3Mod.java
│   │       ├── fsr3/
│   │       ├── mixin/
│   │       └── config/
│   ├── cpp/                     # C++ 源码
│   │   ├── src/
│   │   │   ├── fsr3_jni_bridge.cpp
│   │   │   ├── fsr3_vulkan_backend.cpp
│   │   │   ├── gl_hijack_layer.cpp
│   │   │   └── ...
│   │   └── include/
│   └── resources/               # 资源文件
├── shaders/                     # 着色器源码
├── docs/                        # 文档
├── build.gradle                 # Gradle 构建
├── CMakeLists.txt               # CMake 构建
└── .github/workflows/           # CI/CD
```

### 3.2 模块划分

| 模块 | 职责 | 文件位置 |
|------|------|----------|
| **渲染抽象层** | 统一 OpenGL/Vulkan 接口 | `render_backend.h` |
| **Vulkan后端** | Vulkan API 实现 | `fsr3_vulkan_backend.cpp` |
| **OpenGL后端** | OpenGL API 实现 | `ffx_opengl_backend.cpp` |
| **FSR核心** | FSR 算法实现 | `fsr3_*.cpp` |
| **JNI桥接** | Java/C++ 交互 | `fsr3_jni_bridge.cpp` |
| **GL劫持层** | 拦截 OpenGL 调用 | `gl_hijack_layer.cpp` |
| **零帧同步** | 异步帧同步 | `zero_frame_sync.cpp` |
| **GL-VK互操作** | 资源传输 | `gl_vk_interop.cpp` |

### 3.3 依赖关系

```
Java (FSR3Mod)
    ↓ JNI
C++ (fsr3_jni_bridge)
    ↓
渲染抽象层 (IRenderBackend)
    ↓
┌─────────────┬─────────────┐
│ Vulkan后端  │ OpenGL后端  │
└─────────────┴─────────────┘
    ↓               ↓
FSR SDK         FSR SDK
```

---

## 四、FSR 开发规范

### 4.1 架构概览

```
Minecraft 渲染 → 拦截 (OpenGL) → Vulkan FSR 处理 → 输出 (OpenGL) → 显示
```

### 4.2 渲染管线 (FSR-01 ~ FSR-05)

**FSR-01: 渲染管线**
- OpenGL 渲染帧缓冲
- 拦截并传输到 Vulkan
- Vulkan 执行 FSR 处理/帧生成
- 输出回 OpenGL
- OpenGL 显示

**FSR-02: 纹理传输**
- 双向传输（OpenGL→Vulkan、Vulkan→OpenGL）
- 使用 `VkExternalMemoryImageCreateInfo`
- 使用 `VkExternalMemoryHandleTypeFlags`
- 格式：`VK_FORMAT_R8G8B8A8_UNORM`

**FSR-03: 同步机制**
- `renderCompleteSem`：OpenGL 渲染完成信号
- `fsrCompleteSem`：FSR 处理完成信号
- 使用 `GL_KHR_gl_external_memory_semaphore`
- 使用 `VK_KHR_external_semaphore_win32`

**FSR-04: 图像布局转换**
- 转换：`VK_IMAGE_LAYOUT_GENERAL` → `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`
- 使用 `vkCmdPipelineBarrier`
- 正确设置 `srcAccessMask` 和 `dstAccessMask`

**FSR-05: JNI 桥接**
- Java 端：`ZeroCopyFSRRenderer` 类
- C++ 端：`nativeRunFSR` JNI 方法
- 使用零拷贝方式传递 OpenGL-Vulkan 共享资源

### 4.3 FSR 技术要点

#### FSR vs AI超分区别

| 特性 | FSR (EASU/RCAS) | AI超分 (FSR3/FSR4 ML) |
|------|-----------------|------------------------|
| **类型** | 纯空间上采样 | 时序/AI上采样 |
| **depth-buffer** | **不需要** | 需要 |
| **motion-vector** | 可选 | 必须 |
| **PSNR目标** | 30-35 dB | 35-40 dB |
| **SSIM目标** | 0.90-0.94 | 0.94-0.98 |

#### FSR EASU + RCAS 管线

- **EASU**：Edge-Adaptive Spatial Upsampling
  - 输入：低分辨率颜色缓冲 (如 1080p)
  - 输出：高分辨率上采样帧 (如 4K)
  - **无需 depth-buffer**
  - **无需 motion-vector**（除非使用 FSR3 temporal 模式）

- **RCAS**：Robust Contrast-Adaptive Sharpening
  - 可选后处理锐化
  - 输入：EASU 输出帧
  - 参数：锐度档位 0.0 ~ 2.0

#### 支持的输入格式

| 格式 | 支持 | 说明 |
|------|------|------|
| HDR10 (RGBA16F) | ✓ | 推荐 |
| HLG (RGBA16F) | ✓ | 需设置正确的 color range |
| SDR (RGBA8) | ✓ | 降级支持 |
| R11G11B10F | ✓ | 性能最优 |

#### 动态分辨率缩放 (DRS)
- 支持运行时切换渲染分辨率
- 范围：50% ~ 100%
- 切换延迟：< 1 帧

### 4.4 FSR 版本管理

- **FSR 1.0** - 空间上采样
- **FSR 2.0** - 时域上采样
- **FSR 3.0** - 帧生成
- **FSR 4.0** - AI 超分

支持运行时版本切换，切换时需等待 GPU 空闲。

---

## 五、Vulkan 开发规范

### 5.1 内存管理

- 使用 `VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT`
- 正确设置内存属性（DEVICE_LOCAL、HOST_VISIBLE）
- 避免内存泄漏
- 使用 RAII 封装 Vulkan 资源

### 5.2 命令缓冲区

- 使用 `ONE_TIME_SUBMIT_BIT` 优化一次性提交
- 正确调用 `EndCommandBuffer`
- 使用后调用 `FreeCommandBuffers`
- 使用命令缓冲池管理

### 5.3 管线屏障

- 正确设置 `srcAccessMask` 和 `dstAccessMask`
- 正确设置 `srcStageMask` 和 `dstStageMask`
- 确保正确的执行顺序

### 5.4 同步原语

- 使用 Fence 等待 GPU 完成
- 避免 CPU-GPU 同步阻塞
- 使用 Timeline Semaphore 进行跨队列同步
- Fence 超时处理：创建新 Fence 或降级

### 5.5 错误检查

```cpp
#define VK_CHECKRESULT(cmd) \
    do { \
        VkResult result = cmd; \
        if (result != VK_SUCCESS) { \
            LOG_ERROR("Vulkan 错误: %s, 错误码: %d", #cmd, result); \
            return false; \
        } \
    } while(0)
```

### 5.6 Pipeline Cache

- 使用 Pipeline Cache 加速创建
- Cache 文件存储在用户目录下
- 定期检查 Cache 有效性

---

## 六、OpenGL-Vulkan 互操作

### 6.1 OpenGL 端

```cpp
// 创建内存对象
glCreateMemoryObjectsEXT(1, &memoryObject);
glImportMemoryWin32HandleEXT(memoryObject, size, handleType, handle);
glTextureStorageMem2DEXT(texture, levels, internalFormat, width, height, memoryObject, offset);
```

### 6.2 信号量

```cpp
// 创建信号量
glCreateSemaphoresEXT(1, &semaphore);
glImportSemaphoreWin32HandleEXT(semaphore, handleType, handle);
```

### 6.3 错误处理

- 每次 OpenGL 调用后检查 `glGetError()`
- 记录错误上下文
- 提供降级方案

### 6.4 资源绑定

```cpp
class GLVKResourceBinder {
    void RegisterTexture(GLuint glId, VkImage vkImage, VkDeviceMemory vkMemory);
    void UnregisterTexture(GLuint glId);
    void GarbageCollect();  // 延迟清理
};
```

### 6.5 零帧同步架构

**核心架构**
```
OpenGL 渲染 → GL Hijack 拦截 → GL-VK Interop 传输 → Vulkan FSR 处理 → 输出
```

**关键组件**
| 组件 | 文件 | 功能 |
|------|------|------|
| GL Hijack Layer | `gl_hijack_layer.cpp` | 透明拦截 OpenGL 帧缓冲 |
| Zero Frame Sync | `zero_frame_sync.cpp` | 三缓冲 + Timeline Semaphore |
| GL-VK Interop | `gl_vk_interop.cpp` | OpenGL/Vulkan 资源互操作 |

**同步原理**
1. **预热阶段**：创建 3 个 VkImage 缓冲，初始化 Timeline Semaphore
2. **运行阶段**：GL → PBO → VkImage → FSR → 显示
3. **切换延迟**：分辨率切换 < 1 帧，FSR 开关 < 1 帧

---

## 七、JNI 桥接规范

### 7.1 JNI 函数命名

```cpp
JNIEXPORT void JNICALL
Java_com_framegeneration_fsr3_FSR3Native_nativeInitialize(
    JNIEnv* env,
    jclass clazz,
    jint width,
    jint height
);
```

### 7.2 线程安全

- JNI 函数必须使用 mutex 保护共享数据
- 使用 `std::call_once` 初始化全局变量
- 避免在 JNI 函数中使用静态局部变量

### 7.3 错误处理

```cpp
JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSR3Native_nativeDispatch(
    JNIEnv* env,
    jobject thiz,
    jlong contextPtr
) {
    try {
        auto* context = reinterpret_cast<FSR3Context*>(contextPtr);
        if (!context) {
            LOG_ERROR("Context 指针为空");
            return JNI_FALSE;
        }
        return context->dispatch() ? JNI_TRUE : JNI_FALSE;
    } catch (const std::exception& e) {
        LOG_ERROR("JNI dispatch 异常: %s", e.what());
        return JNI_FALSE;
    }
}
```

### 7.4 资源生命周期

- **初始化**：`JNI_OnLoad` 时初始化全局资源
- **清理**：`JNI_OnUnload` 时清理所有资源
- **异常安全**：使用 try-catch 保护所有 JNI 函数

---

## 八、性能指标

### 8.1 帧率目标
- 基础：60 FPS
- 目标：120 FPS（开启帧生成）

### 8.2 延迟目标
- FSR 处理延迟 < 5ms
- 纹理传输延迟 < 2ms
- 总帧延迟 < 16ms
- 版本切换延迟 < 50ms

### 8.3 内存限制
- GPU 内存 < 512MB
- 系统内存 < 256MB

### 8.4 质量指标
- 1080p→4K PSNR: 30-35 dB（FSR 空间上采样）
- 1080p→4K SSIM: 0.90-0.94
- RCAS 边缘提升：5-10%

### 8.5 性能监控

```cpp
struct PerformanceStats {
    float fsrProcessingTime;  // FSR 处理时间
    float textureTransferTime; // 纹理传输时间
    float frameTime;          // 总帧时间
    size_t gpuMemoryUsage;    // GPU 内存使用
    size_t cpuMemoryUsage;    // CPU 内存使用
};
```

---

## 九、错误处理

### 9.1 错误分类

| 级别 | 说明 | 处理方式 |
|------|------|----------|
| **P0** | 阻塞性错误 | 立即修复，停止开发 |
| **P1** | 高优先级错误 | 本周内修复 |
| **P2** | 中优先级错误 | 本月内修复 |
| **P3** | 低优先级错误 | 长期跟进 |

### 9.2 错误处理模式

```cpp
class ErrorHandler {
public:
    enum class Severity { INFO, WARNING, ERROR, FATAL };
    
    void report(Severity severity, 
                const std::string& message,
                const std::string& file,
                int line);
    
    bool shouldContinue() const;
    void attemptRecovery();
};
```

### 9.3 降级策略

- **FSR3 不可用** → 降级到 FSR2
- **FSR2 不可用** → 降级到 FSR1
- **FSR1 不可用** → 使用原生渲染
- **Vulkan 不可用** → 使用 OpenGL 后端

### 9.4 错误日志

```cpp
LOG_ERROR("错误详情:\n"
          "  错误码: %d\n"
          "  函数: %s\n"
          "  文件: %s\n"
          "  行号: %d\n"
          "  消息: %s",
          errorCode, functionName, fileName, lineNumber, message);
```

---

## 十、线程安全

### 10.1 共享数据保护

- 所有共享数据必须用 `std::mutex` 保护
- 使用 `std::lock_guard` 或 `std::unique_lock`
- 避免死锁：按固定顺序加锁

### 10.2 原子操作

```cpp
std::atomic<bool> g_initialized{false};
std::atomic<int> g_frameCount{0};
```

### 10.3 FSR3 上下文调用

```cpp
class FSR3Context {
public:
    bool dispatch(const FrameData& frameData) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!initialized_) {
            return false;
        }
        return executeDispatch(frameData);
    }
    
private:
    std::mutex mutex_;
    bool initialized_{false};
};
```

### 10.4 线程池

- 使用线程池管理异步任务
- 避免频繁创建/销毁线程
- 线程数量根据 CPU 核心数动态调整

---

## 十一、资源管理

### 11.1 RAII 原则

```cpp
class VulkanBuffer {
public:
    VulkanBuffer(VkDevice device, VkDeviceSize size) 
        : device_(device) {
        VkBufferCreateInfo info = {};
        info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        info.size = size;
        vkCreateBuffer(device_, &info, nullptr, &buffer_);
    }
    
    ~VulkanBuffer() {
        if (buffer_ != VK_NULL_HANDLE) {
            vkDestroyBuffer(device_, buffer_, nullptr);
        }
    }
    
    // 禁止拷贝
    VulkanBuffer(const VulkanBuffer&) = delete;
    VulkanBuffer& operator=(const VulkanBuffer&) = delete;
    
    // 允许移动
    VulkanBuffer(VulkanBuffer&& other) noexcept;
    
private:
    VkDevice device_;
    VkBuffer buffer_{VK_NULL_HANDLE};
};
```

### 11.2 资源销毁顺序

1. 等待 GPU 完成（`vkDeviceWaitIdle`）
2. 销毁派生资源（ImageView、Framebuffer）
3. 销毁基础资源（Image、Buffer）
4. 销毁内存（DeviceMemory）
5. 销毁设备（Device）
6. 销毁实例（Instance）

### 11.3 延迟清理

```cpp
class CleanupQueue {
public:
    void schedule(VkImage image, VkDeviceMemory memory, uint32_t cleanupFrame) {
        queue_.push_back({image, memory, cleanupFrame});
    }
    
    void garbageCollect(uint32_t currentFrame) {
        auto it = queue_.begin();
        while (it != queue_.end()) {
            if (currentFrame >= it->cleanupFrame) {
                vkDestroyImage(device_, it->image, nullptr);
                vkFreeMemory(device_, it->memory, nullptr);
                it = queue_.erase(it);
            } else {
                ++it;
            }
        }
    }
    
private:
    struct CleanupEntry {
        VkImage image;
        VkDeviceMemory memory;
        uint32_t cleanupFrame;
    };
    
    std::deque<CleanupEntry> queue_;
};
```

---

## 十二、构建规范

### 12.1 构建系统

- **Java**: Gradle（`build.gradle`）
- **C++**: CMake（`CMakeLists.txt`）
- **着色器**: DXC / glslang

### 12.2 构建脚本

```powershell
# 完整构建
./build_full.ps1

# 原生代码构建
./build_native.ps1

# 简化原生构建
./build_native_simple.ps1

# Java 构建
./gradlew build
```

### 12.3 CMake 配置

```cmake
cmake_minimum_required(VERSION 3.20)
project(FSR3Mod LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 编译选项
add_compile_options(
    /W4           # 警告级别 4
    /WX-          # 警告不视为错误（开发阶段）
)

# 包含目录
target_include_directories(fsr3_native PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${VULKAN_SDK}/Include
    ${FIDELITYFX_SDK_DIR}/include
)
```

### 12.4 Gradle 配置

```groovy
plugins {
    id 'java'
    id 'net.minecraftforge.gradle' version '[6.0,6.2)'
}

minecraft {
    mappings channel: 'official', version: '1.20.1'
    runs {
        client {
            workingDirectory project.file('run')
            property 'forge.logging.markers', 'REGISTRIES'
            property 'forge.logging.console.level', 'debug'
        }
    }
}

dependencies {
    minecraft 'net.minecraftforge:forge:1.20.1-47.4.16'
}
```

### 12.5 构建验证

```powershell
# 验证 C++ 编译
cd src\main\cpp\build
cmake --build . --config Release

# 验证 Java 编译
./gradlew build

# 预期结果：
# ✅ C++ DLL 生成成功
# ✅ Java JAR 生成成功
# ✅ 无错误
# ✅ 警告 < 10
```

---

## 十三、测试规范

### 13.1 测试分类

| 类型 | 框架 | 覆盖范围 |
|------|------|----------|
| **单元测试** | Google Test (C++) / JUnit (Java) | 函数级 |
| **集成测试** | 手动测试 | 模块级 |
| **性能测试** | 自定义 Benchmark | 系统级 |

### 13.2 单元测试

```cpp
TEST(FSR3Context, Initialize) {
    FSR3Config config = {};
    config.renderWidth = 1920;
    config.renderHeight = 1080;
    
    FSR3Context context;
    EXPECT_TRUE(context.initialize(config));
    EXPECT_TRUE(context.isInitialized());
}

TEST(FSR3Context, DispatchWithNullFrameData) {
    FSR3Context context;
    context.initialize(defaultConfig);
    
    EXPECT_FALSE(context.dispatch(FrameData{}, VK_NULL_HANDLE));
}
```

### 13.3 集成测试

- FSR 开关切换测试
- 分辨率切换测试
- 版本切换测试
- 长时间运行测试（内存泄漏检测）

### 13.4 性能测试

```cpp
BENCHMARK(FSR3_Upscale_1080p_to_4K) {
    auto start = std::chrono::high_resolution_clock::now();
    context->upscale(input, output);
    auto end = std::chrono::high_resolution_clock::now();
    
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);
    EXPECT_LT(duration.count(), 5);  // < 5ms
}
```

### 13.5 测试覆盖率目标

| 模块 | 目标覆盖率 |
|------|----------|
| FSR核心计算 | 95% |
| 资源管理 | 90% |
| 同步原语 | 85% |
| JNI桥接 | 80% |

---

## 十四、代码审查

### 14.1 审查清单

- [ ] **功能正确性**（逻辑、边界条件、异常处理）
- [ ] **性能**（算法复杂度、内存使用）
- [ ] **线程安全**（锁、原子操作）
- [ ] **资源管理**（RAII、内存泄漏）
- [ ] **错误处理**（API 检查、降级机制）
- [ ] **代码规范**（命名、注释、格式）
- [ ] **文档**（注释、README）

### 14.2 审查流程

1. **开发者自检**
   - 编译通过
   - 运行测试
   - 检查清单

2. **Peer Review**
   - 另一位开发者审查
   - 提出修改建议
   - 修改后重新审查

3. **Tech Lead 审查**
   - 架构合理性
   - 代码质量
   - 性能影响

### 14.3 审查标准

- **P0 问题**：必须立即修复
- **P1 问题**：合并前修复
- **P2 问题**：后续迭代修复
- **P3 问题**：记录技术债务

---

## 十五、Git 工作流

### 15.1 分支策略

- `main` - 主分支，稳定版本
- `develop` - 开发分支
- `feature/<name>` - 功能分支
- `fix/<name>` - 修复分支
- `docs/<name>` - 文档分支

### 15.2 提交规范

```
<type>(<scope>): <subject>

<body>

<footer>
```

**Type**:
- `feat`: 新功能
- `fix`: 修复 bug
- `docs`: 文档
- `style`: 代码格式
- `refactor`: 重构
- `test`: 测试
- `chore`: 构建/工具

**示例**:
```
fix(vulkan): 修复 GPU 设备选择逻辑

- 跳过虚拟 GPU（OrayIddDriver, Todesk, GameViewer）
- 优先选择独立显卡
- 添加设备类型日志

Fixes: #123
Tested: NVIDIA RTX 4070 Ti SUPER
```

### 15.3 PR 规范

- **标题**：遵循提交规范
- **描述**：
  - 修改内容
  - 修改原因
  - 测试结果
  - 影响范围
- **标签**：`feature`、`bugfix`、`documentation` 等

---

## 十六、CI/CD 规范

### 16.1 GitHub Actions

```yaml
name: Build and Lint

on: [push, pull_request]

jobs:
  lint:
    runs-on: windows-latest
    steps:
      - uses: actions/checkout@v3
      - name: Run clang-tidy
        run: |
          find src -name "*.cpp" -o -name "*.h" | 
          xargs clang-tidy -header-filter='.*' 2>&1 | 
          tee clang-tidy.log
      - name: Check warnings
        run: |
          if grep -q "warning:" clang-tidy.log; then
            echo "Clang-tidy warnings found!"
            exit 1
          fi

  build:
    needs: lint
    runs-on: windows-latest
    steps:
      - uses: actions/checkout@v3
      - name: Configure CMake
        run: cmake -B build -G "Visual Studio 17 2022" -A x64
      - name: Build
        run: cmake --build build --config Release
      - name: Build Java
        run: ./gradlew build
```

### 16.2 构建矩阵

| 配置 | 值 |
|------|------|
| **编译器** | MSVC 2022, GCC 12, Clang 15 |
| **C++ 标准** | C++17, C++20 |
| **构建类型** | Debug, Release |
| **平台** | Windows x64 |

### 16.3 质量门禁

- 编译错误：0
- 编译警告：< 10
- 测试覆盖率：> 80%
- clang-tidy 警告：0

---

## 十七、文档规范

### 17.1 文档分类

| 类型 | 位置 | 说明 |
|------|------|------|
| **API 文档** | 代码注释 | Doxygen/Javadoc |
| **用户文档** | `docs/` | 使用说明 |
| **开发文档** | `docs/` | 架构设计 |
| **规范文档** | 根目录 | 本文件 |

### 17.2 Doxygen 注释

```cpp
/**
 * @brief 初始化 FSR3 上下文
 * @param config 配置参数
 * @return true 初始化成功
 * @return false 初始化失败
 * 
 * @note 必须在调用 dispatch 之前调用
 * @warning 线程不安全，需要调用方加锁
 */
bool initialize(const FSR3Config& config);
```

### 17.3 Javadoc 注释

```java
/**
 * FSR3 帧生成管理器
 * 
 * <p>负责管理 FSR3 帧生成的完整生命周期，包括：
 * <ul>
 *   <li>初始化 Vulkan 设备</li>
 *   <li>创建 FSR3 上下文</li>
 *   <li>执行帧生成</li>
 *   <li>资源清理</li>
 * </ul>
 * 
 * @author FrameGeneration Team
 * @since 1.0
 */
public class FSR3Manager {
    // ...
}
```

---

## 十八、技术债务管理

### 18.1 技术债务分类

| 级别 | 说明 | 处理时限 |
|------|------|----------|
| **P0** | 阻塞性债务 | 立即处理 |
| **P1** | 高优先级债务 | 1 周内 |
| **P2** | 中优先级债务 | 1 月内 |
| **P3** | 低优先级债务 | 长期跟进 |

### 18.2 常见技术债务

- 重复代码（DRY 原则）
- 复杂函数（超过 200 行）
- 硬编码配置
- 缺失错误处理
- 性能瓶颈

### 18.3 债务跟踪

使用 `TECHNICAL_DEBT_PLAN.md` 和 `TECHNICAL_DEBT_STATUS.md` 跟踪：

| 债务 | 优先级 | 状态 | 负责人 | 截止日期 |
|------|--------|------|--------|----------|
| JNI 全局变量管理 | P0 | ✅ 已解决 | - | 2026-03-30 |
| C 风格类型转换 | P1 | 🔄 进行中 | - | 2026-04-15 |
| 编译警告清理 | P2 | ⏸️ 待开始 | - | 2026-04-30 |

---

## 十九、问题追踪

### 19.1 Bug 分类

| 级别 | 说明 | 响应时间 |
|------|------|----------|
| **P0** | 崩溃、数据丢失 | 立即响应 |
| **P1** | 功能异常、性能下降 | 24 小时内 |
| **P2** | 小问题、UI 问题 | 1 周内 |
| **P3** | 优化建议 | 长期跟进 |

### 19.2 Bug 报告模板

```markdown
## Bug 描述
[简要描述问题]

## 复现步骤
1. [步骤1]
2. [步骤2]
3. [步骤3]

## 预期行为
[应该发生什么]

## 实际行为
[实际发生了什么]

## 环境信息
- 操作系统: Windows 11
- GPU: NVIDIA RTX 4070 Ti SUPER
- Minecraft 版本: 1.20.1
- Mod 版本: 1.2.0

## 日志
[相关日志输出]

## 截图/视频
[如有]
```

### 19.3 Bug 跟踪文件

- `BUG_TRACKING.md` - Bug 追踪记录
- `FIXES_APPLIED.md` - 已修复问题记录

---

## 二十、部署规范

### 20.1 构建产物

```
build/libs/framegeneration-1.2.0.jar
├── META-INF/
│   └── mods.toml
├── com/framegeneration/
│   ├── FSR3Mod.class
│   └── ...
├── fsr3_vulkanmod.dll
├── ffx_fsr3_api_vk.dll
└── ffx_fsr3_api.dll
```

### 20.2 部署步骤

```powershell
# 1. 构建
./build_full.ps1

# 2. 验证
./gradlew test

# 3. 部署到 Minecraft
./DEPLOY_TO_MINECRAFT.ps1

# 目标目录:
# C:\Users\<user>\.minecraft\versions\1.20.1-Forge_47.4.16\mods\
```

### 20.3 版本管理

- **版本号**：`MAJOR.MINOR.PATCH`
- **发布说明**：`releases/` 目录
- **备份**：部署前备份旧版本

### 20.4 验证清单

- [ ] JAR 文件生成成功
- [ ] DLL 文件包含在 JAR 中
- [ ] mods.toml 配置正确
- [ ] Mixin 配置正确
- [ ] 无运行时错误
- [ ] FSR 功能正常
- [ ] 性能达标

---

## 附录 A: 常见问题 (FAQ)

### Q1: Vulkan 初始化失败？
**A**: 检查 GPU 驱动是否安装，Vulkan SDK 版本是否兼容。

### Q2: FSR 处理后画面模糊？
**A**: 检查渲染分辨率设置，调整 RCAS 锐度参数。

### Q3: 帧率不稳定？
**A**: 检查线程安全，确保 FSR3 上下文调用加锁。

### Q4: 内存泄漏？
**A**: 使用 RAII 管理资源，检查资源释放顺序。

---

## 附录 B: 参考文档

- [FidelityFX SDK 文档](https://gpuopen.com/fidelityfx-sdk/)
- [Vulkan 规范](https://www.khronos.org/vulkan/)
- [JNI 规范](https://docs.oracle.com/javase/8/docs/technotes/guides/jni/)
- [Google C++ Style Guide](https://google.github.io/styleguide/cppguide.html)
- [CMake Best Practices](https://cmake.org/cmake/help/book/mastering-cmake/)

---

## 附录 C: 变更日志

| 版本 | 日期 | 变更内容 |
|------|------|----------|
| v1.0 | 2026-04-16 | 初始版本，整合所有规范 |

---

**文档维护者**: FrameGeneration Team  
**最后审核**: 2026-04-16  
**下次审核**: 2026-05-16
