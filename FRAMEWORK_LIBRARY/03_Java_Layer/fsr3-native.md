# FSR3Native JNI 绑定详解

## 概述

`FSR3Native` 是 Java 层与原生 C++ 代码之间的 JNI 绑定类，提供了所有 Vulkan/FSR3 操作的原生调用接口。

**源码位置**: `src/main/java/com/framegeneration/fsr3/FSR3Native.java`

---

## 类结构

```java
package com.framegeneration.fsr3;

public class FSR3Native {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Native.class);
    private static volatile boolean isNativeLoaded = false;

    static {
        try {
            if (SelfContainedNativeLoader.loadNativeLibrary()) {
                isNativeLoaded = true;
                FSR3Manager.setNativeLibraryLoaded(true);
            } else {
                isNativeLoaded = false;
                FSR3Manager.setNativeLibraryLoaded(false);
            }
        } catch (UnsatisfiedLinkError e) {
            isNativeLoaded = false;
            FSR3Manager.setNativeLibraryLoaded(false);
        }
    }
```

---

## 原生库加载

### 静态初始化块

```java
    static {
        try {
            if (SelfContainedNativeLoader.loadNativeLibrary()) {
                isNativeLoaded = true;
                FSR3Manager.setNativeLibraryLoaded(true);
                FSR3Logger.info("[FSR3Native] Native library loaded successfully");
            } else {
                isNativeLoaded = false;
                FSR3Manager.setNativeLibraryLoaded(false);
                FSR3Logger.error("[FSR3Native] Failed to load native library: {}",
                    SelfContainedNativeLoader.getFailureReason());
            }
        } catch (UnsatisfiedLinkError e) {
            isNativeLoaded = false;
            FSR3Manager.setNativeLibraryLoaded(false);
            FSR3Logger.error("[FSR3Native] Failed to load native library: {}", e.getMessage());
        }
    }
```

### 查询方法

```java
    public static boolean isNativeLibraryLoaded() {
        return isNativeLoaded;
    }
```

---

## Vulkan 后端

### 初始化与关闭

```java
    /**
     * Initialize Vulkan backend with device handles.
     * @return [devicePtr, physicalDevicePtr] or empty array on failure
     */
    public static native long[] initializeVulkanBackend();

    /**
     * Shutdown all native resources.
     */
    public static native void shutdown();

    public static native void cleanupVulkanBackend();

    /**
     * Wait for Vulkan device to finish all pending operations.
     * Should be called before destroying Vulkan resources.
     * @param device The Vulkan device handle
     * @return true if successful
     */
    public static native boolean waitDeviceIdle(long device);
```

---

## 上下文管理

```java
    /**
     * Create FSR3 context with Vulkan handles and dimensions.
     * @param vkInstance Vulkan instance handle
     * @param physicalDevice Vulkan physical device handle
     * @param device Vulkan device handle
     * @param renderWidth Render width (upscaling source)
     * @param renderHeight Render height (upscaling source)
     * @param displayWidth Display width (upscaling target)
     * @param displayHeight Display height (upscaling target)
     * @param frameGenEnabled Enable frame generation
     * @return Context handle, or 0 on failure
     */
    public static native long createFSR3Context(
        long vkInstance,
        long physicalDevice,
        long device,
        int renderWidth,
        int renderHeight,
        int displayWidth,
        int displayHeight,
        boolean frameGenEnabled
    );

    public static native void destroyFSR3Context(long contextHandle);
```

---

## 帧生成调度

### 基本调度

```java
    /**
     * Dispatch FSR3 upscaling.
     * @param contextHandle FSR3 context handle
     * @param colorTexture Color texture handle
     * @param depthTexture Depth texture handle
     * @param motionVectorTexture Motion vector texture handle
     * @param outputTexture Output texture handle
     * @return true if dispatch succeeded
     */
    public static native boolean dispatchFSR3(
        long contextHandle,
        long colorTexture,
        long depthTexture,
        long motionVectorTexture,
        long outputTexture
    );
```

### 带反应性掩码的调度

