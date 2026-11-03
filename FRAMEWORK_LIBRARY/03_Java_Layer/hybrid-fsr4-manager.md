# 混合 FSR4 管理器

## 概述

`HybridFSR4Manager.java` 实现了混合 FSR4 渲染策略，支持官方 SDK、轻量级神经网络和 FSR3 降级模式的智能切换。

**源码位置**: `src/main/java/com/framegeneration/fsr3/HybridFSR4Manager.java`

---

## 混合模式

```java
public enum HybridMode {
    OFFICIAL_SDK_PRIMARY("官方 SDK 优先"),
    LIGHTWEIGHT_NN_PRIMARY("轻量级 NN 优先"),
    HYBRID_BLEND("混合 blend"),
    FALLBACK_FSR3("降级 FSR3");

    private final String description;
}
```

---

## 单例模式

```java
private static volatile HybridFSR4Manager instance;
private static final Object LOCK = new Object();

public static HybridFSR4Manager getInstance() {
    if (instance == null) {
        synchronized (LOCK) {
            if (instance == null) {
                instance = new HybridFSR4Manager();
            }
        }
    }
    return instance;
}
```

---

## 核心组件

```java
public class HybridFSR4Manager {
    private HybridMode currentMode = HybridMode.OFFICIAL_SDK_PRIMARY;
    private HybridMode preferredMode = HybridMode.OFFICIAL_SDK_PRIMARY;

    private OfficialSDKRenderer officialRenderer;
    private LightweightNNRenderer lightweightRenderer;

    private float blendFactor = 0.5f;
    private boolean enableHybrid = true;

    private final AtomicInteger officialFrameCount = new AtomicInteger(0);
    private final AtomicInteger lightweightFrameCount = new AtomicInteger(0);
    private final AtomicInteger hybridFrameCount = new AtomicInteger(0);
}
```

---

## 初始化流程

```java
public boolean initialize(int srcW, int srcH, int dstW, int dstH) {
    LOGGER.info("[HybridFSR4] 初始化 FSR4...");
    LOGGER.info("[HybridFSR4] 分辨率: {}x{} -> {}x{}", srcW, srcH, dstW, dstH);

    this.srcWidth = srcW;
    this.srcHeight = srcH;
    this.dstWidth = dstW;
    this.dstHeight = dstH;

    detectCapabilities();      // 检测硬件能力
    selectOptimalMode();       // 选择最优模式
    initializeRenderers();      // 初始化渲染器

    initialized = true;
    return true;
}
```

---

## 能力检测

```java
private boolean detectOfficialSDKSupport() {
    if (!FSR3Native.isFSR4Available()) {
        return false;
    }

    String gpuName = FSRHardwareManager.getGPUName();
    String lower = gpuName.toLowerCase();

    // 检测 FP8 支持
    boolean hasFP8 = lower.contains("rtx 40") || lower.contains("rtx 50") ||
                     lower.contains("rx 8") || lower.contains("arc b");

    // 检测 Vulkan float16
    boolean hasVulkan = FSR3VulkanUtils.checkExtensionSupport(
        "VK_KHR_shader_float16_int8"
    );

    return hasFP8 && hasVulkan;
}

private boolean detectLightweightNNSupport() {
    return FSR3VulkanUtils.checkExtensionSupport(
        "VK_KHR_compute_shader_derivatives"
    );
}
```

---

## 模式选择

```java
private void selectOptimalMode() {
    if (preferredMode == HybridMode.OFFICIAL_SDK_PRIMARY && supportsOfficialSDK) {
        currentMode = HybridMode.OFFICIAL_SDK_PRIMARY;
        fallbackReason = "官方 SDK 可用";
    } else if (supportsLightweightNN) {
        currentMode = HybridMode.LIGHTWEIGHT_NN_PRIMARY;
        fallbackReason = "使用 NN (SDK 不可用)";
    } else {
        currentMode = HybridMode.FALLBACK_FSR3;
        fallbackReason = "降级 FSR3 (无 AI 支持)";
    }

    if (enableHybrid && supportsOfficialSDK && supportsLightweightNN) {
        currentMode = HybridMode.HYBRID_BLEND;
        fallbackReason = "混合模式 (SDK + NN)";
    }
}
```

---

## 调度分发

```java
public boolean dispatchUpscale(long colorTexture, long outputTexture) {
    if (!initialized) {
        return false;
    }

    frameCount++;
    boolean success = false;

    switch (currentMode) {
        case OFFICIAL_SDK_PRIMARY:
            officialFrameCount.incrementAndGet();
            success = officialRenderer != null &&
                   officialRenderer.dispatchUpscale(colorTexture, outputTexture);
            break;

        case LIGHTWEIGHT_NN_PRIMARY:
            lightweightFrameCount.incrementAndGet();
            success = lightweightRenderer != null &&
                   lightweightRenderer.dispatchUpscale(colorTexture, outputTexture);
            break;

        case HYBRID_BLEND:
            success = dispatchHybridUpscale(colorTexture, outputTexture);
            break;

        case FALLBACK_FSR3:
            success = dispatchFSR3Fallback(colorTexture, outputTexture);
            break;
    }

    onFrameDispatched(success);
    return success;
}
```

---

## 混合调度

