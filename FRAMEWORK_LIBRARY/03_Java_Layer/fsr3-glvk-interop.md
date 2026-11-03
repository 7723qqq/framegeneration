# FSR3GLVulkanInterop OpenGL-Vulkan 互操作管理器

## 概述

`FSR3GLVulkanInterop` 是 FSR3 框架中负责 OpenGL 与 Vulkan 之间零拷贝纹理共享和同步的核心组件。支持 EXT 和 NV 两种扩展方案。

**源码位置**: `src/main/java/com/framegeneration/fsr3/FSR3GLVulkanInterop.java`

---

## 类结构

```java
package com.framegeneration.fsr3;

public class FSR3GLVulkanInterop {
    private static volatile FSR3GLVulkanInterop instance;
    private static final Object LOCK = new Object();

    private volatile boolean initialized = false;

    // 扩展支持标志
    private boolean memoryObjectSupported = false;
    private boolean semaphoreSupported = false;
    private boolean externalMemorySupported = false;
    private boolean memoryObjectFdSupported = false;
    private boolean memoryObjectWin32Supported = false;
    private boolean semaphoreFdSupported = false;
    private boolean semaphoreWin32Supported = false;
    private boolean timelineSemaphoreSupported = false;

    private boolean nvMemoryObjectSupported = false;
    private boolean nvSemaphoreSupported = false;

    private String activeExtensionType = null;

    private int glMemoryObject = 0;
    private int glSemaphore = 0;

    private long currentSemaphoreValue = 0;
    private long lastSignaledValue = 0;
    private long lastWaitedValue = 0;

    private long vkSharedSemaphoreId = 0;
    private int glImportedSemaphore = 0;

    private SemaphorePool renderCompleteSemaphorePool = null;
    private SemaphorePool fsrCompleteSemaphorePool = null;

    private final Map<Integer, SharedTexture> sharedTextures = new ConcurrentHashMap<>();
    private final Map<Long, Integer> vkToGlTextureMap = new ConcurrentHashMap<>();
}
```

---

## 扩展常量

```java
    public static final int GL_LAYOUT_UNDEFINED_EXT = 0x9629;
    public static final int GL_LAYOUT_GENERAL_EXT = 0x962A;
    public static final int GL_LAYOUT_COLOR_ATTACHMENT_EXT = 0x9630;
    public static final int GL_LAYOUT_DEPTH_ATTACHMENT_EXT = 0x9631;
    public static final int GL_LAYOUT_DEPTH_STENCIL_ATTACHMENT_EXT = 0x9632;
    public static final int GL_LAYOUT_SHADER_READ_ONLY_EXT = 0x9633;
    public static final int GL_LAYOUT_TRANSFER_SRC_EXT = 0x9634;
    public static final int GL_LAYOUT_TRANSFER_DST_EXT = 0x9635;

    public static final int GL_HANDLE_TYPE_OPAQUE_WIN32_EXT = 0x9605;
    public static final int GL_HANDLE_TYPE_OPAQUE_WIN32_KMT_EXT = 0x9606;
    public static final int GL_HANDLE_TYPE_OPAQUE_FD_EXT = 0x9604;
```

---

## 初始化

