# SyncManager 同步管理器

## 概述

`SyncManager` 负责管理 Vulkan 与 OpenGL 之间的帧同步，包括交换链管理、时间线信号量和跨API互操作。

**源码位置**: `src/main/java/com/framegeneration/fsr3/sync/SyncManager.java`

---

## 类结构

```java
package com.framegeneration.fsr3.sync;

public class SyncManager {
    private static final AtomicBoolean swapChainInitialized = new AtomicBoolean(false);
    private static volatile long currentWindowHandle = 0;
    private static volatile int swapChainWidth = 0;
    private static volatile int swapChainHeight = 0;
    private static volatile boolean vsyncEnabled = true;
    private static volatile long glTimelineSemaphore = 0;
    private static volatile long vkTimelineSemaphore = 0;
}
```

---

## 交换链管理

### 初始化交换链

```java
    public static boolean initializeSwapChain(long windowHandle, int width, int height, boolean vsync) {
        if (swapChainInitialized.get()) {
            FSR3Logger.info("[SyncManager] Swap chain already initialized");
            return true;
        }

        try {
            boolean result = FSR3Native.nativeInitializeSwapChain(
                windowHandle, width, height, vsync
            );
            if (result) {
                swapChainInitialized.set(true);
                currentWindowHandle = windowHandle;
                swapChainWidth = width;
                swapChainHeight = height;
                vsyncEnabled = vsync;
                FSR3Logger.info("[SyncManager] Swap chain initialized: {}x{}, vsync={}",
                    width, height, vsync);
            }
            return result;
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SyncManager] nativeInitializeSwapChain native not found");
            return false;
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception initializing swap chain", e);
            return false;
        }
    }
```

### 重新创建交换链

```java
    public static void recreateSwapChain(int width, int height) {
        if (!swapChainInitialized.get()) {
            FSR3Logger.warn("[SyncManager] Swap chain not initialized");
            return;
        }

        try {
            FSR3Native.nativeRecreateSwapChain(width, height);
            swapChainWidth = width;
            swapChainHeight = height;
            FSR3Logger.info("[SyncManager] Swap chain recreated: {}x{}", width, height);
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception recreating swap chain", e);
        }
    }
```

### 清理交换链

```java
    public static void cleanupSwapChain() {
        if (!swapChainInitialized.get()) {
            return;
        }

        try {
            FSR3Native.nativeCleanupSwapChain();
            swapChainInitialized.set(false);
            currentWindowHandle = 0;
            swapChainWidth = 0;
            swapChainHeight = 0;
            FSR3Logger.info("[SyncManager] Swap chain cleaned up");
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception cleaning up swap chain", e);
        }
    }
```

---

## Vulkan 图像获取

```java
    public static long getVulkanImage(int imageIndex) {
        try {
            return FSR3Native.nativeGetVulkanImageHandle(imageIndex);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SyncManager] nativeGetVulkanImageHandle native not found");
            return 0;
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception getting Vulkan image", e);
            return 0;
        }
    }
```

---

## 时间线信号量

### 创建

```java
    public static long createTimelineSemaphore() {
        try {
            long semaphore = FSR3Native.nativeCreateVulkanTimelineSemaphore();
            FSR3Logger.debug("[SyncManager] Created timeline semaphore: {}", semaphore);
            return semaphore;
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SyncManager] nativeCreateVulkanTimelineSemaphore native not found");
            return 0;
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception creating timeline semaphore", e);
            return 0;
        }
    }
```

### 销毁

```java
    public static void destroyTimelineSemaphore(long semaphore) {
        try {
            FSR3Native.nativeDestroyVulkanTimelineSemaphore(semaphore);
            FSR3Logger.debug("[SyncManager] Destroyed timeline semaphore: {}", semaphore);
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception destroying timeline semaphore", e);
        }
    }
```

### 信号

```java
    public static void signalTimelineSemaphore(long semaphore, long value) {
        try {
            FSR3Native.nativeSignalVulkanTimelineSemaphore(semaphore, value);
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception signaling timeline semaphore", e);
        }
    }
```

### 等待

```java
    public static void waitTimelineSemaphore(long semaphore, long value, long timeoutNanos) {
        try {
            FSR3Native.nativeWaitVulkanTimelineSemaphore(semaphore, value, timeoutNanos);
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception waiting for timeline semaphore", e);
        }
    }
```

