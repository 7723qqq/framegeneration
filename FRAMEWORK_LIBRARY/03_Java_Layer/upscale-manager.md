# UpscaleManager 上采样管理器

## 概述

`UpscaleManager` 负责 FSR 上采样的调度、管理反应性掩码和清理历史系统。

**源码位置**: `src/main/java/com/framegeneration/fsr3/upscale/UpscaleManager.java`

---

## 类结构

```java
package com.framegeneration.fsr3.upscale;

public class UpscaleManager {
    private static final AtomicBoolean initialized = new AtomicBoolean(false);
    private static volatile float sharpness = 0.2f;
```

---

## 上采样调度

### 基本调度

```java
    public static boolean upscale(long colorTex, long depthTex, long motionTex, long outputTex,
                                  float jitterX, float jitterY, float sharpness) {
        try {
            return FSR3Native.upscale(colorTex, depthTex, motionTex, outputTex,
                                       jitterX, jitterY, sharpness);
        } catch (Exception e) {
            FSR3Logger.error("[UpscaleManager] Upscale failed", e);
            return false;
        }
    }
```

### 带上下文的调度

```java
    public static boolean dispatch(long contextHandle, long colorTexture, long depthTexture,
                                   long motionVectorTexture, long outputTexture) {
        try {
            return FSR3Native.dispatchFSR3(contextHandle, colorTexture, depthTexture,
                                            motionVectorTexture, outputTexture);
        } catch (Exception e) {
            return false;
        }
    }
```

### 带反应性掩码的调度

```java
    public static boolean dispatchWithReactive(long contextHandle, long colorTexture,
                                               long depthTexture, long motionVectorTexture,
                                               long reactiveMask, long outputTexture) {
        try {
            return FSR3Native.dispatchFSR3WithReactive(contextHandle, colorTexture,
                                                        depthTexture, motionVectorTexture,
                                                        reactiveMask, outputTexture);
        } catch (Exception e) {
            return false;
        }
    }
```

### 带参数的调度

```java
    public static boolean dispatchUpscale(long colorTexture, long depthTexture, long motionTexture,
                                         long outputTexture, float jitterX, float jitterY, int frameId) {
        try {
            return FSR3Native.dispatchUpscale(colorTexture, depthTexture, motionTexture,
                                               outputTexture, jitterX, jitterY, frameId);
        } catch (Exception e) {
            return false;
        }
    }

    public static boolean dispatchUpscaleWithParams(long colorTexture, long outputTexture,
                                                    int srcWidth, int srcHeight,
                                                    int dstWidth, int dstHeight) {
        try {
            return FSR3Native.dispatchFSR3UpscaleWithParams(colorTexture, outputTexture,
                                                            srcWidth, srcHeight,
                                                            dstWidth, dstHeight);
        } catch (Exception e) {
            return false;
        }
    }
```

### 完整调度 (带矩阵)

```java
    public static boolean dispatchUpscaleComplete(long colorTexture, long depthTexture,
                                                   long motionTexture, long outputTexture,
                                                   int srcWidth, int srcHeight,
                                                   int dstWidth, int dstHeight,
                                                   float jitterX, float jitterY,
                                                   FloatBuffer currentView, FloatBuffer currentProj,
                                                   FloatBuffer previousView, FloatBuffer previousProj) {
        try {
            return FSR3Native.dispatchFSR3UpscaleCompleteWithMatrices(
                colorTexture, depthTexture, motionTexture, outputTexture,
                srcWidth, srcHeight, dstWidth, dstHeight,
                jitterX, jitterY,
                currentView, currentProj, previousView, previousProj);
        } catch (Exception e) {
            return false;
        }
    }

    public static boolean dispatchUpscaleComplete() {
        try {
            return FSR3Native.dispatchFSR3UpscaleComplete();
        } catch (Exception e) {
            return false;
        }
    }
```

### FSR3 专用调度

