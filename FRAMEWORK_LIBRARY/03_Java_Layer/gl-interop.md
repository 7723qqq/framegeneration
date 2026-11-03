# GLInterop OpenGL 互操作

## 概述

`GLInterop` 提供了 OpenGL 与 Vulkan 之间纹理共享和同步的 Java 接口封装。

**源码位置**: `src/main/java/com/framegeneration/fsr3/interop/GLInterop.java`

---

## 类结构

```java
package com.framegeneration.fsr3.interop;

public class GLInterop {

    public static long importTexture(long contextHandle, int glTextureId,
                                     int width, int height, int format) {
        // ...
    }

    public static void releaseTexture(long contextHandle, long texturePtr) {
        // ...
    }

    public static void presentToScreen(int glTexture, int width, int height) {
        // ...
    }

    public static boolean createGLFence(boolean signaled) {
        // ...
    }

    public static boolean waitForFence(long fenceHandle, long timeoutNanos) {
        // ...
    }

    public static boolean isSharingSupported() {
        // ...
    }
}
```

---

## 纹理导入

### 基本导入

```java
    public static long importTexture(long contextHandle, int glTextureId,
                                     int width, int height, int format) {
        try {
            long handle = FSR3Native.nativeImportGLTexture(glTextureId, width, height, format);
            if (handle != 0) {
                FSR3Logger.debug("[GLInterop] Imported GL texture {} as {}",
                    glTextureId, handle);
            }
            return handle;
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[GLInterop] nativeImportGLTexture native not found", e);
            return 0;
        } catch (Exception e) {
            FSR3Logger.error("[GLInterop] Failed to import GL texture", e);
            return 0;
        }
    }
```

### 简化导入

```java
    public static long importTexture(int glTextureId, int width, int height, int type) {
        try {
            return FSR3Native.nativeImportGLTexture(glTextureId, width, height, type);
        } catch (UnsatisfiedLinkError e) {
            return 0;
        } catch (Exception e) {
            return 0;
        }
    }
```

### 纹理释放

```java
    public static void releaseTexture(long contextHandle, long texturePtr) {
        try {
            FSR3Native.releaseTexture(texturePtr);
        } catch (Exception e) {
            // 处理异常
        }
    }
```

---

## 呈现到屏幕

```java
    public static void presentToScreen(int glTexture, int width, int height) {
        try {
            FSR3Native.presentGLTextureToScreen(glTexture, width, height);
        } catch (UnsatisfiedLinkError e) {
            // 处理链接错误
        } catch (Exception e) {
            // 处理异常
        }
    }

    public static boolean presentToScreenWithResult(int glTexture, int width, int height) {
        try {
            return FSR3Native.presentGLTextureToScreenWithResult(glTexture, width, height);
        } catch (UnsatisfiedLinkError e) {
            return false;
        } catch (Exception e) {
            return false;
        }
    }
```

---

## 内存对象注册

```java
    public static void registerMemoryObject(int glMemoryObject) {
        try {
            FSR3Logger.debug("[GLInterop] Register GL memory object: {}", glMemoryObject);
        } catch (Exception e) {
            // 处理异常
        }
    }
```

---

## 信号量互操作

### 注册 GL 信号量

```java
    public static void registerSemaphore(int glSemaphore) {
        try {
            FSR3Logger.debug("[GLInterop] Register GL semaphore: {}", glSemaphore);
        } catch (Exception e) {
            // 处理异常
        }
    }
```

### 导入 Win32 信号量句柄

```java
    public static boolean importSemaphore(int glSemaphore, long win32Handle) {
        try {
            return FSR3Native.ResourceFacade.importSemaphoreWin32Handle(glSemaphore, win32Handle);
        } catch (UnsatisfiedLinkError e) {
            return false;
        } catch (Exception e) {
            return false;
        }
    }
```

---

## Fence 同步

### 创建 Fence

```java
    public static long createGLFence(boolean signaled) {
        try {
            long fence = FSR3Native.nativeCreateGLFence(signaled);
            return fence;
        } catch (UnsatisfiedLinkError e) {
            return 0;
        } catch (Exception e) {
            return 0;
        }
    }
```

### 销毁 Fence

```java
    public static void destroyGLFence(long fenceHandle) {
        try {
            FSR3Native.nativeDestroyGLFence(fenceHandle);
        } catch (Exception e) {
            // 处理异常
        }
    }
```

### 等待 Fence

```java
    public static boolean waitForFence(long fenceHandle, long timeoutNanos) {
        try {
            return FSR3Native.nativeWaitForGLFence(fenceHandle, timeoutNanos);
        } catch (UnsatisfiedLinkError e) {
            return false;
        } catch (Exception e) {
            return false;
        }
    }
```

---

## 功能检查

```java
    public static boolean isSharingSupported() {
        try {
            return FSR3Native.isVulkanGLSharingSupported();
        } catch (UnsatisfiedLinkError e) {
            return false;
        } catch (Exception e) {
            return false;
        }
    }
```

---

## 使用示例

```java
// 检查互操作支持
if (!GLInterop.isSharingSupported()) {
    LOGGER.warn("GL-VK sharing not supported");
}

// 导入 GL 纹理到 Vulkan
long vkImage = GLInterop.importTexture(
    0,              // context handle
    glTextureId,    // OpenGL 纹理 ID
    1920,           // 宽度
    1080,           // 高度
    VK_FORMAT_R8G8B8A8_UNORM
);

if (vkImage != 0) {
    // 使用 Vulkan 图像进行处理
    processWithFSR(vkImage);
}

// 创建 GL Fence 用于同步
long fence = GLInterop.createGLFence(false);  // 初始未 signaled

// 等待 GPU 完成
boolean completed = GLInterop.waitForFence(fence, 1_000_000_000L);  // 1秒超时

// 呈现到屏幕
GLInterop.presentToScreen(glTexture, width, height);

// 清理
GLInterop.destroyGLFence(fence);
GLInterop.releaseTexture(0, vkImage);
```

---

## 相关文档

- [GL-VK 互操作核心](09_GL_VK_Interop/core.md) - 互操作详解
- [SyncManager 同步管理器](sync-manager.md) - 同步管理
