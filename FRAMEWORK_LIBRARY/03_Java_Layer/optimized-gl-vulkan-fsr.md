# 优化 GL-Vulkan FSR 渲染器

## 概述

`OptimizedGLVulkanFSR.java` 是一个高度优化的 FSR 渲染器，实现了多种渲染模式的自适应降级机制，包括零拷贝模式、标准模式和最小模式。

**源码位置**: `src/main/java/com/framegeneration/fsr3/OptimizedGLVulkanFSR.java`

---

## 单例模式

```java
private static volatile OptimizedGLVulkanFSR instance;
private static final Object LOCK = new Object();

public static OptimizedGLVulkanFSR getInstance() {
    if (instance == null) {
        synchronized (LOCK) {
            if (instance == null) {
                instance = new OptimizedGLVulkanFSR();
            }
        }
    }
    return instance;
}
```

---

## 渲染模式

```java
public enum RenderMode {
    ZERO_COPY("Zero-copy mode", "Vulkan shared texture + semaphore sync", 3),
    STANDARD("Standard mode", "OpenGL texture copy + shader processing", 2),
    MINIMAL("Minimal mode", "Basic rendering only, no FSR", 1),
    DISABLED("Disabled mode", "FSR fully disabled", 0);

    private final String name;
    private final String description;
    private final int level;

    public boolean isHigherThan(RenderMode other) {
        return this.level > other.level;
    }

    public boolean isLowerThan(RenderMode other) {
        return this.level < other.level;
    }
}
```

---

## 核心组件

```java
private FSRFrameBuffer lowResBuffer;
private FSRFrameBuffer depthBuffer;
private FSRFrameBuffer outputBuffer;
private FSRFrameBuffer historyBuffer;

private FSR3CameraJitter cameraJitter;
private FSR3GLVulkanInterop interop;

// P1-2: 自适应帧节奏控制器
private AdaptiveFramePacingController framePacingController;

// 异步执行器
private volatile ExecutorService asyncExecutor = null;

// Vulkan 共享资源
private long vkSharedInputImage = 0;
private long vkSharedOutputImage = 0;
private long vkSharedDepthImage = 0;
private long vkRenderCompleteSemaphore = 0;
private long vkFSRCompleteSemaphore = 0;
```

---

## 待处理帧队列

```java
private static final class PendingFrame {
    final long frameId;
    final float jitterX;
    final float jitterY;
    final float sharpness;
    final float deltaTime;
    final long vkRenderCompleteSem;
    final long vkFSRCompleteSem;
    final int glFSRCompleteSem;
    final int glOutputTexture;
    final AtomicBoolean completed = new AtomicBoolean(false);
    final AtomicBoolean blitted = new AtomicBoolean(false);
}

private final ConcurrentLinkedQueue<PendingFrame> pendingFrames = new ConcurrentLinkedQueue<>();
private final AtomicReference<PendingFrame> lastCompletedFrame = new AtomicReference<>(null);
private static final int MAX_PENDING_FRAMES = 3;
```

---

## 降级状态

```java
public static class DegradationStatus {
    public final RenderMode currentMode;
    public final RenderMode previousMode;
    public final String reason;
    public final long degradationTime;
    public final int degradationCount;
    public final boolean isDegraded;
    public final long uptimeMs;
}
```

---

## Vulkan 格式常量

```java
private static final int VK_FORMAT_R8G8B8A8_UNORM = 37;
private static final int VK_FORMAT_D24_UNORM_S8_UINT = 45;
private static final int VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT = 0x00000004;
private static final int VK_IMAGE_USAGE_SAMPLED_BIT = 0x00000002;
private static final int VK_IMAGE_USAGE_STORAGE_BIT = 0x00000008;
private static final int VK_IMAGE_USAGE_TRANSFER_SRC_BIT = 0x00000001;
private static final int VK_IMAGE_USAGE_TRANSFER_DST_BIT = 0x00000010;
private static final int VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT = 0x00000020;
```

---

## 初始化

