# AFMFManager AMD Fluid Motion Frames 管理器

## 概述

`AFMFManager` 实现了 AMD Fluid Motion Frames (AFMF) 帧插值技术的管理，支持驱动级别的帧生成。

**源码位置**: `src/main/java/com/framegeneration/fsr3/AFMFManager.java`

---

## 类结构

```java
public class AFMFManager {
    private static volatile AFMFManager instance;
    private static final Object LOCK = new Object();

    private long nativeHandle;
    private boolean initialized = false;
    private boolean enabled = false;

    private QualityMode qualityMode = QualityMode.STANDARD;
    private boolean lowLatencyMode = true;
    private boolean sharpnessBoost = false;

    private int frameWidth = 0;
    private int frameHeight = 0;

    private long totalGeneratedFrames = 0;
    private float averageGenerationTime = 0.0f;
}
```

---

## 质量模式

```java
    public enum QualityMode {
        OFF(0, "Off"),
        STANDARD(1, "Standard"),
        HIGH(2, "High");

        private final int value;
        private final String displayName;

        public int getValue() { return value; }
        public String getDisplayName() { return displayName; }

        public static QualityMode fromValue(int value) {
            for (QualityMode mode : values()) {
                if (mode.value == value) return mode;
            }
            return STANDARD;
        }
    }
```

---

## 单例模式

```java
    public static AFMFManager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new AFMFManager();
                }
            }
        }
        return instance;
    }

    private AFMFManager() {
        nativeHandle = nativeInit();
        if (nativeHandle == 0) {
            LOGGER.error("AFMF: Failed to initialize native handle");
        }
    }
```

---

## 初始化

```java
    public boolean initialize(int width, int height) {
        if (nativeHandle == 0) {
            LOGGER.error("AFMF: Cannot initialize - native handle is null");
            return false;
        }

        if (width <= 0 || height <= 0) {
            LOGGER.error("AFMF: Invalid dimensions: {}x{}", width, height);
            return false;
        }

        this.frameWidth = width;
        this.frameHeight = height;

        boolean result = nativeSetup(nativeHandle, width, height, qualityMode.getValue());
        if (!result) {
            LOGGER.error("AFMF: Native setup failed");
            return false;
        }

        initialized = true;
        return true;
    }

    public static boolean isAvailable() {
        return NativeAFMF.isAFMFSupported();
    }
```

---

## 启用控制

```java
    public void setEnabled(boolean enabled) {
        this.enabled = enabled;
        if (nativeHandle != 0) {
            nativeSetEnabled(nativeHandle, enabled);
            LOGGER.info("AFMF: {}", enabled ? "enabled" : "disabled");
        }
    }

    public boolean isEnabled() {
        return enabled;
    }
```

---

## 质量模式

```java
    public void setQualityMode(QualityMode mode) {
        this.qualityMode = mode;
        if (nativeHandle != 0 && initialized) {
            nativeSetQuality(nativeHandle, mode.getValue());
            LOGGER.info("AFMF: Quality mode set to {}", mode.getDisplayName());
        }
    }

    public QualityMode getQualityMode() {
        return qualityMode;
    }
```

---

## 低延迟模式

```java
    public void setLowLatencyMode(boolean enabled) {
        this.lowLatencyMode = enabled;
        if (nativeHandle != 0) {
            nativeSetLowLatency(nativeHandle, enabled);
            LOGGER.info("AFMF: Low latency mode {}", enabled ? "enabled" : "disabled");
        }
    }

    public boolean isLowLatencyMode() {
        return lowLatencyMode;
    }
```

---

## 锐度增强

```java
    public void setSharpnessBoost(boolean enabled) {
        this.sharpnessBoost = enabled;
        if (nativeHandle != 0) {
            nativeSetSharpnessBoost(nativeHandle, enabled);
            LOGGER.info("AFMF: Sharpness boost {}", enabled ? "enabled" : "disabled");
        }
    }

    public boolean isSharpnessBoostEnabled() {
        return sharpnessBoost;
    }
```

