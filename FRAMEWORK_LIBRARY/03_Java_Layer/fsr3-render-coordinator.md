# FSR3 Render Coordinator

## 概述

`FSR3RenderCoordinator.java` 实现了 FSR3 的渲染协调器，解决多个 Mixin 之间的初始化冲突和错误恢复。

**源码位置**: `src/main/java/com/framegeneration/fsr3/coordinator/FSR3RenderCoordinator.java`

---

## 设计策略

```
1. 统一初始化入口，避免重复初始化
2. 使用原子状态机管理初始化阶段
3. 协调所有 Mixin 的执行顺序
4. 完整的错误恢复和降级机制
```

---

## 初始化阶段

```java
public enum InitStage {
    NOT_STARTED,
    NATIVE_CHECKED,
    GPU_INIT,
    WINDOW_INIT,
    PIPELINE_INIT,
    RENDERER_INIT,
    READY,
    FAILED
}
```

---

## 降级级别

```java
public enum DegradationLevel {
    NONE(0),           // 完全正常
    GRACEFUL(1),       // 优雅降级（禁用帧生成）
    MINIMAL(2),        // 最小功能（仅上采样）
    FALLBACK(3),      // 回退到基础实现
    DISABLED(4);       // 完全禁用

    private final int level;

    public int getLevel() {
        return level;
    }

    public boolean isWorseThan(DegradationLevel other) {
        return this.level > other.level;
    }
}
```

---

## 错误类型

```java
public enum ErrorType {
    NATIVE_LOAD_FAILURE("Native library failed to load"),
    GPU_INIT_FAILURE("GPU initialization failed"),
    WINDOW_INIT_FAILURE("Window initialization failed"),
    PIPELINE_INIT_FAILURE("Render pipeline initialization failed"),
    RENDERER_INIT_FAILURE("Renderer initialization failed"),
    RESOLUTION_FAILURE("Resolution change handling failed"),
    FRAME_FAILURE("Frame processing failed"),
    MEMORY_FAILURE("Memory allocation failed"),
    DEVICE_LOST("Vulkan device lost"),
    UNKNOWN("Unknown error");
}
```

---

## 状态管理

```java
private final AtomicReference<InitStage> currentStage = new AtomicReference<>(InitStage.NOT_STARTED);
private final AtomicInteger initAttempts = new AtomicInteger(0);
private final AtomicLong lastInitAttemptTime = new AtomicLong(0);
private final AtomicLong lastFailureTime = new AtomicLong(0);
```

---

## 协调流程

```
初始化请求
    │
    ▼
┌─────────────────────┐
│  NOT_STARTED        │
└──────────┬──────────┘
           │
           ▼
┌─────────────────────┐
│  NATIVE_CHECKED     │ ──► 检查原生库
└──────────┬──────────┘
           │
           ▼
┌─────────────────────┐
│  GPU_INIT           │ ──► GPU 和 Vulkan 初始化
└──────────┬──────────┘
           │
           ▼
┌─────────────────────┐
│  WINDOW_INIT        │ ──► 窗口和分辨率检测
└──────────┬──────────┘
           │
           ▼
┌─────────────────────┐
│  PIPELINE_INIT      │ ──► 渲染管线创建
└──────────┬──────────┘
           │
           ▼
┌─────────────────────┐
│  RENDERER_INIT      │ ──► FSR 渲染器初始化
└──────────┬──────────┘
           │
           ▼
┌─────────────────────┐
│  READY              │ ◄─── 初始化成功
└─────────────────────┘

任何阶段失败
    │
    ▼
┌─────────────────────┐
│  FAILED            │ ──► 根据错误类型降级
└─────────────────────┘
```

---

## 相关文档

- [FSR3Context](fsr3-context.md)
- [错误处理](../12_Error_Handling/error-handler.md)
- [自动降级](../12_Error_Handling/degradation.md)