```java
public boolean initialize(int renderWidth, int renderHeight,
                         int displayWidth, int displayHeight,
                         float renderScale) {
    // 1. 检测原生库可用性
    nativeLibraryAvailable = checkNativeLibrary();

    // 2. 初始化 GL-VK 互操作
    interop = FSR3GLVulkanInterop.getInstance();
    zeroCopyEnabled = interop.initialize();

    // 3. 创建帧缓冲
    lowResBuffer = new FSRFrameBuffer(renderWidth, renderHeight);
    depthBuffer = new FSRFrameBuffer(renderWidth, renderHeight);
    outputBuffer = new FSRFrameBuffer(displayWidth, displayHeight);
    historyBuffer = new FSRFrameBuffer(displayWidth, displayHeight);

    // 4. 初始化 FSR 抖动系统
    cameraJitter = new FSR3CameraJitter();

    // 5. 启动异步执行器
    asyncExecutor = Executors.newFixedThreadPool(2);

    initialized = true;
    return true;
}
```

---

## 帧处理

```java
public void renderFrame(long colorTexture, long depthTexture, long outputTexture) {
    if (!initialized) return;

    frameCount.incrementAndGet();
    lastFrameStartTime = System.nanoTime();

    // 1. 保存 GL 状态
    saveGLState();

    // 2. 应用抖动
    cameraJitter.applyJitter(frameCount.get(), renderWidth, renderHeight);

    // 3. 分发 FSR 处理
    switch (getCurrentRenderMode()) {
        case ZERO_COPY:
            renderZeroCopyMode(colorTexture, depthTexture, outputTexture);
            break;
        case STANDARD:
            renderStandardMode(colorTexture, depthTexture, outputTexture);
            break;
        case MINIMAL:
            renderMinimalMode(colorTexture, depthTexture, outputTexture);
            break;
    }

    // 4. 恢复 GL 状态
    restoreGLState();

    // 5. 更新帧节奏
    updateFramePacing();
}
```

---

## 零拷贝渲染模式

```java
private void renderZeroCopyMode(long colorTexture, long depthTexture, long outputTexture) {
    // 1. 获取信号量
    long renderCompleteSem = interop.acquireSemaphore();
    long fsrCompleteSem = interop.acquireSemaphore();

    // 2. 创建待处理帧
    PendingFrame frame = new PendingFrame(
        frameCount.get(), jitterX, jitterY, sharpness,
        calculateDeltaTime(), renderCompleteSem, fsrCompleteSem,
        getGLFSRSemaphore(), (int)outputTexture
    );

    // 3. 提交到异步执行器
    pendingFrames.offer(frame);

    // 4. 执行零拷贝 FSR
    asyncExecutor.submit(() -> {
        interop.executeZeroCopyFSR(
            frame.vkInputImage, frame.vkOutputImage,
            frame.renderWidth, frame.renderHeight,
            frame.displayWidth, frame.displayHeight,
            frame.jitterX, frame.jitterY,
            frame.sharpness, frame.deltaTime
        );
        frame.completed.set(true);
    });

    // 5. 等待并 blit 结果
    waitForFrameCompletion(frame);
    blitToScreen(frame.glOutputTexture);
}
```

---

## 标准渲染模式

```java
private void renderStandardMode(long colorTexture, long depthTexture, long outputTexture) {
    // 1. 复制纹理到本地缓冲区
    lowResBuffer.bind();
    GL30.glBindTexture(GL11.GL_TEXTURE_2D, (int)colorTexture);
    GL30.glCopyTexImage2D(GL11.GL_TEXTURE_2D, 0, GL11.GL_RGBA8, 0, 0, renderWidth, renderHeight, 0);
    lowResBuffer.unbind();

    // 2. 复制深度到本地缓冲区
    depthBuffer.bind();
    GL30.glBindTexture(GL11.GL_TEXTURE_2D, (int)depthTexture);
    GL30.glCopyTexImage2D(GL11.GL_TEXTURE_2D, 0, GL30.GL_DEPTH_COMPONENT24, 0, 0, renderWidth, renderHeight, 0);
    depthBuffer.unbind();

    // 3. 执行 FSR 上采样 shader
    executeUpscaleShader(lowResBuffer.getTexture(), depthBuffer.getTexture(), outputBuffer.getTexture());

    // 4. 复制到输出
    blitToScreen(outputBuffer.getTexture());
}
```

