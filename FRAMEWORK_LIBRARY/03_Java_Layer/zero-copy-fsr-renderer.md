# 零拷贝 FSR 渲染器

## 概述

`ZeroCopyFSRRenderer.java` 是 FSR3 重构版本的核心渲染器，采用零拷贝技术实现 OpenGL 与 Vulkan 之间的纹理共享。

**源码位置**: `src/main/java/com/framegeneration/fsr3/ZeroCopyFSRRenderer.java`

---

## 核心架构

```java
public class ZeroCopyFSRRenderer {
    private final FSR3GLVulkanInterop interop;
    private final ResourceManager resourceManager;
    private final PerformanceMonitor performanceMonitor;
    private final GLStateManager glStateManager;
    private final SmartFallbackManager fallbackManager;
    private FSR3OfficialBackend officialBackend = null;
}
```

---

## 单例模式

```java
private static volatile ZeroCopyFSRRenderer instance;
private static final Object LOCK = new Object();

public static ZeroCopyFSRRenderer getInstance() {
    if (instance == null) {
        synchronized (LOCK) {
            if (instance == null) {
                instance = new ZeroCopyFSRRenderer();
            }
        }
    }
    return instance;
}
```

---

## 初始化流程

```java
public boolean initialize(int renderWidth, int renderHeight, int screenWidth, int screenHeight) {
    // 1. 创建资源
    if (!resourceManager.createResources(renderWidth, renderHeight, screenWidth, screenHeight, zeroCopyEnabled)) {
        return false;
    }

    // 2. 获取 Vulkan 设备
    long devicePtr = VulkanBackend.getDevice();
    if (devicePtr == 0) {
        return false;
    }

    // 3. 初始化官方后端
    if (!initializeOfficialBackend(devicePtr)) {
        return false;
    }

    initialized = true;
    return true;
}
```

---

## 官方后端初始化

```java
private boolean initializeOfficialBackend(long devicePtr) {
    officialBackend = new FSR3OfficialBackend(
        DEFAULT_RENDER_WIDTH, DEFAULT_RENDER_HEIGHT,
        DEFAULT_SCREEN_WIDTH, DEFAULT_SCREEN_HEIGHT,
        3, sharpness, true
    );

    boolean success = officialBackend.initialize(devicePtr);
    if (success) {
        LOGGER.info("[OK] FSR3 Official SDK initialized");
        LOGGER.info("  SDK Version: {}", officialBackend.getSDKVersion());
        return true;
    }
    return false;
}
```

---

## 帧渲染

```java
public void renderFrame(long colorTexture, long depthTexture, long motionVectorTexture, long outputTexture) {
    if (!initialized) {
        return;
    }

    performanceMonitor.beginFrame();
    glStateManager.saveState();

    try {
        performanceMonitor.beginFSRTiming();

        boolean success = officialBackend.dispatch(
            colorTexture, depthTexture, motionVectorTexture, outputTexture,
            sharpness, deltaTime, frameId.get()
        );

        performanceMonitor.endFSRTiming();

        if (!success) {
            return;
        }

        double frameTime = performanceMonitor.endFrame();
        fallbackManager.updatePerformance(frameTime);

        if (fallbackManager.getPerformanceLevel() > 0) {
            LOGGER.warn("[ZeroCopyFSRRenderer] Performance degraded to level {}",
                fallbackManager.getPerformanceLevel());
        }

        frameId.incrementAndGet();
    } finally {
        glStateManager.restoreState();
    }
}
```

---

## 默认配置常量

| 常量 | 值 | 说明 |
|------|-----|------|
| `DEFAULT_SHARPNESS` | 0.2f | 默认锐度 |
| `DEFAULT_DELTA_TIME` | 16.67f | 默认帧时间 (ms) |
| `DEFAULT_RENDER_WIDTH` | 1280 | 默认渲染宽度 (720p) |
| `DEFAULT_RENDER_HEIGHT` | 720 | 默认渲染高度 |
| `DEFAULT_SCREEN_WIDTH` | 1920 | 默认显示宽度 |
| `DEFAULT_SCREEN_HEIGHT` | 1080 | 默认显示高度 |

---

## 组件依赖关系

```
ZeroCopyFSRRenderer
├── FSR3GLVulkanInterop (互操作)
├── ResourceManager (资源管理)
├── PerformanceMonitor (性能监控)
├── GLStateManager (OpenGL 状态)
├── SmartFallbackManager (智能降级)
└── FSR3OfficialBackend (官方 SDK)
```

---

## 使用示例

```java
// 获取单例实例
ZeroCopyFSRRenderer renderer = ZeroCopyFSRRenderer.getInstance();

// 初始化 (1920x1080 显示, 1280x720 渲染)
renderer.initialize(1280, 720, 1920, 1080);

// 设置参数
renderer.setSharpness(0.3f);
renderer.setDeltaTime(16.67f);

// 渲染帧
renderer.renderFrame(colorTex, depthTex, motionTex, outputTex);

// 查询性能
float fps = renderer.getCurrentFPS();
double avgFrameTime = renderer.getAverageFrameTime();

// 清理
renderer.shutdown();
```

---

## 性能统计

```java
public void printPerformanceStats() {
    LOGGER.info("=== Performance Statistics ===");
    LOGGER.info("  FPS: {:.2f}", performanceMonitor.getCurrentFPS());
    LOGGER.info("  Average Frame Time: {:.2f} ms", performanceMonitor.getAverageFrameTime());
    LOGGER.info("  Average FSR Time: {:.2f} ms", performanceMonitor.getAverageFSRTime());
    LOGGER.info("  Total Frames: {}", performanceMonitor.getTotalFrameCount());
    LOGGER.info("  Performance Level: {}", fallbackManager.getPerformanceLevel());
}
```

---

## 相关文档

- [FSR3 互操作](fsr3-glvk-interop.md)
- [性能监控](../03_Java_Layer/performance-monitor.md)
- [智能降级管理器](../03_Java_Layer/smart-fallback-manager.md)
- [资源管理器](../03_Java_Layer/resource-manager.md)