```java
private boolean dispatchHybridUpscale(long colorTexture, long outputTexture) {
    boolean officialSuccess = officialRenderer.dispatchUpscale(colorTexture, outputTexture);
    boolean lightweightSuccess = lightweightRenderer.dispatchUpscale(colorTexture, outputTexture);

    if (officialSuccess && lightweightSuccess) {
        hybridFrameCount.incrementAndGet();
        return blendResults(colorTexture, outputTexture);
    } else if (officialSuccess) {
        officialFrameCount.incrementAndGet();
        return true;
    } else if (lightweightSuccess) {
        lightweightFrameCount.incrementAndGet();
        return true;
    }

    return tryFallback();
}

private boolean blendResults(long colorTexture, long outputTexture) {
    try {
        return FSR3Native.blendFSR4OutputsBoolean(colorTexture, outputTexture, blendFactor);
    } catch (UnsatisfiedLinkError | Exception e) {
        LOGGER.warn("[HybridFSR4] Native blend failed, using Java fallback");
        return blendResultsJava(colorTexture, outputTexture);
    }
}
```

---

## FSR3 降级路径

```java
private boolean dispatchFSR3Fallback(long colorTexture, long outputTexture) {
    float[] currentView = FSR3Native.MatrixFacade.getCurrentViewMatrix();
    float[] currentProj = FSR3Native.MatrixFacade.getCurrentProjectionMatrix();
    float[] previousView = FSR3Native.MatrixFacade.getPreviousViewMatrix();
    float[] previousProj = FSR3Native.MatrixFacade.getPreviousProjectionMatrix();

    if (!areMatricesValid(currentView) || !areMatricesValid(currentProj)) {
        return FSR3Native.dispatchFSR3UpscaleWithParams(
            colorTexture, outputTexture,
            srcWidth, srcHeight, dstWidth, dstHeight
        );
    }

    return FSR3Native.dispatchFSR3UpscaleCompleteWithMatrices(
        colorTexture, depthTexture, 0L,
        outputTexture,
        srcWidth, srcHeight, dstWidth, dstHeight,
        jitterX, jitterY,
        FloatBuffer.wrap(currentView),
        FloatBuffer.wrap(currentProj),
        FloatBuffer.wrap(previousView),
        FloatBuffer.wrap(previousProj)
    );
}
```

---

## 错误处理与降级

```java
private int consecutiveErrors = 0;
private static final int MAX_CONSECUTIVE_ERRORS = 3;

private void triggerFallback() {
    switch (currentMode) {
        case OFFICIAL_SDK_PRIMARY:
            if (supportsLightweightNN) {
                currentMode = HybridMode.LIGHTWEIGHT_NN_PRIMARY;
                lightweightRenderer = new LightweightNNRenderer();
                lightweightRenderer.initialize(srcWidth, srcHeight, dstWidth, dstHeight);
            } else {
                currentMode = HybridMode.FALLBACK_FSR3;
            }
            break;
        // ... 其他模式处理
    }
    consecutiveErrors = 0;
}
```

---

## 性能记录

```java
private void recordFramePerformance() {
    long currentTime = System.nanoTime();
    long elapsedNs = currentTime - lastFrameTimestamp;
    lastFrameTimeMs = elapsedNs / 1_000_000.0f;
    averageFrameTimeMs = averageFrameTimeMs * 0.9f + lastFrameTimeMs * 0.1f;
    currentFPS = 1000.0f / Math.max(lastFrameTimeMs, 0.001f);
    lastFrameTimestamp = currentTime;
}
```

---

## 内部渲染器类

### OfficialSDKRenderer

```java
static class OfficialSDKRenderer {
    boolean initialize(int srcW, int srcH, int dstW, int dstH) {
        boolean result = FSR3Native.nativeInitializeOfficialFrameGeneration(
            0, 0, 0, 0,
            srcW, srcH, dstW, dstH,
            false, FSR3Config.isDepthInverted(),
            false, FSR3Config.isDebugEnabled()
        );
        return result;
    }

    boolean dispatchUpscale(long colorTex, long outputTex) {
        return FSR3Native.executeFSR4AIUpscale(colorTex, outputTex, srcW, srcH, dstW, dstH);
    }
}
```

### LightweightNNRenderer

```java
static class LightweightNNRenderer {
    private long pipelineHandle = 0;

    boolean initialize(int srcW, int srcH, int dstW, int dstH) {
        pipelineHandle = FSR3Native.createLightweightNNPipeline(srcW, srcH, dstW, dstH);
        return pipelineHandle != 0;
    }

    boolean dispatchUpscale(long colorTex, long outputTex) {
        return FSR3Native.dispatchLightweightNN(pipelineHandle, colorTex, outputTex);
    }

    void cleanup() {
        if (pipelineHandle != 0) {
            FSR3Native.destroyLightweightNNPipeline(pipelineHandle);
            pipelineHandle = 0;
        }
    }
}
```

---

## 使用示例

```java
// 获取实例
HybridFSR4Manager manager = HybridFSR4Manager.getInstance();

// 初始化
manager.initialize(960, 540, 1920, 1080);

// 设置混合因子
manager.setBlendFactor(0.5f);

// 启用混合模式
manager.setEnableHybrid(true);

// 调度上采样
boolean success = manager.dispatchUpscale(colorTex, outputTex);

// 查询状态
String status = manager.getStatus();
float fps = manager.getCurrentFPS();

// 清理
manager.cleanup();
```

---

## 相关文档

- [FSR3 帧生成](fsr3-framegen.md)
- [FSR4 ML 推理](../08_FSR_Versions/fsr4-ml.md)
- [智能降级](smart-fallback-manager.md)