```java
    public void initialize() {
        if (initialized) return;

        FSR3Logger.info("Initializing OpenGL-Vulkan interop...");

        if (!validateNativeLibrary()) {
            initialized = true;
            return;
        }

        GLCapabilities caps = GL.getCapabilities();

        // 检测 EXT 扩展
        memoryObjectSupported = caps.GL_EXT_memory_object;
        semaphoreSupported = caps.GL_EXT_semaphore;
        memoryObjectFdSupported = caps.GL_EXT_memory_object_fd;
        memoryObjectWin32Supported = caps.GL_EXT_memory_object_win32;
        semaphoreFdSupported = caps.GL_EXT_semaphore_fd;
        semaphoreWin32Supported = caps.GL_EXT_semaphore_win32;

        // 检测 NV 扩展
        String extensions = GL11.glGetString(GL11.GL_EXTENSIONS);
        nvMemoryObjectSupported = extensions.contains("GL_NV_memory_object");
        nvSemaphoreSupported = extensions.contains("GL_NV_semaphore");
        nvMemoryObjectWin32Supported = extensions.contains("GL_NV_memory_object_win32");
        nvSemaphoreWin32Supported = extensions.contains("GL_NV_semaphore_win32");

        // 确定活动扩展类型
        boolean extFullySupported = memoryObjectSupported && semaphoreSupported &&
            (memoryObjectWin32Supported || memoryObjectFdSupported) &&
            (semaphoreWin32Supported || semaphoreFdSupported);

        boolean nvFullySupported = nvMemoryObjectSupported && nvSemaphoreSupported;

        if (extFullySupported) {
            activeExtensionType = "EXT";
        } else if (nvFullySupported) {
            activeExtensionType = "NV";
            memoryObjectSupported = true;
            semaphoreSupported = true;
        } else {
            activeExtensionType = null;
        }

        // 创建内存对象和信号量
        if (memoryObjectSupported) {
            int[] memoryObjects = new int[1];
            EXTMemoryObject.glCreateMemoryObjectsEXT(memoryObjects);
            glMemoryObject = memoryObjects[0];
            FSR3Native.registerGLMemoryObject(glMemoryObject);
        }

        if (semaphoreSupported) {
            int[] semaphores = new int[1];
            EXTSemaphore.glGenSemaphoresEXT(semaphores);
            glSemaphore = semaphores[0];
            FSR3Native.registerGLSemaphore(glSemaphore);
        }

        if (timelineSemaphoreSupported) {
            renderCompleteSemaphorePool = new SemaphorePool(SEMAPHORE_POOL_SIZE);
            fsrCompleteSemaphorePool = new SemaphorePool(SEMAPHORE_POOL_SIZE);
        }

        initialized = true;
    }
```

---

## Vulkan 图像导入

```java
    public int importVulkanImageToGL(long vkImageId, int width, int height,
                                      int format, String name) {
        if (!initialized) initialize();

        if (vkImageId == 0) {
            FSR3Logger.error("[importVulkanImageToGL] vkImageId == 0");
            return 0;
        }

        if (!memoryObjectSupported || !externalMemorySupported) {
            return 0;
        }

        int glMemoryObject = 0;
        int glTexture = 0;

        try {
            // 获取 Win32 句柄
            long win32Handle = FSR3Native.getVulkanSharedImageHandle(vkImageId);
            long[] sizeArray = FSR3Native.ResourceFacade.getSharedImageSize(vkImageId);
            long size = sizeArray[0] * sizeArray[1] * 4;

            // 创建 GL 内存对象
            IntBuffer memBuffer = stack.mallocInt(1);
            EXTMemoryObject.glCreateMemoryObjectsEXT(memBuffer);
            glMemoryObject = memBuffer.get(0);

            // 导入内存
            EXTMemoryObjectWin32.glImportMemoryWin32HandleEXT(
                glMemoryObject, size, GL_HANDLE_TYPE_OPAQUE_WIN32_EXT, win32Handle
            );

            // 创建 GL 纹理
            glTexture = GL32.glGenTextures();
            GL32.glBindTexture(GL32.GL_TEXTURE_2D, glTexture);
            GL32.glTexParameteri(GL32.GL_TEXTURE_2D, GL32.GL_TEXTURE_MIN_FILTER, GL32.GL_LINEAR);
            GL32.glTexParameteri(GL32.GL_TEXTURE_2D, GL32.GL_TEXTURE_MAG_FILTER, GL32.GL_LINEAR);

            // 绑定内存对象到纹理
            EXTMemoryObject.glTextureStorageMem2DEXT(
                glTexture, 1, format, width, height, glMemoryObject, 0
            );

            // 记录共享纹理
            SharedTexture sharedTex = new SharedTexture(
                glTexture, 0, vkImageId, width, height, format, glMemoryObject, true
            );
            sharedTextures.put(glTexture, sharedTex);
            glMemoryObjects.put(glTexture, glMemoryObject);

            return glTexture;

        } catch (Exception e) {
            // 错误处理
            return 0;
        }
    }
```

---

## 零拷贝纹理创建