```java
    /**
     * Dispatch FSR3 upscaling with reactive mask.
     * @param contextHandle FSR3 context handle
     * @param colorTexture Color texture handle
     * @param depthTexture Depth texture handle
     * @param motionVectorTexture Motion vector texture handle
     * @param reactiveMask Reactive mask texture handle
     * @param outputTexture Output texture handle
     * @return true if dispatch succeeded
     */
    public static native boolean dispatchFSR3WithReactive(
        long contextHandle,
        long colorTexture,
        long depthTexture,
        long motionVectorTexture,
        long reactiveMask,
        long outputTexture
    );
```

### 带同步的调度

```java
    /**
     * Dispatch FSR3 with semaphore synchronization.
     * @param colorTex Color texture handle
     * @param depthTex Depth texture handle
     * @param width Render width
     * @param height Render height
     * @param displayW Display width
     * @param displayH Display height
     * @param waitSem Wait semaphore handle
     * @param signalSem Signal semaphore handle
     * @return true if dispatch succeeded
     */
    public static native boolean dispatchFSRWithSync(
        long colorTex,
        long depthTex,
        int width,
        int height,
        int displayW,
        int displayH,
        long waitSem,
        long signalSem
    );
```

### 带抖动偏移的调度

```java
    /**
     * Dispatch FSR3 upscaling with zero-copy.
     * @param colorTexture Color texture handle
     * @param depthTexture Depth texture handle
     * @param motionTexture Motion vector texture handle
     * @param outputTexture Output texture handle
     * @param jitterX Jitter offset X
     * @param jitterY Jitter offset Y
     * @param frameIndex Current frame index
     * @return true if dispatch succeeded
     */
    public static native boolean dispatchUpscale(
        long colorTexture,
        long depthTexture,
        long motionTexture,
        long outputTexture,
        float jitterX,
        float jitterY,
        int frameIndex
    );
```

---

## 上下文更新

```java
    public static native void updateFSR3Context(
        long contextHandle,
        int frameIndex,
        float jitterX,
        float jitterY
    );

    public static native void updateFSR3ContextDimensions(
        int renderWidth,
        int renderHeight,
        int displayWidth,
        int displayHeight
    );

    /**
     * Update FSR3 context dimensions with handle (wrapper for compatibility).
     * @param handle FSR3 context handle (ignored for now)
     * @param renderWidth Render width
     * @param renderHeight Render height
     * @param displayWidth Display width
     * @param displayHeight Display height
     */
    public static void updateFSR3ContextDimensions(
        long handle,
        int renderWidth,
        int renderHeight,
        int displayWidth,
        int displayHeight
    ) {
        LOGGER.warn("updateFSR3ContextDimensions: context handle {} ignored - using global context", handle);
        updateFSR3ContextDimensions(renderWidth, renderHeight, displayWidth, displayHeight);
    }
```

---

## 历史缓冲管理

```java
    /**
     * Reset FSR3 history buffers.
     * Should be called on scene change.
     */
    public static native void resetHistory();

    public static native void cleanup();

    public static native void cleanupFSR3Native();
```

---

## 锐度控制

```java
    /**
     * Set sharpness for FSR3.
     * @param contextHandle FSR3 context handle (0 for global)
     * @param sharpness Sharpness value (0.0 - 2.0, where 0 is max sharpening)
     */
    public static native void setSharpnessForContext(long contextHandle, float sharpness);

    /**
     * Set global sharpness for FSR3 (uses context handle 0).
     * @param sharpness Sharpness value (0.0 - 2.0, where 0 is max sharpening)
     */
    public static void setSharpness(float sharpness) {
        setSharpnessForContext(0L, sharpness);
    }

    @Deprecated
    public static void setSharpness(long contextHandle, float sharpness) {
        setSharpnessForContext(contextHandle, sharpness);
    }

    public static native float getSharpness(long contextHandle);
```

---

## 抖动偏移

```java
    /**
     * Get jitter offset for current frame.
     * @param contextHandle FSR3 context handle
     * @param frameIndex Current frame index
     * @param outXY Output array [x, y]
     */
    public static native void getJitterOffset(long contextHandle, int frameIndex, float[] outXY);
```

---

## 全局设置

```java
    public static native void setFSRVersion(int version);

    public static native void setMVPMatrices(float[] viewMatrix, float[] projMatrix);

    public static native void setPreviousMVPMatrices(float[] viewMatrix, float[] projMatrix);

    public static native float[] getStats();

    public static float[] getStats(long contextHandle) {
        return ContextFacade.getStats(contextHandle);
    }

    public static native String getLastError();

    public static native String getVersion();

    public static native void setRenderScale(float scale);
```