### 获取值

```java
    public static long getSemaphoreValue(long semaphore) {
        try {
            return FSR3Native.nativeGetVulkanTimelineSemaphoreValue(semaphore);
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception getting semaphore value", e);
            return 0;
        }
    }
```

---

## 二值信号量

### 创建

```java
    public static long createBinarySemaphore() {
        try {
            return FSR3Native.nativeCreateVulkanBinarySemaphore();
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception creating binary semaphore", e);
            return 0;
        }
    }
```

### 销毁

```java
    public static void destroyBinarySemaphore(long semaphore) {
        try {
            FSR3Native.nativeDestroyVulkanBinarySemaphore(semaphore);
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception destroying binary semaphore", e);
        }
    }
```

---

## GL-VK 互操作

### 导入 GL 信号量到 Vulkan

```java
    public static boolean importGLSemaphore(int glSemaphore, long vkSemaphore) {
        try {
            return FSR3Native.importSemaphoreWin32HandleNative(glSemaphore, vkSemaphore);
        } catch (UnsatisfiedLinkError e) {
            return false;
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception importing GL semaphore", e);
            return false;
        }
    }
```

### 导出 GL 信号量

```java
    public static boolean exportGLSemaphore(int glSemaphore) {
        try {
            return FSR3Native.nativeExportGLSemaphore(glSemaphore);
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception exporting GL semaphore", e);
            return false;
        }
    }
```

### 导入 GL 内存

```java
    public static boolean importGLMemory(int glMemoryObject, long vkMemory) {
        try {
            FSR3Native.registerGLMemoryObjectNative(glMemoryObject);
            return true;
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception importing GL memory", e);
            return false;
        }
    }
```

### 导出 GL 内存

```java
    public static boolean exportGLMemory(int glMemoryObject) {
        try {
            FSR3Native.registerGLMemoryObjectNative(glMemoryObject);
            return true;
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception exporting GL memory", e);
            return false;
        }
    }
```

---

## 状态查询

```java
    public static boolean isSwapChainInitialized() {
        return swapChainInitialized.get();
    }

    public static int getSwapChainWidth() {
        return swapChainWidth;
    }

    public static int getSwapChainHeight() {
        return swapChainHeight;
    }

    public static long getCurrentWindowHandle() {
        return currentWindowHandle;
    }

    public static boolean isVsyncEnabled() {
        return vsyncEnabled;
    }
```

---

## 时间线信号量存储

```java
    public static void setGLTimelineSemaphore(long semaphore) {
        glTimelineSemaphore = semaphore;
    }

    public static long getGLTimelineSemaphore() {
        return glTimelineSemaphore;
    }

    public static void setVulkanTimelineSemaphore(long semaphore) {
        vkTimelineSemaphore = semaphore;
    }

    public static long getVulkanTimelineSemaphore() {
        return vkTimelineSemaphore;
    }
```

---

## 使用示例

```java
// 初始化交换链
SyncManager.initializeSwapChain(windowHandle, 1920, 1080, true);

// 创建时间线信号量
long timelineSem = SyncManager.createTimelineSemaphore();

// 信号通知
SyncManager.signalTimelineSemaphore(timelineSem, frameCount);

// 等待完成
SyncManager.waitTimelineSemaphore(timelineSem, frameCount, 1_000_000_000L);

// 获取信号量值
long value = SyncManager.getSemaphoreValue(timelineSem);

// GL-VK 互操作
int glSem = GLInterop.createGLFence(false);
long vkSem = SyncManager.createTimelineSemaphore();
SyncManager.importGLSemaphore(glSem, vkSem);

// 获取 Vulkan 图像
long vkImage = SyncManager.getVulkanImage(imageIndex);

// 重新创建交换链（窗口大小改变）
SyncManager.recreateSwapChain(newWidth, newHeight);

// 清理
SyncManager.destroyTimelineSemaphore(timelineSem);
SyncManager.cleanupSwapChain();
```

---

## 相关文档

- [GLInterop](gl-interop.md) - GL 互操作封装
- [FSR3GLVulkanInterop](fsr3-glvk-interop.md) - GL-VK 互操作管理器
- [帧同步机制](11_Sync_Threading/frame-sync.md) - 帧同步详解