```java
    public int createZeroCopyTexture(int width, int height, int format, boolean isDepth) {
        if (!initialized) initialize();

        if (width <= 0 || height <= 0 || format <= 0) {
            return 0;
        }

        if (!isZeroCopySupported() || !zeroCopyInitialized) {
            return 0;
        }

        int glTextureId = 0;
        long vkImageHandle = 0;
        long vkMemoryHandle = 0;

        try {
            long[] zeroCopyResult = nativeCreateZeroCopyTexture(width, height, format, isDepth);
            if (zeroCopyResult == null || zeroCopyResult.length < 3 || zeroCopyResult[0] == 0) {
                return 0;
            }

            glTextureId = (int) zeroCopyResult[0];
            vkImageHandle = zeroCopyResult[1];
            vkMemoryHandle = zeroCopyResult[2];
            long vkImageView = zeroCopyResult.length >= 4 ? zeroCopyResult[3] : 0;

            SharedTexture sharedTex = new SharedTexture(
                glTextureId, vkImageHandle, vkImageHandle,
                width, height, format, (int) vkMemoryHandle, true
            );
            if (vkImageView != 0) {
                sharedTex.setImageView(vkImageView);
            }
            sharedTextures.put(glTextureId, sharedTex);

            return glTextureId;

        } catch (UnsatisfiedLinkError e) {
            return 0;
        }
    }
```

---

## Vulkan 共享信号量导入

```java
    public int importVulkanSharedSemaphore(long vkSemaphoreId) {
        if (!initialized) initialize();

        if (vkSemaphoreId == 0) {
            return 0;
        }

        if (!semaphoreSupported) {
            return 0;
        }

        long vkSemaphoreHandle = FSR3Native.getVulkanSharedSemaphoreHandle(vkSemaphoreId);
        if (vkSemaphoreHandle == 0) {
            return 0;
        }

        IntBuffer semBuffer = stack.mallocInt(1);
        EXTSemaphore.glGenSemaphoresEXT(semBuffer);
        int glSemaphore = semBuffer.get(0);

        boolean importSuccess = FSR3Native.importSemaphoreWin32Handle(
            glSemaphore, vkSemaphoreHandle
        );

        if (!importSuccess) {
            EXTSemaphore.glDeleteSemaphoresEXT(glSemaphore);
            return 0;
        }

        this.glImportedSemaphore = glSemaphore;
        this.vkSharedSemaphoreId = vkSemaphoreId;

        return glSemaphore;
    }
```

---

## 信号量操作

### 信号通知

```java
    public void signalSemaphore(int glSemaphore, int texId, int layout) {
        if (!semaphoreSupported || glSemaphore <= 0) {
            GL11.glFlush();
            return;
        }

        try {
            if (texId > 0 && layout > 0) {
                IntBuffer textures = stack.mallocInt(1);
                textures.put(0, texId);
                IntBuffer layouts = stack.mallocInt(1);
                layouts.put(0, layout);

                EXTSemaphore.glSignalSemaphoreEXT(
                    glSemaphore, null, textures, layouts
                );
            } else {
                EXTSemaphore.glSignalSemaphoreEXT(
                    glSemaphore, null, null, null
                );
            }

            lastSignaledValue = currentSemaphoreValue;

        } catch (Exception e) {
            GL11.glFlush();
        }
    }
```

### 信号等待

```java
    public void waitSemaphore(int glSemaphore, int texId, int layout) {
        if (!semaphoreSupported || glSemaphore <= 0) {
            GL11.glFinish();
            return;
        }

        try {
            if (texId > 0 && layout > 0) {
                IntBuffer textures = stack.mallocInt(1);
                textures.put(0, texId);
                IntBuffer layouts = stack.mallocInt(1);
                layouts.put(0, layout);

                EXTSemaphore.glWaitSemaphoreEXT(
                    glSemaphore, null, textures, layouts
                );
            } else {
                EXTSemaphore.glWaitSemaphoreEXT(
                    glSemaphore, null, null, null
                );
            }

            lastWaitedValue = currentSemaphoreValue;

        } catch (Exception e) {
            GL11.glFinish();
        }
    }
```

### 值递增

```java
    public long incrementSemaphoreValue() {
        currentSemaphoreValue++;
        return currentSemaphoreValue;
    }
```

---

## 信号量池

