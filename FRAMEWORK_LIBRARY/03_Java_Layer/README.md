# 03_Java_Layer - Java 层

## 目录文件

| 文件 | 描述 |
|------|------|
| [entry-point.md](entry-point.md) | 模组主入口 |
| [config.md](config.md) | 配置系统 |
| [unified-manager.md](unified-manager.md) | FSR 统一管理器 |
| [adapter.md](adapter.md) | FSR 版本适配器 |
| [frame-generator.md](frame-generator.md) | FSR3 帧生成器 |
| [commands.md](commands.md) | 命令系统 |

---

## 概述

Java 层是 Minecraft 模组的入口，包含：
- 模组主入口和生命周期管理
- 用户配置界面和持久化
- FSR 版本协调和帧生成控制
- 与 C++ JNI 的交互接口

---

## 实际 Java 源文件

> 以下文件存在于 `src/main/java/com/framegeneration/` 但尚未在文档中详细描述

| 文件 | 行数 | 状态 | 描述 |
|------|------|------|------|
| `fsr3/FSR3Native.java` | 2629 | ✅ | JNI 本地接口 |
| `fsr3/OptimizedGLVulkanFSR.java` | 2517 | ✅ | 优化的 GL/VK FSR 渲染器 |
| `fsr3/FSR3GLVulkanInterop.java` | 1785 | ✅ | GL/VK 互操作 |
| `render/FSRRenderer.java` | 1282 | 🔶 | FSR 渲染器 |
| `render/FSRShaderManager.java` | 931 | 🔶 | Shader 管理器 |
| `fsr3/coordinator/FSR3RenderCoordinator.java` | 807 | 🔶 | 渲染协调器 |
| `render/FSRFrameBuffer.java` | 784 | 🔶 | 帧缓冲管理 |
| `fsr3/FSR3DepthBuffer.java` | 777 | 🔶 | 深度缓冲 |
| `fsr3/FSR4Manager.java` | 729 | 🔶 | FSR4 管理器 |
| `fsr3/HybridFSR4Manager.java` | 720 | 🔶 | 混合 FSR4 管理器 |
| `fsr3/FSR3MotionVectorManager.java` | 720 | 🔶 | 运动向量管理 |
| `fsr3/FSR3MotionVectors.java` | 678 | 🔶 | 运动向量数据 |
| `fsr3/FSR3ReactiveMaskManager.java` | 658 | 🔶 | 响应掩码管理 |
| `fsr3/ZeroCopyFrameSync.java` | 599 | ✅ | 零拷贝帧同步 |
| `fsr3/FSRHardwareManager.java` | 613 | 🔶 | 硬件管理 |
| `fsr3/FSR3ShaderManager.java` | 688 | 🔶 | Shader 管理 |

---

## 实际 Java 包结构

```
src/main/java/com/framegeneration/
├── FrameGenerationMod.java          # 主入口
├── command/                        # 命令系统
│   └── FSR3Commands.java
├── config/                         # 配置系统
│   ├── FSR3Config.java
│   ├── FSR3ConfigScreen.java
│   ├── FSR3Constants.java
│   └── PathConstants.java
├── fsr/                           # FSR 统一接口
│   ├── FSRAdapter.java
│   ├── FSR2Context.java
│   ├── FSRNative.java
│   └── FSRUnifiedManager.java
├── fsr3/                          # FSR3 核心实现
│   ├── FSR3Manager.java
│   ├── FSR3Native.java           # JNI 接口 (2629行)
│   ├── FSR3GLVulkanInterop.java  # GL/VK 互操作 (1785行)
│   ├── FSR4Manager.java
│   ├── HybridFSR4Manager.java
│   ├── OptimizedGLVulkanFSR.java # 优化渲染器 (2517行)
│   ├── ZeroCopyFrameSync.java    # 零拷贝同步 (599行)
│   ├── FSR3MotionVectorManager.java
│   ├── FSR3DepthBuffer.java
│   └── coordinator/
│       └── FSR3RenderCoordinator.java
├── render/                        # 渲染系统
│   ├── FSRRenderer.java
│   ├── FSRShaderManager.java
│   └── FSRFrameBuffer.java
└── mixin/                         # Mixin 注入
    ├── MixinGameRenderer.java
    └── MixinUnifiedFSRRender.java
```

---

## 实现状态提醒

> **注意**: 本模块文档中部分内容为框架占位，实际实现可能分散在多个 Java 文件中。
> 详细实现状态请查看 [IMPLEMENTATION_STATUS.md](../IMPLEMENTATION_STATUS.md)
