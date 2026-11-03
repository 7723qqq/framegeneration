# FSR3ContextManager 上下文管理器

## 概述

`FSR3ContextManager` 负责管理 FSR3 的原生上下文创建、销毁和状态更新。

**源码位置**: `src/main/java/com/framegeneration/fsr3/context/FSR3ContextManager.java`

---

## 类结构

```java
package com.framegeneration.fsr3.context;

public class FSR3ContextManager {
    private static final AtomicLong currentContextHandle = new AtomicLong(0);
    private static final AtomicBoolean contextInitialized = new AtomicBoolean(false);
    private static volatile int currentRenderWidth = 0;
    private static volatile int currentRenderHeight = 0;
    private static volatile int currentDisplayWidth = 0;
    private static volatile int currentDisplayHeight = 0;
```

---

## 上下文创建

```java
    public static long createContext(long vkInstance, long physicalDevice, long device,
                                     int renderWidth, int renderHeight,
                                     int displayWidth, int displayHeight,
                                     boolean frameGenEnabled) {
        if (currentContextHandle.get() != 0) {
            FSR3Logger.warn("[FSR3ContextManager] Context already exists, destroying old context");
            destroyContext();
        }

        try {
            long handle = FSR3Native.createFSR3Context(
                vkInstance, physicalDevice, device,
                renderWidth, renderHeight,
                displayWidth, displayHeight,
                frameGenEnabled
            );

            if (handle != 0) {
                currentContextHandle.set(handle);
                contextInitialized.set(true);
                currentRenderWidth = renderWidth;
                currentRenderHeight = renderHeight;
                currentDisplayWidth = displayWidth;
                currentDisplayHeight = displayHeight;
            }

            return handle;
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Exception creating context", e);
            return 0;
        }
    }
```

---

## 上下文销毁

```java
    public static void destroyContext() {
        long handle = currentContextHandle.get();
        if (handle == 0) {
            return;
        }

        try {
            FSR3Native.destroyFSR3Context(handle);
            currentContextHandle.set(0);
            contextInitialized.set(false);
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Exception destroying context", e);
        }
    }

    public static void destroyContext(long handle) {
        try {
            FSR3Native.destroyFSR3Context(handle);
            if (currentContextHandle.get() == handle) {
                currentContextHandle.set(0);
                contextInitialized.set(false);
            }
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Exception destroying context", e);
        }
    }
```

---

## 上下文更新

### 基本更新

```java
    public static void updateContext(int frameIndex, float jitterX, float jitterY) {
        long handle = currentContextHandle.get();
        if (handle == 0) {
            return;
        }

        try {
            FSR3Native.updateFSR3Context(handle, frameIndex, jitterX, jitterY);
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Failed to update context", e);
        }
    }
```

### 分辨率更新

```java
    public static void updateResolution(int renderWidth, int renderHeight,
                                         int displayWidth, int displayHeight) {
        long handle = currentContextHandle.get();
        if (handle == 0) {
            return;
        }

        try {
            FSR3Native.updateFSR3ContextDimensions(handle, renderWidth, renderHeight,
                                                  displayWidth, displayHeight);
            currentRenderWidth = renderWidth;
            currentRenderHeight = renderHeight;
            currentDisplayWidth = displayWidth;
            currentDisplayHeight = displayHeight;
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Failed to update resolution", e);
        }
    }

    public static void updateContextDimensions(int renderWidth, int renderHeight,
                                               int displayWidth, int displayHeight) {
        long handle = currentContextHandle.get();
        if (handle == 0) {
            return;
        }

        try {
            FSR3Native.updateFSR3ContextDimensions(handle, renderWidth, renderHeight,
                                                    displayWidth, displayHeight);
        } catch (Exception e) {
            // 处理异常
        }
    }
```

---

## 锐度控制

```java
    public static void setSharpness(float sharpness) {
        long handle = currentContextHandle.get();
        if (handle == 0) {
            return;
        }

        try {
            FSR3Native.setSharpnessForContext(handle, sharpness);
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Failed to set sharpness", e);
        }
    }

    public static float getSharpness() {
        long handle = currentContextHandle.get();
        if (handle == 0) {
            return 0.0f;
        }

        try {
            return FSR3Native.getSharpness(handle);
        } catch (Exception e) {
            return 0.0f;
        }
    }
```

---

## 抖动偏移

```java
    public static boolean getJitterOffset(int frameIndex, float[] outXY) {
        long handle = currentContextHandle.get();
        if (handle == 0 || outXY == null || outXY.length < 2) {
            return false;
        }

        try {
            return FSR3Native.getJitterOffset(handle, frameIndex, outXY);
        } catch (Exception e) {
            return false;
        }
    }
```

---

## 历史缓冲

```java
    public static void resetHistory() {
        try {
            FSR3Native.resetHistory();
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Failed to reset history", e);
        }
    }
```

---

## 状态查询

```java
    public static long getCurrentContext() {
        return currentContextHandle.get();
    }

    public static boolean isContextInitialized() {
        return contextInitialized.get() && FSR3Native.isInitialized();
    }
```

---

## 关闭

```java
    public static void shutdown() {
        long handle = currentContextHandle.get();
        if (handle == 0) {
            return;
        }

        try {
            FSR3Native.shutdownFSR3(handle);
            currentContextHandle.set(0);
            contextInitialized.set(false);
        } catch (Exception e) {
            // 处理异常
        }
    }
```

---

## 使用示例

```java
// 创建上下文
long context = FSR3ContextManager.createContext(
    vkInstance,
    physicalDevice,
    device,
    960, 540,      // 渲染分辨率
    1920, 1080,    // 显示分辨率
    true           // 启用帧生成
);

if (context == 0) {
    throw new RuntimeException("Failed to create FSR3 context");
}

// 更新抖动偏移
float[] jitter = new float[2];
FSR3ContextManager.getJitterOffset(frameIndex, jitter);

// 更新上下文
FSR3ContextManager.updateContext(frameIndex, jitter[0], jitter[1]);

// 分辨率改变时更新
if (windowResized) {
    FSR3ContextManager.updateResolution(newRenderW, newRenderH,
                                        newDisplayW, newDisplayH);
}

// 设置锐度
FSR3ContextManager.setSharpness(0.8f);

// 场景切换时重置历史
FSR3ContextManager.resetHistory();

// 销毁上下文
FSR3ContextManager.destroyContext();
```

---

## 相关文档

- [FSR3Manager 详解](fsr3-manager-detailed.md) - 主管理器
- [FSR3Native JNI 绑定](fsr3-native.md) - JNI 绑定
