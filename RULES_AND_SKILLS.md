# FSR3 Frame Generation Mod - 规则与技能汇总

> **注意**: 本文档已整合到 [PROJECT_SPEC.md](file:///c:/Users/34730/Desktop/framegeneration/PROJECT_SPEC.md) 中。
> 该文件包含项目的完整规范，包括规则、编码标准、架构设计、构建、测试、审查等所有内容。
> 
> **本文档保留作为快速参考，详细规范请查阅 PROJECT_SPEC.md**

本文档整理项目所有规则和技能，方便快速查阅。

---

## 📋 一、核心规则 (P0 Rules)

### 规则1: 保护隐私
- 代码、配置文件、日志中**不得包含任何个人信息**（姓名、IP、邮箱、电话、地址、QQ、微信等）
- 所有占位符使用通用术语（如 `yourname`、`user@example.com`）

### 规则2: 原创性
- **不得直接复制其他开源项目的代码**
- 可参考思路，但实现必须独立编写
- 若需借鉴，必须保留原注释并遵守原许可证，且仅限少量片段

### 规则3: 真实可运行
- **禁止任何占位符、TODO注释、模拟实现**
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

## 🛠️ 二、编码规范

### 代码质量要求
- **函数长度**：单个函数不超过 200 行
- **代码拆分**：超过 200 行的文件应拆分
- **禁止内容**：
  - ❌ TODO/FIXME/XXX/HACK 注释
  - ❌ 空函数或返回固定值
  - ❌ 硬编码路径（如 `C:\Users\...`）
  - ❌ 个人信息
  - ❌ 未使用的导入/变量
  - ❌ 未检查的 API 调用
  - ❌ 资源泄漏

### 命名规范
- **JNI函数**：`Java_com_package_Class_nativeMethodName`
- **Vulkan对象**：`g_vkObjectName()` 或 `_objectName()`
- **常量**：`MAX_*`, `VK_*`, `GL_*` 前缀
- **布尔变量**：`m_is*`, `m_has*`, `bEnabled`

### 日志规范
- `LOG_INFO`: 重要信息
- `LOG_DEBUG`: 调试信息
- `LOG_WARN`: 警告信息
- `LOG_ERROR`: 错误信息（必须包含上下文）

### 注释规范
- 公共 API 使用 Javadoc/Doxygen
- 注释解释"为什么"而非"做什么"
- 中文注释用于核心逻辑说明

---

## 🔧 三、FSR3 VulkanMod 开发规则

### 架构概览
```
Minecraft 渲染 → 拦截 (OpenGL) → Vulkan FSR 处理 → 输出 (OpenGL) → 显示
```

### 核心流程 (FSR-01 ~ FSR-05)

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
- 流程：GL 渲染 → VK 传输 → VK 处理 → GL 显示

**FSR-04: 图像布局转换**
- 转换：`VK_IMAGE_LAYOUT_GENERAL` → `VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL`
- 使用 `vkCmdPipelineBarrier`
- 正确设置 `srcAccessMask` 和 `dstAccessMask`
- 确保正确的执行顺序

**FSR-05: JNI 桥接**
- Java 端：`ZeroCopyFSRRenderer` 类
- C++ 端：`nativeRunFSR` JNI 方法
- 使用零拷贝方式传递 OpenGL-Vulkan 共享资源

### Vulkan 开发规范

**内存管理**
- 使用 `VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT`
- 正确设置内存属性（DEVICE_LOCAL、HOST_VISIBLE）
- 避免内存泄漏

**命令缓冲区**
- 使用 `ONE_TIME_SUBMIT_BIT` 优化一次性提交
- 正确调用 `EndCommandBuffer`
- 使用后调用 `FreeCommandBuffers`

**管线屏障**
- 正确设置 `srcAccessMask` 和 `dstAccessMask`
- 正确设置 `srcStageMask` 和 `dstStageMask`
- 确保正确的执行顺序

**同步原语**
- 使用 Fence 等待 GPU 完成
- 避免 CPU-GPU 同步阻塞
- 使用 Timeline Semaphore 进行跨队列同步

### OpenGL-Vulkan 互操作

**OpenGL 端**
- 使用 `glCreateMemoryObjectsEXT`
- 使用 `glImportMemoryWin32HandleEXT`
- 使用 `glTextureStorageMem2DEXT`
- 使用 `glCreateTextures`

**信号量**
- 使用 `glCreateSemaphoresEXT`
- 使用 `glImportSemaphoreWin32HandleEXT` 导入 Vulkan 信号量
- 句柄类型：`GL_HANDLE_TYPE_OPAQUE_WIN32_EXT`

**错误处理**
- 每次 OpenGL 调用后检查 `glGetError()`
- 记录错误上下文
- 提供降级方案

### 零帧同步架构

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
1. **预热阶段**（应用启动时）：
   - 创建 3 个 VkImage 缓冲
   - 初始化 Timeline Semaphore
   - **不阻塞应用渲染**

2. **运行阶段**：
   - GL 渲染 → 写入 PBO
   - VK 异步传输 → PBO → VkImage
   - VK FSR 处理 → 独立 compute queue
   - **GL 和 VK 完全异步，无锁等待**

3. **切换延迟目标**：
   - 渲染分辨率切换：< 1 帧
   - FSR 开关切换：< 1 帧
   - 质量档位切换：< 2 帧

---

## ⚡ 四、性能指标

### 帧率目标
- 基础：60 FPS
- 目标：120 FPS（开启帧生成）

### 延迟目标
- FSR 处理延迟 < 5ms
- 纹理传输延迟 < 2ms
- 总帧延迟 < 16ms

### 内存限制
- GPU 内存 < 512MB
- 系统内存 < 256MB

### 质量指标
- 1080p→4K PSNR: 30-35 dB（FSR 空间上采样）
- 1080p→4K SSIM: 0.90-0.94
- RCAS 边缘提升：5-10%

---

## 🎯 五、FSR 技术要点

### FSR vs AI超分区别

| 特性 | FSR (EASU/RCAS) | AI超分 (FSR3/FSR4 ML) |
|------|-----------------|------------------------|
| **类型** | 纯空间上采样 | 时序/AI上采样 |
| **depth-buffer** | **不需要** | 需要 |
| **motion-vector** | 可选 | 必须 |
| **PSNR目标** | 30-35 dB | 35-40 dB |
| **SSIM目标** | 0.90-0.94 | 0.94-0.98 |

### FSR EASU + RCAS 管线

- **EASU**：Edge-Adaptive Spatial Upsampling
  - 输入：低分辨率颜色缓冲 (如 1080p)
  - 输出：高分辨率上采样帧 (如 4K)
  - **无需 depth-buffer**（FSR 是纯空间上采样）
  - **无需 motion-vector**（除非使用 FSR3/FSR3.1 temporal 模式）

- **RCAS**：Robust Contrast-Adaptive Sharpening
  - 可选后处理锐化
  - 输入：EASU 输出帧
  - 参数：锐度档位 0.0 ~ 2.0

### 支持的输入格式

| 格式 | 支持 | 说明 |
|------|------|------|
| HDR10 (RGBA16F) | ✓ | 推荐 |
| HLG (RGBA16F) | ✓ | 需设置正确的 color range |
| SDR (RGBA8) | ✓ | 降级支持 |
| R11G11B10F | ✓ | 性能最优 |

### 动态分辨率缩放 (DRS)
- 支持运行时切换渲染分辨率
- 范围：50% ~ 100%（渲染分辨率 / 显示器分辨率）
- 切换延迟：< 1 帧

---

## 🔌 六、技能系统

### 已安装技能

#### 1. FSR4 图形渲染开发 (`fsr4-development`)

**描述**：FSR4图形渲染开发助手。提供ML推理优化、Vulkan后端开发、错误恢复、性能优化等服务。

**核心能力**：
1. **ML推理优化**
   - MLSRBuffer缓冲区管理
   - ONNX推理引擎优化（预热、批处理、异步推理）
   - 张量格式转换（NHWC ↔ NCHW、量化/反量化）
   - 性能统计（P50/P95/P99延迟、吞吐量监控）

2. **Vulkan后端开发**
   - Pipeline Cache优化加速
   - Descriptor Set管理
   - Command Buffer池化
   - 异步Compute队列利用
   - Cooperative Matrix支持检测

3. **错误恢复与降级**
   - 多级降级策略：EASU Classic → Bilinear → CopyOnly
   - 自动恢复机制（Pipeline重建重试）
   - 错误状态机：OK → SoftError → HardError → Recovering
   - 回调通知系统

4. **硬件适配**
   - AMD GPU检测（RDNA3/RDNA4特性识别）
   - FP8 vs INT8模型自动选择
   - Float16/Int8/CoopMatrix特性检测
   - 设备选择优化

**触发条件**：
- ML推理优化相关问题
- Vulkan开发相关问题
- 错误处理和降级策略
- 性能调优和缓存优化
- 硬件适配和设备选择
- FSR4/Vulkan代码审查
- GL-VK互操作问题
- FSR集成问题

**代码规范**：
- 使用Vulkan错误检查宏：`VK_CHECKRESULT()`
- 日志前缀：`[FSR4 Vulkan]` / `[FSR4 ONNX]` / `[GL-VK Interop]`
- 内存分配使用Memory Property Flags组合
- Pipeline创建使用Pipeline Cache加速
- 持续监控errorState和consecutiveErrors
- GL劫持回调使用线程安全设计（mutex保护）

**常见问题处理**：

| 问题 | 解决方案 |
|------|----------|
| Pipeline创建失败 | 检查shader编译错误，启用pipeline cache |
| 推理延迟过高 | 启用warmup，使用persistent mapping，检查GPU利用率 |
| 连续错误触发降级 | 检查error callback，分析错误日志，调整maxConsecutiveErrors |
| 内存分配失败 | 检查memory properties，确保device local + host visible |
| GL帧传输卡顿 | 检查Timeline Semaphore状态，确保异步传输 |
| 零帧切换不生效 | 检查三缓冲状态，验证ping-pong索引更新 |

**平台支持**：

| 平台 | API 版本 | 最低驱动 |
|------|----------|----------|
| NVIDIA | Vulkan 1.2+ | 512.15 |
| AMD | Vulkan 1.2+ | 22.5.1 |
| Intel | Vulkan 1.2+ | 30.0.101.x |
| Windows | OpenGL 4.6 | - |

#### 2. 量子技能库 (`quantum-skills`)

**描述**：原子化的技能组织方法，每个技能都是最小化、可复用、单一职责的能力单元。

**技能分类**：

**Level 1: 基础设施 (Foundation)**
| 技能 | 描述 | 适用场景 |
|------|------|----------|
| file-create | 如何创建合适的文件 | 需要创建新文件时 |
| file-structure | 如何组织文件结构 | 项目架构设计 |
| path-management | 如何管理路径 | 路径配置和引用 |

**Level 2: 代码编写 (Code Writing)**
| 技能 | 描述 | 适用场景 |
|------|------|----------|
| scaffold | 如何搭建代码脚手架 | 项目启动 |
| class-design | 如何设计类结构 | 面向对象设计 |
| function-impl | 如何实现函数 | 函数编写 |

**Level 3: 错误预防 (Error Prevention)**
| 技能 | 描述 | 适用场景 |
|------|------|----------|
| null-safety | 如何避免空指针 | 所有 C++ 代码 |
| bounds-check | 如何进行边界检查 | 数组、容器操作 |
| type-safety | 如何保证类型安全 | 泛型、类型转换 |

**Level 4: 代码优化 (Optimization)**
| 技能 | 描述 | 适用场景 |
|------|------|----------|
| formatting | 如何格式化代码 | 代码排版 |
| naming | 如何命名标识符 | 所有标识符命名 |

**Level 5: 领域特定 (Domain)**
| 技能 | 描述 | 适用场景 |
|------|------|----------|
| vulkan-basics | Vulkan 开发要点 | Vulkan 相关开发 |
| fsr-integration | FSR 集成技巧 | FSR 功能开发 |

**使用顺序**：
1. 先使用 Level 1 技能（基础设施）
2. 再使用 Level 2 技能（代码编写）
3. 然后使用 Level 3 技能（错误预防）
4. 接着使用 Level 4 技能（代码优化）
5. 最后使用 Level 5 技能（领域特定）

---

## 📁 七、文件结构

### 规则文件位置
- **核心规则**：系统提示中的"个人规则"部分
- **项目规则**：`.clinerules/` 目录下
  - `fsr3-mod-rules.md` - FSR3 VulkanMod 项目规则
  - `fsr3-development-rules.md` - 开发规则（JNI/Vulkan）
  - `fsr3-dev-guidelines.md` - 开发指南
  - `code-writing-guidelines.md` - 代码编写指南
  - `code-editing-guidelines.md` - 代码编辑指南

### 技能文件位置
- **FSR4技能**：`.trae/skills/fsr4-development/SKILL.md`
- **量子技能库**：`.trae/quantum-skills/README.md`

### 关键源文件
| 模块 | 文件路径 |
|------|----------|
| Vulkan后端 | `src/main/cpp/fsr3_vulkan_backend.cpp` |
| GL劫持层 | `src/main/cpp/gl_hijack_layer.cpp` |
| 零帧同步 | `src/main/cpp/zero_frame_sync.cpp` |
| GL-VK互操作 | `src/main/cpp/gl_vk_interop.cpp` |
| FSR核心 | `src/main/cpp/fsr3_*.cpp` |
| JNI桥接 | `src/main/cpp/fsr3_jni_bridge.cpp` |

---

## ✅ 八、验证清单

### 代码提交前检查
- [ ] 无 TODO/FIXME/XXX/HACK 注释
- [ ] 所有 API 调用都有错误检查
- [ ] 所有指针都检查 null
- [ ] 无硬编码路径
- [ ] 无个人信息
- [ ] 遵循 RAII 原则
- [ ] 线程安全（mutex 保护）
- [ ] 资源正确释放

### 编译检查
- [ ] C++ 代码可编译（Visual Studio）
- [ ] Java 代码可编译（Gradle）
- [ ] 着色器可编译（DXC/glslang）
- [ ] 无警告信息

### 运行检查
- [ ] JNI 加载成功
- [ ] Vulkan 初始化成功
- [ ] OpenGL-Vulkan 互操作正常
- [ ] FSR 处理正常
- [ ] 无内存泄漏
- [ ] 性能达标

---

## 🔗 九、开发工具链

### 构建系统
- **Java**: Gradle（`build.gradle`）
- **C++**: CMake（`CMakeLists.txt`）
- **着色器**: DXC / glslang

### 构建脚本
- `build_full.ps1` - 完整构建
- `build_native.ps1` - 原生代码构建
- `build_native_simple.ps1` - 简化原生构建

### 部署
- `DEPLOY_TO_MINECRAFT.ps1` - 部署到 Minecraft

---

## 📝 十、注意事项

1. **Visual Studio**：系统已安装 Visual Studio，C++ 编译使用 VS 工具链
2. **CMake**：已安装，用于 C++ 项目构建
3. **Minecraft 版本**：支持 1.16.5、1.18.2、1.20.1
4. **Mod Loader**：Fabric、Forge（待实现）

### 安全注意事项
- 不要硬编码路径，使用相对路径或配置
- Pipeline cache路径使用相对于用户目录的位置
- 错误消息不要包含敏感信息
- 内存释放遵循Vulkan规范（先buffer后memory）
- GL劫持层使用线程安全的回调机制

---

*文档生成时间：2026-04-16*
*最后更新：2026-04-16*