---

## GL 状态保存/恢复

```java
private void saveGLState() {
    savedFBO = GL11.glGetInteger(GL30.GL_FRAMEBUFFER_BINDING);
    savedReadFBO = GL11.glGetInteger(GL30.GL_READ_FRAMEBUFFER_BINDING);
    savedDrawFBO = GL11.glGetInteger(GL30.GL_DRAW_FRAMEBUFFER_BINDING);

    GL11.glGetIntegerv(GL11.GL_VIEWPORT, savedViewport);
    GL30.glGetIntegerv(GL30.GL_SCISSOR_BOX, savedScissorBox);

    savedDepthTest = GL11.glGetBoolean(GL11.GL_DEPTH_TEST);
    savedBlend = GL11.glGetBoolean(GL11.GL_BLEND);
    savedCullFace = GL11.glGetBoolean(GL11.GL_CULL_FACE);
    savedScissorTest = GL11.glGetBoolean(GL30.GL_SCISSOR_TEST);
    savedStencilTest = GL11.glGetBoolean(GL11.GL_STENCIL_TEST);
    savedMultisample = GL30.glGetBoolean(GL30.GL_MULTISAMPLE);
}

private void restoreGLState() {
    GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, savedFBO);
    GL11.glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);

    if (savedDepthTest) GL11.glEnable(GL11.GL_DEPTH_TEST);
    else GL11.glDisable(GL11.GL_DEPTH_TEST);
    // ... 恢复其他状态
}
```

---

## 帧节奏控制

```java
private void updateFramePacing() {
    long currentTime = System.nanoTime();
    long frameTime = currentTime - lastFrameStartTime;

    if (lastFrameTime > 0) {
        float frameTimeMs = frameTime / 1_000_000.0f;
        avgFrameTime = avgFrameTime * 0.9f + frameTimeMs * 0.1f;

        // PID 控制器调整
        if (framePacingController != null) {
            framePacingController.addFrameTime(frameTimeMs);
        }
    }

    lastFrameTime = frameTime;
    framesProcessed++;
}
```

---

## 降级检测

```java
private RenderMode getCurrentRenderMode() {
    if (!frameGenerationEnabled) {
        return RenderMode.DISABLED;
    }

    // 检查连续错误
    if (consecutiveErrors > MAX_CONSECUTIVE_ERRORS) {
        return RenderMode.MINIMAL;
    }

    // 检查 FPS
    float currentFPS = 1000.0f / Math.max(avgFrameTime, 1.0f);
    if (currentFPS < MIN_TARGET_FPS && zeroCopyEnabled) {
        return RenderMode.STANDARD;
    }

    return zeroCopyEnabled ? RenderMode.ZERO_COPY : RenderMode.STANDARD;
}
```

---

## 清理

```java
public void cleanup() {
    if (!initialized) return;

    // 等待所有待处理帧完成
    asyncExecutor.shutdown();
    try {
        asyncExecutor.awaitTermination(5, TimeUnit.SECONDS);
    } catch (InterruptedException e) {
        Thread.currentThread().interrupt();
    }

    // 清理帧缓冲
    lowResBuffer.delete();
    depthBuffer.delete();
    outputBuffer.delete();
    historyBuffer.delete();

    // 清理 Vulkan 资源
    if (zeroCopyEnabled) {
        interop.cleanup();
    }

    initialized = false;
}
```

---

## 渲染模式对比

| 模式 | 级别 | 性能 | 质量 | 适用场景 |
|------|------|------|------|----------|
| `ZERO_COPY` | 3 | 最高 | 最高 | 高端 GPU |
| `STANDARD` | 2 | 中等 | 中等 | 中端 GPU |
| `MINIMAL` | 1 | 最低 | 基础 | 低端 GPU |
| `DISABLED` | 0 | 原始 | 原始 | 故障恢复 |

---

## 相关文档

- [零拷贝 FSR 渲染器](zero-copy-fsr-renderer.md)
- [FSR3 互操作](fsr3-glvk-interop.md)
- [自适应帧节奏](adaptive-frame-pacing.md)