---

## 帧生成

### ByteBuffer 版本

```java
    public boolean generateFrame(ByteBuffer currentFrame, ByteBuffer previousFrame,
                                  ByteBuffer outputFrame, float motionVectorX, float motionVectorY) {
        if (!initialized || !enabled || nativeHandle == 0) {
            return false;
        }

        long startTime = System.nanoTime();

        boolean result = nativeGenerateFrame(
            nativeHandle, currentFrame, previousFrame, outputFrame,
            motionVectorX, motionVectorY
        );

        if (result) {
            totalGeneratedFrames++;
            long elapsed = System.nanoTime() - startTime;
            averageGenerationTime = (float) (totalFrameTime / totalGeneratedFrames) / 1_000_000.0f;
        }

        return result;
    }
```

### 纹理版本

```java
    public boolean generateFrameTexture(long currentTexture, long previousTexture, long outputTexture,
                                         float motionVectorX, float motionVectorY) {
        if (!initialized || !enabled || nativeHandle == 0) {
            return false;
        }

        return nativeGenerateFrameTexture(
            nativeHandle, currentTexture, previousTexture, outputTexture,
            motionVectorX, motionVectorY
        );
    }
```

---

## 统计信息

```java
    public long getTotalGeneratedFrames() {
        return totalGeneratedFrames;
    }

    public float getAverageGenerationTime() {
        return averageGenerationTime;
    }

    public void resetStats() {
        totalGeneratedFrames = 0;
        totalFrameTime = 0;
        averageGenerationTime = 0.0f;
    }
```

---

## 关闭

```java
    public void shutdown() {
        if (!initialized && nativeHandle == 0) {
            return;
        }

        LOGGER.info("AFMF: Shutting down (generated {} frames, avg time: {:.2f}ms)",
                    totalGeneratedFrames, averageGenerationTime);

        if (nativeHandle != 0) {
            nativeShutdown(nativeHandle);
            nativeHandle = 0;
        }

        initialized = false;
        enabled = false;
    }
```

---

## 原生方法声明

```java
    private static native long nativeInit();
    private static native boolean nativeSetup(long handle, int width, int height, int qualityMode);
    private static native void nativeSetEnabled(long handle, boolean enabled);
    private static native void nativeSetQuality(long handle, int qualityMode);
    private static native void nativeSetLowLatency(long handle, boolean enabled);
    private static native void nativeSetSharpnessBoost(long handle, boolean enabled);
    private static native boolean nativeGenerateFrame(long handle, ByteBuffer current, ByteBuffer previous,
                                                     ByteBuffer output, float mvX, float mvY);
    private static native boolean nativeGenerateFrameTexture(long handle, long currentTex, long previousTex,
                                                             long outputTex, float mvX, float mvY);
    private static native void nativeShutdown(long handle);
```

---

## 使用示例

```java
// 检查可用性
if (!AFMFManager.isAvailable()) {
    LOGGER.warn("AFMF is not supported on this system");
    return;
}

// 获取实例
AFMFManager afmf = AFMFManager.getInstance();

// 初始化
if (!afmf.initialize(width, height)) {
    LOGGER.error("Failed to initialize AFMF");
    return;
}

// 配置
afmf.setQualityMode(AFMFManager.QualityMode.HIGH);
afmf.setLowLatencyMode(true);
afmf.setSharpnessBoost(true);

// 启用
afmf.setEnabled(true);

// 生成帧
boolean success = afmf.generateFrameTexture(
    currentTexture,
    previousTexture,
    outputTexture,
    motionVectorX,
    motionVectorY
);

// 获取统计
long frames = afmf.getTotalGeneratedFrames();
float avgTime = afmf.getAverageGenerationTime();

// 关闭
afmf.shutdown();
```

---

## 相关文档

- [FSR3 帧生成概述](08_FSR_Versions/fsr3-framegen.md)
- [帧生成器](frame-generator.md) - FrameGenerator
- [抖动系统](jitter-system.md) - FSR3JitterSystem
