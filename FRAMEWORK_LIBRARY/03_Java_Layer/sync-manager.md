# SyncManager 同步管理器

## 概述

`SyncManager` 负责管理 Vulkan 交换链、Timeline 信号量以及 GL-VK 互操作的同步。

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
```

---

## 交换链管理

### 初始化

```java
    public static boolean initializeSwapChain(long windowHandle, int width, int height, boolean vsync) {
        if (swapChainInitialized.get()) {
            FSR3Logger.info("[SyncManager] Swap chain already initialized");
            return true;
        }

        try {
            boolean result = FSR3Native.nativeInitializeSwapChain(windowHandle, width, height, vsync);
            if (result) {
                swapChainInitialized.set(true);
                currentWindowHandle = windowHandle;
                swapChainWidth = width;
                swapChainHeight = height;
                vsyncEnabled = vsync;
            }
            return result;
        } catch (UnsatisfiedLinkError e) {
            return false;
        } catch (Exception e) {
            return false;
        }
    }
```

### 重建

```java
    public static void recreateSwapChain(int width, int height) {
        if (!swapChainInitialized.get()) {
            return;
        }

        try {
            FSR3Native.nativeRecreateSwapChain(width, height);
            swapChainWidth = width;
            swapChainHeight = height;
        } catch (Exception e) {
            // 处理异常
        }
    }
```

### 清理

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
        } catch (Exception e) {
            // 处理异常
        }
    }
```

---

## Timeline 信号量

### 创建

```java
    public static long createTimelineSemaphore() {
        try {
            long semaphore = FSR3Native.nativeCreateVulkanTimelineSemaphore();
            return semaphore;
        } catch (UnsatisfiedLinkError e) {
            return 0;
        }
    }

    public static void destroyTimelineSemaphore(long semaphore) {
        try {
            FSR3Native.nativeDestroyVulkanTimelineSemaphore(semaphore);
        } catch (Exception e) {
            // 处理异常
        }
    }
```

### 信号操作

```java
    public static void signalTimelineSemaphore(long semaphore, long value) {
        try {
            FSR3Native.nativeSignalVulkanTimelineSemaphore(semaphore, value);
        } catch (Exception e) {
            // 处理异常
        }
    }

    public static void waitTimelineSemaphore(long semaphore, long value, long timeoutNanos) {
        try {
            FSR3Native.nativeWaitVulkanTimelineSemaphore(semaphore, value, timeoutNanos);
        } catch (Exception e) {
            // 处理异常
        }
    }

    public static long getSemaphoreValue(long semaphore) {
        try {
            return FSR3Native.nativeGetVulkanTimelineSemaphoreValue(semaphore);
        } catch (Exception e) {
            return 0;
        }
    }
```

---

## 二值信号量

```java
    public static long createBinarySemaphore() {
        try {
            return FSR3Native.nativeCreateVulkanBinarySemaphore();
        } catch (Exception e) {
            return 0;
        }
    }

    public static void destroyBinarySemaphore(long semaphore) {
        try {
            FSR3Native.nativeDestroyVulkanBinarySemaphore(semaphore);
        } catch (Exception e) {
            // 处理异常
        }
    }
```

---

## GL-VK 互操作

### 信号量导入/导出

```java
    public static boolean importGLSemaphore(int glSemaphore, long vkSemaphore) {
        try {
            return FSR3Native.importSemaphoreWin32HandleNative(glSemaphore, vkSemaphore);
        } catch (Exception e) {
            return false;
        }
    }

    public static boolean exportGLSemaphore(int glSemaphore) {
        try {
            return FSR3Native.nativeExportGLSemaphore(glSemaphore);
        } catch (Exception e) {
            return false;
        }
    }
```

### 内存对象导入/导出

```java
    public static boolean importGLMemory(int glMemoryObject, long vkMemory) {
        try {
            FSR3Native.registerGLMemoryObjectNative(glMemoryObject);
            return true;
        } catch (Exception e) {
            return false;
        }
    }

    public static boolean exportGLMemory(int glMemoryObject) {
        try {
            FSR3Native.registerGLMemoryObjectNative(glMemoryObject);
            return true;
        } catch (Exception e) {
            return false;
        }
    }
```

---

## Vulkan 图像

```java
    public static long getVulkanImage(int imageIndex) {
        try {
            return FSR3Native.nativeGetVulkanImageHandle(imageIndex);
        } catch (Exception e) {
            return 0;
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

// 创建 Timeline 信号量
long timelineSem = SyncManager.createTimelineSemaphore();

// GL-VK 同步
SyncManager.signalTimelineSemaphore(timelineSem, frameIndex);
SyncManager.waitTimelineSemaphore(timelineSem, frameIndex, 1_000_000_000L); // 1秒超时

// 获取信号量值
long currentValue = SyncManager.getSemaphoreValue(timelineSem);

// 获取 Vulkan 图像
long vkImage = SyncManager.getVulkanImage(imageIndex);

// 重建交换链 (窗口大小改变时)
SyncManager.recreateSwapChain(newWidth, newHeight);

// 清理
SyncManager.destroyTimelineSemaphore(timelineSem);
SyncManager.cleanupSwapChain();
```

---

## 相关文档

- [帧同步机制](11_Sync_Threading/frame-sync.md) - 同步机制详解
- [GL-VK 互操作核心](09_GL_VK_Interop/core.md) - 互操作详解