---

## 特性检查

```java
    /**
     * Check if FSR4 is supported on this hardware.
     * @return true if FSR4 is available
     */
    public static native boolean isFSR4Supported();
```

---

## 交换链管理

```java
    public static native long getWindowHandle();

    public static native boolean initializeSwapChain(long windowHandle, int width, int height, boolean vsync);

    public static native void recreateSwapChain(int width, int height);

    public static native boolean recreateSwapChainWithResult(int width, int height);

    public static native void destroySwapChain();

    public static native void setPresentMode(boolean enabled);
```

---

## 同步信号量

### Timeline 信号量

```java
    /**
     * Create a Vulkan shared semaphore.
     * @return Semaphore handle
     */
    public static native long createVulkanSharedSemaphore();

    public static native void destroyVulkanSharedSemaphore(long semaphore);

    public static native long getVulkanSharedSemaphoreHandle(long semaphore);

    /**
     * Signal timeline semaphore.
     * @param value Timeline value
     * @param texture Associated texture
     */
    public static native void signalSemaphore(long value, int texture);

    /**
     * Wait on timeline semaphore.
     * @param value Timeline value to wait for
     * @param texture Associated texture
     * @param timeoutNs Timeout in nanoseconds
     * @return true if waited successfully
     */
    public static native boolean waitSemaphore(long value, int texture, long timeoutNs);

    public static native long getSemaphoreValueSync();

    public static native long getGLTimelineSemaphore();

    public static native int getGLTimelineSemaphoreInt();

    public static native long getVkTimelineSemaphoreHandle();
```

---

## GL/Vulkan 互操作

### 纹理导入

```java
    /**
     * Import a GL texture into Vulkan via the context.
     * @param contextHandle FSR3 context handle (0 for global)
     * @param glTextureId OpenGL texture ID
     * @param width Texture width
     * @param height Texture height
     * @param format Vulkan format integer (e.g. VK_FORMAT_R8G8B8A8_UNORM = 37)
     * @param sharedHandle Win32 handle of the GL texture's exported memory
     * @return VkImage handle as jlong, or 0 on failure
     */
    public static native long importGLTexture(
        long contextHandle,
        int glTextureId,
        int width,
        int height,
        int format,
        long sharedHandle
    );

    /**
     * Import a GL texture without shared memory handle.
     */
    public static long importGLTexture(
        long contextHandle,
        int glTextureId,
        int width,
        int height,
        int format
    ) {
        return importGLTexture(contextHandle, glTextureId, width, height, format, 0L);
    }

    public static native void releaseTexture(long contextHandle, long texturePtr);

    public static native long createVulkanSharedImage(int width, int height, int format, int usage);

    public static native void destroyVulkanSharedImage(long image);
```

---

## 零拷贝 FSR3

```java
    /**
     * Initialize FSR3 with zero-copy support.
     */
    public static native boolean initializeFSR3ZeroCopy(
        int renderW,
        int renderH,
        int displayW,
        int displayH
    );

    /**
     * Dispatch FSR3 with zero-copy.
     */
    public static native boolean dispatchFSR3ZeroCopy(
        long colorTex,
        long depthTex,
        long motionTex,
        long outputTex,
        float jitterX,
        float jitterY,
        float sharpness,
        float deltaTime,
        boolean reset
    );

    public static native void cleanupFSR3ZeroCopy();
```

---

## FSR4 支持

```java
    public static native boolean initializeFSR4(int width, int height, boolean useVulkan);

    public static native void cleanupFSR4();

    public static native long dispatchFSR4Pipeline(long pipeline, long colorTex, long outputTex);

    public static native long createLightweightNNPipeline(
        int srcWidth,
        int srcHeight,
        int dstWidth,
        int dstHeight
    );

    public static native boolean dispatchLightweightNN(long pipeline, long colorTexture, long outputTexture);

    public static native void destroyLightweightNNPipeline(long pipeline);

    public static native long blendFSR4Outputs(long colorTexture, long outputTexture, float blendFactor);

    public static native boolean blendFSR4OutputsBoolean(long colorTexture, long outputTexture, float blendFactor);
```

---

## Vulkan 内存管理

