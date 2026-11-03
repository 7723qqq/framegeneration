# FSR3JitterSystem 抖动系统

## 概述

`FSR3JitterSystem` 实现了 FSR3 的相机抖动计算，支持多种抖动模式和 Halton 序列生成。

**源码位置**: `src/main/java/com/framegeneration/fsr3/FSR3JitterSystem.java`

---

## 类结构

```java
public class FSR3JitterSystem {
    private static volatile FSR3JitterSystem instance;
    private static final Object LOCK = new Object();

    private static int frameIndex = 0;
    private float currentJitterX = 0.0f;
    private float currentJitterY = 0.0f;
    private float jitterScale = 1.0f;
    private boolean jitterEnabled = true;

    private static final int HALTON_BASE_X = 2;
    private static final int HALTON_BASE_Y = 3;
    private static final int JITTER_SEQUENCE_LENGTH = 16;

    private JitterPattern currentPattern = JitterPattern.HALTON_2_3;

    private float fov = 70.0f;
    private float aspectRatio = 16.0f / 9.0f;
    private float nearPlane = 0.1f;
    private float farPlane = FSR3Constants.DEFAULT_FAR_PLANE;

    private float[][] jitterHistory = new float[JITTER_SEQUENCE_LENGTH][2];
    private int historyIndex = 0;
}
```

---

## 抖动模式

```java
    public enum JitterPattern {
        HALTON_2_3,    // 标准 FSR 抖动
        HALTON_3_5,     // 备选 Halton 序列
        UNIFORM,        // 均匀分布
        GAUSSIAN        // 高斯分布
    }
```

---

## 单例模式

```java
    public static FSR3JitterSystem getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3JitterSystem();
                }
            }
        }
        return instance;
    }
```

---

## 抖动计算

### 主方法

```java
    public void calculateJitter() {
        if (!jitterEnabled) {
            currentJitterX = 0.0f;
            currentJitterY = 0.0f;
            return;
        }

        switch (currentPattern) {
            case HALTON_2_3:
                calculateHaltonJitter();
                break;
            case HALTON_3_5:
                calculateHaltonJitter35();
                break;
            case UNIFORM:
                calculateUniformJitter();
                break;
            case GAUSSIAN:
                calculateGaussianJitter();
                break;
        }

        currentJitterX *= jitterScale;
        currentJitterY *= jitterScale;

        updateJitterHistory();
    }
```

---

## Halton 序列

### Halton 2_3 抖动

```java
    private void calculateHaltonJitter() {
        float haltonX = haltonSequence(frameIndex, HALTON_BASE_X);
        float haltonY = haltonSequence(frameIndex, HALTON_BASE_Y);

        currentJitterX = haltonX - 0.5f;
        currentJitterY = haltonY - 0.5f;
    }
```

### Halton 3_5 抖动

```java
    private void calculateHaltonJitter35() {
        float haltonX = haltonSequence(frameIndex, 3);
        float haltonY = haltonSequence(frameIndex, 5);

        currentJitterX = haltonX - 0.5f;
        currentJitterY = haltonY - 0.5f;
    }
```

### Halton 序列实现

```java
    private float haltonSequence(int index, int base) {
        float result = 0.0f;
        float fraction = 1.0f / base;
        int i = index;

        while (i > 0) {
            result += fraction * (i % base);
            i = i / base;
            fraction /= base;
        }

        return result;
    }
```

---

## 替代抖动模式

### 均匀抖动

```java
    private void calculateUniformJitter() {
        float randomX = (float) (frameIndex * 9301 + 49297) % 233280 / 233280.0f;
        float randomY = (float) (frameIndex * 23345 + 87437) % 233280 / 233280.0f;

        currentJitterX = randomX - 0.5f;
        currentJitterY = randomY - 0.5f;
    }
```

### 高斯抖动

```java
    private void calculateGaussianJitter() {
        float u1 = (float) (frameIndex * 1237) % 1000 / 1000.0f + 0.001f;
        float u2 = (float) (frameIndex * 4567) % 1000 / 1000.0f + 0.001f;

        float magnitude = (float) Math.sqrt(-2.0f * Math.log(u1)) * 0.3f;
        float angle = 2.0f * (float) Math.PI * u2;

        currentJitterX = magnitude * (float) Math.cos(angle);
        currentJitterY = magnitude * (float) Math.sin(angle);

        currentJitterX = Math.max(-0.5f, Math.min(0.5f, currentJitterX));
        currentJitterY = Math.max(-0.5f, Math.min(0.5f, currentJitterY));
    }
```

---

## 投影矩阵应用

```java
    public float[] applyJitterToProjectionMatrix(float[] originalMatrix,
                                                 int renderWidth, int renderHeight) {
        if (!jitterEnabled) {
            return originalMatrix.clone();
        }

        float[] jitteredMatrix = originalMatrix.clone();

        float pixelJitterX = currentJitterX / renderWidth;
        float pixelJitterY = currentJitterY / renderHeight;

        jitteredMatrix[12] += pixelJitterX * 2.0f;
        jitteredMatrix[13] += pixelJitterY * 2.0f;

        return jitteredMatrix;
    }
```