```java
    public long acquireRenderCompleteSemaphore() {
        if (renderCompleteSemaphorePool == null) {
            return incrementSemaphoreValue();
        }
        return renderCompleteSemaphorePool.acquire();
    }

    public void releaseRenderCompleteSemaphore(long value) {
        if (renderCompleteSemaphorePool != null) {
            renderCompleteSemaphorePool.release(value);
        }
    }

    public long acquireFSRCompleteSemaphore() {
        if (fsrCompleteSemaphorePool == null) {
            return incrementSemaphoreValue();
        }
        return fsrCompleteSemaphorePool.acquire();
    }

    public void releaseFSRCompleteSemaphore(long value) {
        if (fsrCompleteSemaphorePool != null) {
            fsrCompleteSemaphorePool.release(value);
        }
    }
```

---

## SharedTexture 内部类

```java
    public static class SharedTexture {
        public int glTexture;
        public long vkImageHandle;
        public long vkImageView;
        public long vkImageId;
        public int width;
        public int height;
        public int format;
        public int memoryObject;
        public int glSemaphore;
        public long vkSemaphore;
        public boolean isZeroCopy;

        public SharedTexture(int glTexture, long vkImageHandle, long vkImageId,
                           int width, int height, int format, int memoryObject,
                           boolean isZeroCopy) {
            this.glTexture = glTexture;
            this.vkImageHandle = vkImageHandle;
            this.vkImageView = 0;
            this.vkImageId = vkImageId;
            this.width = width;
            this.height = height;
            this.format = format;
            this.memoryObject = memoryObject;
            this.isZeroCopy = isZeroCopy;
            this.glSemaphore = 0;
            this.vkSemaphore = 0;
        }

        public void setSemaphores(int glSem, long vkSem) {
            this.glSemaphore = glSem;
            this.vkSemaphore = vkSem;
        }

        public void setImageView(long vkView) {
            this.vkImageView = vkView;
        }
    }
```

---

## 验证系统

### 快速验证

```java
    public boolean quickValidate() {
        long now = System.currentTimeMillis();
        if (cachedValidationResult &&
            (now - lastValidationTime) < VALIDATION_CACHE_DURATION_MS) {
            return cachedValidationResult;
        }

        cachedValidationResult = initialized &&
            (glMemoryObject > 0 || !memoryObjectSupported) &&
            (glSemaphore > 0 || !semaphoreSupported);

        return cachedValidationResult;
    }
```

### 完整验证

```java
    public boolean validateAllPreconditions() {
        boolean nativeLib = validateNativeLibrary();
        boolean glExts = validateOpenGLExtensions();
        boolean funcPtrs = validateFunctionPointers();
        boolean handles = validateResourceHandles();

        return nativeLib && glExts && funcPtrs && handles;
    }
```

---

## 错误处理

### 错误分类

```java
    public enum ErrorSeverity {
        WARNING,
        RECOVERABLE,
        CRITICAL,
        FATAL
    }

    private ErrorSeverity classifyError(Exception e) {
        String className = e.getClass().getName();
        String message = e.getMessage() != null ? e.getMessage().toLowerCase() : "";

        if (className.contains("UnsatisfiedLinkError") ||
            className.contains("NoClassDefFoundError")) {
            return ErrorSeverity.FATAL;
        }

        if (className.contains("OutOfMemoryError") ||
            message.contains("out of memory")) {
            return ErrorSeverity.FATAL;
        }

        if (className.contains("Vulkan") ||
            message.contains("device lost")) {
            return ErrorSeverity.CRITICAL;
        }

        return ErrorSeverity.RECOVERABLE;
    }
```

### 错误记录

```java
    public static class ErrorRecord {
        public final long timestamp;
        public final String exceptionClass;
        public final String message;
        public final String stackTrace;
        public final ErrorSeverity severity;
        public final String context;
        public final String threadName;
    }

    public static class ErrorStatistics {
        public final long totalErrors;
        public final int consecutiveErrors;
        public final long lastErrorTime;
        public final int historySize;
        public final long warningCount;
        public final long recoverableCount;
        public final long criticalCount;
        public final long fatalCount;
    }
```

---

## 零拷贝初始化