```java
    public static boolean dispatchFSR3Upscale(long colorTex, long depthTex,
                                               long motionTex, long outputTex) {
        try {
            return FSR3Native.dispatchFSR3Upscale(colorTex, depthTex, motionTex, outputTex);
        } catch (Exception e) {
            return false;
        }
    }
```

---

## 反应性掩码系统

### 初始化

```java
    public static boolean initializeReactiveMaskSystem(int width, int height) {
        try {
            boolean result = FSR3Native.initializeReactiveMaskSystem(width, height);
            if (result) {
                initialized.set(true);
            }
            return result;
        } catch (Exception e) {
            return false;
        }
    }
```

### 设置阈值

```java
    public static void setReactiveMaskThresholds(float high, float low) {
        try {
            FSR3Native.setReactiveMaskThresholds(high, low);
        } catch (Exception e) {
            // 处理异常
        }
    }
```

### 清除掩码

```java
    public static void clearReactiveMask() {
        try {
            FSR3Native.clearReactiveMask();
        } catch (Exception e) {
            // 处理异常
        }
    }
```

### 可视化

```java
    public static void setReactiveMaskVisualization(boolean enabled) {
        try {
            FSR3Native.setReactiveMaskVisualization(enabled);
        } catch (Exception e) {
            // 处理异常
        }
    }
```

---

## 锐度控制

```java
    public static void setSharpnessZeroCopy(float sharpness) {
        try {
            FSR3Native.setFSR3SharpnessZeroCopy(sharpness);
            UpscaleManager.sharpness = sharpness;
        } catch (Exception e) {
            // 处理异常
        }
    }

    public static float getSharpness() {
        return sharpness;
    }
```

---

## 清理

```java
    public static void cleanupHistorySystem() {
        try {
            FSR3Native.cleanupFSR3HistorySystem();
        } catch (Exception e) {
            // 处理异常
        }
    }

    public static void cleanupReactiveMask() {
        try {
            FSR3Native.cleanupReactiveMaskSystem();
        } catch (Exception e) {
            // 处理异常
        }
    }
```

---

## 功能检查

```java
    public static boolean isInitialized() {
        return initialized.get();
    }

    public static boolean isSupported() {
        try {
            return FSR3Native.isUpscaleSupported();
        } catch (Exception e) {
            return false;
        }
    }
```

---

## 使用示例

```java
// 初始化反应性掩码系统
UpscaleManager.initializeReactiveMaskSystem(renderWidth, renderHeight);

// 设置反应性掩码阈值
UpscaleManager.setReactiveMaskThresholds(0.8f, 0.2f);

// 设置锐度
UpscaleManager.setSharpnessZeroCopy(0.3f);

// 在渲染循环中调度上采样
public void upscaleFrame(long colorTex, long depthTex, long motionTex, long outputTex) {
    // 计算抖动偏移
    float jitterX = calculateJitterX(frameIndex);
    float jitterY = calculateJitterY(frameIndex);

    // 带参数调度
    boolean ok = UpscaleManager.dispatchUpscale(
        colorTex, depthTex, motionTex, outputTex,
        jitterX, jitterY, frameIndex
    );

    if (!ok) {
        LOGGER.error("Upscale dispatch failed");
    }
}

// 或者使用完整调度 (带矩阵)
UpscaleManager.dispatchUpscaleComplete(
    colorTex, depthTex, motionTex, outputTex,
    srcW, srcH, dstW, dstH,
    jitterX, jitterY,
    currentView, currentProj,
    prevView, prevProj
);

// 调试可视化
UpscaleManager.setReactiveMaskVisualization(true);

// 场景切换时清理历史
UpscaleManager.cleanupHistorySystem();

// 清理反应性掩码
UpscaleManager.cleanupReactiveMask();
```

---

## 相关文档

- [FSR3 帧生成概述](08_FSR_Versions/fsr3-framegen.md) - FSR3 算法
- [帧生成器](frame-generator.md) - 帧生成管理