```java
    public static native long nativeAllocateVulkanMemory(long size, int memoryTypeIndex);

    public static native long nativeCreateVulkanImage(
        int width,
        int height,
        int format,
        int usage,
        int[] outMemoryTypeIndex
    );

    public static native void nativeFreeVulkanMemory(long memoryHandle);

    public static native void nativeDestroyVulkanImage(long imageHandle);

    public static native boolean nativeBindImageMemory(long imageHandle, long memoryHandle, long offset);
```

---

## 运动向量

```java
    /**
     * Generate motion vectors from vertex data.
     * @param width Buffer width
     * @param height Buffer height
     * @param vertices Vertex data
     * @param vertexCount Number of vertices
     * @param outTexture Output texture handle
     * @return true if generation succeeded
     */
    public static native boolean generateMotionVectors(
        int width,
        int height,
        float[] vertices,
        int vertexCount,
        long[] outTexture
    );
```

---

## 反应性掩码

```java
    public static native void setReactiveMaskThresholds(float high, float low);
```

---

## 性能统计

```java
    public static native float[] nativeGetStats();

    public static native int nativeGetHistoryFrameCount();

    public static native float[] nativeComputeFrameHistogram(long colorTexture);

    public static native float nativeAnalyzeFrameComplexity(long motionVectorTexture, long depthTexture);

    public static native float nativeGetFrameComplexityScore();
```

---

## 调试可视化

```java
    public static native void nativeSetMotionVectorVisualization(boolean enable);

    public static native void nativeSetReactiveMaskVisualization(boolean enable);

    public static native void nativeSetDepthVisualization(boolean enable);

    public static native void nativeSetPerformanceOverlay(boolean enable);
```

---

## 状态查询

```java
    public static native boolean nativeIsFSR3Initialized();

    public static native String nativeGetVulkanDeviceName();

    public static native FrameTimingStats nativeGetFrameTimingStats();

    public static native void nativeResetPerformanceStats();
```

---

## Vulkan 格式常量参考

| Java 常量 | Vulkan 格式 | 值 |
|-----------|-------------|-----|
| VK_FORMAT_R8G8B8A8_UNORM | RGBA 8bit | 37 |
| VK_FORMAT_R16G16B16A16_SFLOAT | RGBA 16bit float | 41 |
| VK_FORMAT_R32G32B32A32_SFLOAT | RGBA 32bit float | 44 |
| VK_FORMAT_D24_UNORM_S8_UINT | 深度24Stencil8 | 126 |
| VK_FORMAT_D32_SFLOAT | 深度32浮点 | 130 |

---

## 使用示例

### 初始化流程

```java
// 1. 检查原生库
if (!FSR3Native.isNativeLibraryLoaded()) {
    throw new RuntimeException("Native library not loaded");
}

// 2. 初始化 Vulkan 后端
long[] handles = FSR3Native.initializeVulkanBackend();
if (handles == null || handles.length < 2) {
    throw new RuntimeException("Vulkan init failed");
}

// 3. 创建 FSR3 上下文
long context = FSR3Native.createFSR3Context(
    handles[0],  // instance
    handles[1],  // physical device
    handles[2],  // device
    960,         // render width
    540,         // render height
    1920,        // display width
    1080,        // display height
    true         // frame gen enabled
);

// 4. 设置锐度
FSR3Native.setSharpness(0.8f);
```

### 帧调度

```java
// 在渲染循环中
public void onFrame(long colorTex, long depthTex, long mvTex, long outputTex) {
    // 获取抖动偏移
    float[] jitter = new float[2];
    FSR3Native.getJitterOffset(context, frameIndex, jitter);

    // 调度 FSR3
    boolean ok = FSR3Native.dispatchFSR3(
        context,
        colorTex,
        depthTex,
        mvTex,
        outputTex
    );

    if (!ok) {
        LOGGER.error("FSR3 dispatch failed: {}", FSR3Native.getLastError());
    }
}
```

---

## 相关文档

- [FSR3Manager 详解](fsr3-manager-detailed.md) - 管理器完整文档
- [JNI 函数完整参考](04_JNI_Bridge/jni-functions-full.md) - JNI 函数文档
- [FSR3 调度实现](08_FSR_Versions/fsr3-dispatch-impl.md) - 调度详解