```java
    public boolean initializeZeroCopy(long vkDevice, long vkPhysicalDevice) {
        if (zeroCopyInitialized) return true;

        if (vkDevice == 0 || vkPhysicalDevice == 0) {
            return false;
        }

        if (!validateAllPreconditions()) {
            return false;
        }

        if (!isZeroCopySupported()) {
            return false;
        }

        cachedVkDevice = vkDevice;
        cachedVkPhysicalDevice = vkPhysicalDevice;

        boolean result = nativeInitializeZeroCopy(vkDevice, vkPhysicalDevice);
        if (result) {
            zeroCopyInitialized = true;
        }

        return result;
    }
```

---

## 原生方法声明

```java
    public static native boolean nativeInitializeZeroCopy(
        long vkDevice, long vkPhysicalDevice
    );

    public static native long[] nativeCreateZeroCopyTexture(
        int width, int height, int glInternalFormat, boolean isDepth
    );

    public static native long nativeCreateZeroCopySemaphore();

    public static native void nativeDestroyZeroCopyTexture(
        int glTexture, long vkImage, long vkMemory
    );

    public static native void nativeDestroyZeroCopySemaphore(long vkSemaphore);

    public static native void nativeCleanupZeroCopy();
```

---

## 清理

```java
    public void cleanup() {
        // 删除共享纹理
        for (Map.Entry<Integer, SharedTexture> entry : sharedTextures.entrySet()) {
            int glTexture = entry.getKey();
            SharedTexture tex = entry.getValue();

            GL32.glDeleteTextures(glTexture);
            EXTMemoryObject.glDeleteMemoryObjectsEXT(tex.memoryObject);
            nativeDestroyZeroCopyTexture(
                glTexture,
                tex.vkImageHandle,
                tex.memoryObject != 0 ? tex.memoryObject : tex.vkImageHandle
            );
        }
        sharedTextures.clear();
        vkToGlTextureMap.clear();

        // 删除信号量
        if (glImportedSemaphore > 0) {
            EXTSemaphore.glDeleteSemaphoresEXT(glImportedSemaphore);
        }
        if (glSemaphore > 0) {
            EXTSemaphore.glDeleteSemaphoresEXT(glSemaphore);
        }
        if (glMemoryObject > 0) {
            EXTMemoryObject.glDeleteMemoryObjectsEXT(glMemoryObject);
        }

        destroySemaphorePools();

        if (zeroCopyInitialized) {
            nativeCleanupZeroCopy();
        }

        initialized = false;
        zeroCopyInitialized = false;
    }
```

---

## 使用示例

```java
// 获取实例
FSR3GLVulkanInterop interop = FSR3GLVulkanInterop.getInstance();

// 初始化
interop.initialize();

// 初始化零拷贝
interop.initializeZeroCopy(vkDevice, vkPhysicalDevice);

// 导入 Vulkan 图像到 GL
int glTexture = interop.importVulkanImageToGL(
    vkImageId, width, height, VK_FORMAT_R8G8B8A8_UNORM, "sharedTexture"
);

// 创建零拷贝纹理
int zeroCopyTex = interop.createZeroCopyTexture(
    width, height, GL_RGBA8, false
);

// 获取 Vulkan 图像
long vkImage = interop.getVkImage(glTexture);

// 导入 Vulkan 信号量
int glSem = interop.importVulkanSharedSemaphore(vkSemaphoreId);

// 信号通知
interop.signalSemaphore(glSemaphore, textureId, GL_LAYOUT_TRANSFER_DST_EXT);

// 信号等待
interop.waitSemaphore(glSemaphore, textureId, GL_LAYOUT_SHADER_READ_ONLY_EXT);

// 使用信号量池
long semValue = interop.acquireRenderCompleteSemaphore();
// ... 使用信号量 ...
interop.releaseRenderCompleteSemaphore(semValue);

// 验证
interop.logValidationResults();

// 清理
interop.cleanup();
```

---

## 相关文档

- [GLInterop](gl-interop.md) - Java 层 GL 互操作封装
- [零拷贝实现](09_GL_VK_Interop/zero-copy.md) - 零拷贝详解
- [互操作核心](09_GL_VK_Interop/core.md) - 互操作核心机制
