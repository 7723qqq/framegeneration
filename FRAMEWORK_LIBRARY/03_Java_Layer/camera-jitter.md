# FSR3 Camera Jitter

## 概述

`FSR3CameraJitter.java` 实现了 FSR3 的相机抖动系统，使用 Halton 序列计算抖动偏移以实现高质量的帧生成。

**源码位置**: `src/main/java/com/framegeneration/fsr3/FSR3CameraJitter.java`

---

## 单例模式

```java
private static volatile FSR3CameraJitter instance;
private static final Object LOCK = new Object();

public static FSR3CameraJitter getInstance() {
    if (instance == null) {
        synchronized (LOCK) {
            if (instance == null) {
                instance = new FSR3CameraJitter();
            }
        }
    }
    return instance;
}
```

---

## Halton 序列常量

```java
private static final int HALTON_BASE_X = 2;
private static final int HALTON_BASE_Y = 3;
```

---

## 抖动计算

```java
public static float halton(int index, int base) {
    float result = 0.0f;
    float f = 1.0f / base;
    int i = index;

    while (i > 0) {
        result += f * (i % base);
        i /= base;
        f /= base;
    }

    return result;
}

public static float calculateJitterX(int frameId) {
    float haltonValue = halton(frameId, HALTON_BASE_X);
    return haltonValue - 0.5f;
}

public static float calculateJitterY(int frameId) {
    float haltonValue = halton(frameId, HALTON_BASE_Y);
    return haltonValue - 0.5f;
}
```

---

## 抖动更新

```java
public static void updateJitter(int frameId) {
    synchronized (jitterLock) {
        if (frameId == lastFrameId) {
            return;
        }

        currentJitterX = calculateJitterX(frameId);
        currentJitterY = calculateJitterY(frameId);
        lastFrameId = frameId;

        if (frameId % 60 == 0) {
            LOGGER.debug(" {}:  = ({}, {})", frameId, String.format("%.4f", currentJitterX), String.format("%.4f", currentJitterY));
        }
    }
}
```

---

## 投影矩阵抖动应用

```java
public static float[] applyJitterToProjection(
    float[] projectionMatrix,
    int renderWidth,
    int renderHeight
) {
    if (projectionMatrix == null || projectionMatrix.length < 16) {
        LOGGER.warn("Invalid projection matrix provided");
        return new float[16];
    }

    float jitterX = getJitterX();
    float jitterY = getJitterY();

    float jitterOffsetX = (renderWidth > 0) ? (jitterX / renderWidth) : 0.0f;
    float jitterOffsetY = (renderHeight > 0) ? (jitterY / renderHeight) : 0.0f;

    float[] result = new float[16];
    System.arraycopy(projectionMatrix, 0, result, 0, 16);

    float scaleX = 2.0f;
    float scaleY = 2.0f;

    if (result[0] != 0.0f && result[5] != 0.0f && result[10] != 1.0f) {
        float near = 1.0f / result[10];
        float far = 1.0f / result[14];

        if (far < near) {
            float temp = near;
            near = far;
            far = temp;
        }

        float depthRange = far - near;
        if (depthRange > 0.0f) {
            scaleX = (far - near) / far;
        }
    }

    result[8] += jitterOffsetX * scaleX;
    result[9] += jitterOffsetY * scaleY;

    float jitterMagnitude = (float)Math.sqrt(jitterOffsetX * jitterOffsetX + jitterOffsetY * jitterOffsetY);
    if (jitterMagnitude > 0.01f) {
        float fovRad = (float)Math.atan(1.0f / result[0]);
        float fovDeg = fovRad * 180.0f / (float)Math.PI;

        if (fovDeg > 30.0f && fovDeg < 120.0f) {
            float fovScale = (float)Math.tan(fovRad * 0.5f);
            result[8] *= 1.0f + jitterMagnitude * fovScale * 0.1f;
            result[9] *= 1.0f + jitterMagnitude * fovScale * 0.1f;
        }
    }

    return result;
}
```

---

## 抖动序列说明

FSR3 使用 Halton 序列生成抖动样本：
- X 轴使用 base-2 Halton 序列
- Y 轴使用 base-3 Halton 序列
- 每帧的抖动偏移为 `halton(frameId, base) - 0.5`

**帧 0-13 的抖动模式（14 帧循环）**:
```
帧  0: (-0.2500,  0.1667)
帧  1: ( 0.2500, -0.1667)
帧  2: (-0.2500,  0.3333)
帧  3: ( 0.2500, -0.3333)
...
```

---

## 投影矩阵修改

抖动通过修改投影矩阵的元素 [8] 和 [9]（即纹理坐标偏移）来应用：

```
原矩阵:     修改后:
[m0  m1  m2  m3]  [m0  m1  m2  m3]
[m4  m5  m6  m7]  [m4  m5  m6  m7]
[m8  m9  m10 m11]  [m8+jx m9+jy m10 m11]
[m12 m13 m14 m15]  [m12  m13  m14  m15]
```

---

## 调试输出

```java
public static void printDebugInfo(int frameId) {
    LOGGER.info("FSR3 Camera Jitter Debug Info:");
    LOGGER.info("    Frame ID: {}", frameId);
    LOGGER.info("   Halton X: {}", String.format("%.6f", halton(frameId, HALTON_BASE_X)));
    LOGGER.info("   Halton Y: {}", String.format("%.6f", halton(frameId, HALTON_BASE_Y)));
    LOGGER.info("    Jitter X: {}", String.format("%.6f", getJitterX(frameId)));
    LOGGER.info("    Jitter Y: {}", String.format("%.6f", getJitterY(frameId)));
}
```

---

## 相关文档

- [抖动系统](jitter-system.md)
- [FSR3 核心管理器](../08_FSR_Versions/fsr3-core-manager.md)
- [帧生成器](frame-generator.md)