---

## 子像素抖动

```java
    public float[] getSubPixelJitter(int renderWidth, int renderHeight) {
        if (!jitterEnabled) {
            return new float[]{0.0f, 0.0f};
        }

        float pixelX = currentJitterX;
        float pixelY = currentJitterY;

        float ndcX = pixelX / renderWidth;
        float ndcY = pixelY / renderHeight;

        return new float[]{ndcX, ndcY};
    }
```

---

## 帧控制

```java
    public void advanceFrame() {
        frameIndex = (frameIndex + 1) % JITTER_SEQUENCE_LENGTH;
        calculateJitter();
    }

    public void reset() {
        frameIndex = 0;
        currentJitterX = 0.0f;
        currentJitterY = 0.0f;
        initializeJitterHistory();
        LOGGER.info("FSR3 jitter system reset");
    }
```

---

## 配置

```java
    public void setJitterPattern(JitterPattern pattern) {
        this.currentPattern = pattern;
        reset();
    }

    public void setJitterScale(float scale) {
        this.jitterScale = Math.max(0.0f, Math.min(2.0f, scale));
    }

    public void setJitterEnabled(boolean enabled) {
        this.jitterEnabled = enabled;
        if (!enabled) {
            currentJitterX = 0.0f;
            currentJitterY = 0.0f;
        }
    }

    public void setCameraParameters(float fov, float aspectRatio,
                                     float nearPlane, float farPlane) {
        this.fov = fov;
        this.aspectRatio = aspectRatio;
        this.nearPlane = nearPlane;
        this.farPlane = farPlane;
    }
```

---

## 历史记录

```java
    private void updateJitterHistory() {
        jitterHistory[historyIndex][0] = currentJitterX;
        jitterHistory[historyIndex][1] = currentJitterY;
        historyIndex = (historyIndex + 1) % JITTER_SEQUENCE_LENGTH;
    }

    public float[][] getJitterHistory() {
        return jitterHistory.clone();
    }
```

---

## 验证

```java
    public boolean validateJitterSequence() {
        float sumX = 0.0f, sumY = 0.0f;
        float sumSqX = 0.0f, sumSqY = 0.0f;

        for (int i = 0; i < JITTER_SEQUENCE_LENGTH; i++) {
            sumX += jitterHistory[i][0];
            sumY += jitterHistory[i][1];
            sumSqX += jitterHistory[i][0] * jitterHistory[i][0];
            sumSqY += jitterHistory[i][1] * jitterHistory[i][1];
        }

        float meanX = sumX / JITTER_SEQUENCE_LENGTH;
        float meanY = sumY / JITTER_SEQUENCE_LENGTH;
        float varX = sumSqX / JITTER_SEQUENCE_LENGTH - meanX * meanX;
        float varY = sumSqY / JITTER_SEQUENCE_LENGTH - meanY * meanY;

        boolean valid = Math.abs(meanX) < 0.1f && Math.abs(meanY) < 0.1f &&
                       varX > 0.01f && varY > 0.01f && varX < 0.5f && varY < 0.5f;

        return valid;
    }
```

---

## 原生方法

```java
    public static native boolean initializeCameraJitterNative(int width, int height);
    public static native void updateJitterNative();
    public static native float[] getCurrentJitterNative();
    public static native long getFrameIndexNative();
    public static native void resetJitterNative();
    public static native void cleanupCameraJitterNative();
```

---

## 使用示例

```java
// 获取实例
FSR3JitterSystem jitter = FSR3JitterSystem.getInstance();

// 初始化
FSR3JitterSystem.initializeCameraJitter(width, height);

// 设置抖动模式
jitter.setJitterPattern(FSR3JitterSystem.JitterPattern.HALTON_2_3);

// 设置相机参数
jitter.setCameraParameters(70.0f, 16.0f/9.0f, 0.1f, 1000.0f);

// 计算抖动
jitter.calculateJitter();

// 获取当前抖动值
float[] jitter = jitter.getCurrentJitter();

// 应用到投影矩阵
float[] jitteredProj = jitter.applyJitterToProjectionMatrix(
    originalMatrix, renderWidth, renderHeight
);

// 获取子像素抖动
float[] subPixel = jitter.getSubPixelJitter(renderWidth, renderHeight);

// 推进帧
jitter.advanceFrame();

// 验证抖动序列
if (!jitter.validateJitterSequence()) {
    LOGGER.warn("Jitter sequence validation failed");
}

// 重置
jitter.reset();

// 清理
FSR3JitterSystem.cleanup();
```

---

## Halton 序列特性

| 特性 | 值 |
|------|------|
| X 基底 | 2 |
| Y 基底 | 3 |
| 序列长度 | 16 |
| 范围 | [-0.5, 0.5] |

---

## 相关文档

- [AFMFManager](afmf-manager.md) - AMD Fluid Motion Frames
- [FSR3 帧生成概述](08_FSR_Versions/fsr3-framegen.md)
- [帧生成器](frame-generator.md) - FrameGenerator
