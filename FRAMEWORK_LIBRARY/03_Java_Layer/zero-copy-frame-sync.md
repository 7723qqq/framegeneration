# 零拷贝帧同步

## 概述

`ZeroCopyFrameSync.java` 实现了基于 OpenGL 与 Vulkan 互操作的零拷贝帧同步机制，支持信号量同步和 FSR 调度。

**源码位置**: `src/main/java/com/framegeneration/fsr3/ZeroCopyFrameSync.java`

---

## 核心组件

```java
public class ZeroCopyFrameSync {
    private final ReentrantLock frameLock = new ReentrantLock();
    private GLVulkanInterop interop;
    private FSR3GLVulkanInterop glVulkanInterop;

    private int inputTexture = 0;
    private int outputTexture = 0;
    private int depthTexture = 0;
    private int motionTexture = 0;

    private long vkInputImage = 0;
    private long vkOutputImage = 0;
    private long vkDepthImage = 0;
    private long vkMotionImage = 0;

    private AtomicLong semaphoreValue = new AtomicLong(0);
    private boolean zeroCopyEnabled = false;
}
```

---

## 单例模式

```java
private static volatile ZeroCopyFrameSync instance;
private static final Object LOCK = new Object();

public static ZeroCopyFrameSync getInstance() {
    if (instance == null) {
        synchronized (LOCK) {
            if (instance == null) {
                instance = new ZeroCopyFrameSync();
            }
        }
    }
    return instance;
}
```

---

## 初始化

```java
public boolean initialize(int renderW, int renderH, int displayW, int displayH) {
    if (initialized) {
        return true;
    }

    glVulkanInterop.initialize();

    zeroCopyEnabled = glVulkanInterop.isZeroCopySupported();

    if (!interop.initialize()) {
        return false;
    }

    boolean frameSyncInit = interop.initializeFrameSync(renderW, renderH, displayW, displayH);
    if (!frameSyncInit) {
        return false;
    }

    boolean texturesCreated = createSharedTextures();
    if (!texturesCreated) {
        return false;
    }

    interop.setSharedTextures(inputTexture, outputTexture, vkInputImage, vkOutputImage);

    initialized = true;
    return true;
}
```

---

## 零拷贝纹理创建

```java
private boolean createZeroCopyTextures() {
    // 颜色纹理
    inputTexture = glVulkanInterop.createZeroCopyTexture(renderWidth, renderHeight, colorFormat, false);
    vkInputImage = glVulkanInterop.getVkImage(inputTexture);

    // 输出纹理
    outputTexture = glVulkanInterop.createZeroCopyTexture(displayWidth, displayHeight, colorFormat, false);
    vkOutputImage = glVulkanInterop.getVkImage(outputTexture);

    // 深度纹理
    depthTexture = glVulkanInterop.createZeroCopyTexture(renderWidth, renderHeight, depthFormat, true);
    vkDepthImage = glVulkanInterop.getVkImage(depthTexture);

    // 运动矢量纹理
    motionTexture = glVulkanInterop.createZeroCopyTexture(renderWidth, renderHeight, motionFormat, false);
    vkMotionImage = glVulkanInterop.getVkImage(motionTexture);

    // 创建 FBO
    inputFbo = GL30.glGenFramebuffers();
    GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, inputFbo);
    GL30.glFramebufferTexture2D(GL30.GL_FRAMEBUFFER, GL30.GL_COLOR_ATTACHMENT0,
        GL11.GL_TEXTURE_2D, inputTexture, 0);
    GL30.glFramebufferTexture2D(GL30.GL_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT,
        GL11.GL_TEXTURE_2D, depthTexture, 0);

    return true;
}
```

---

## 降级纹理创建

```java
private boolean createFallbackTextures() {
    // 使用标准 OpenGL 纹理代替零拷贝
    inputTexture = GL11.glGenTextures();
    GL11.glBindTexture(GL11.GL_TEXTURE_2D, inputTexture);
    GL11.glTexImage2D(GL11.GL_TEXTURE_2D, 0, GL11.GL_RGBA8, renderWidth, renderHeight,
        0, GL11.GL_RGBA, GL11.GL_UNSIGNED_BYTE, null);
    // ... 类似创建其他纹理

    return true;
}
```

---

## 帧同步循环

```java
public void beginFrame() {
    frameLock.lock();
    try {
        frameCount++;
        lastFrameTime = System.nanoTime();
        saveGLState();

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, inputFbo);
        GL11.glViewport(0, 0, renderWidth, renderHeight);
        GL11.glClear(GL11.GL_COLOR_BUFFER_BIT | GL11.GL_DEPTH_BUFFER_BIT);

        interop.beginFrame();
    } finally {
        frameLock.unlock();
    }
}

public void endFrame() {
    frameLock.lock();
    try {
        restoreGLState();

        if (zeroCopyEnabled && vkInputImage != 0 && vkOutputImage != 0) {
            long waitValue = semaphoreValue.get() + 1;
            long signalValue = waitValue + 1;

            boolean success = interop.dispatchFSRWithSync(
                vkInputImage, vkOutputImage,
                renderWidth, renderHeight,
                displayWidth, displayHeight,
                waitValue, signalValue
            );

            if (success) {
                semaphoreValue.set(signalValue);
            } else {
                processFallback();
                semaphoreValue.incrementAndGet();
            }
        } else {
            processFallback();
            semaphoreValue.incrementAndGet();
        }
    } finally {
        frameLock.unlock();
    }
}
```

---

## 显示输出

```java
public void present() {
    frameLock.lock();
    try {
        if (zeroCopyEnabled) {
            long waitValue = semaphoreValue.get();
            boolean success = interop.waitSemaphore(waitValue, outputTexture, SEMAPHORE_TIMEOUT_NS);

            if (!success) {
                LOGGER.warn("Semaphore wait failed");
            }

            blitOutputToScreen();
        }
    } finally {
        frameLock.unlock();
    }
}

private void blitOutputToScreen() {
    int savedReadFbo = GL11.glGetInteger(GL30.GL_READ_FRAMEBUFFER_BINDING);
    int savedDrawFbo = GL11.glGetInteger(GL30.GL_DRAW_FRAMEBUFFER_BINDING);

    int tempFbo = GL30.glGenFramebuffers();
    GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, tempFbo);
    GL30.glFramebufferTexture2D(GL30.GL_READ_FRAMEBUFFER, GL30.GL_COLOR_ATTACHMENT0,
        GL11.GL_TEXTURE_2D, outputTexture, 0);
    GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);

    GL30.glBlitFramebuffer(0, 0, displayWidth, displayHeight,
        0, 0, displayWidth, displayHeight,
        GL11.GL_COLOR_BUFFER_BIT, GL11.GL_LINEAR);

    GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, savedReadFbo);
    GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, savedDrawFbo);
}
```

---

## GL 状态保存/恢复

```java
private void saveGLState() {
    savedFbo = GL11.glGetInteger(GL30.GL_FRAMEBUFFER_BINDING);

    try (org.lwjgl.system.MemoryStack stack = org.lwjgl.system.MemoryStack.stackPush()) {
        java.nio.IntBuffer viewportBuffer = stack.mallocInt(4);
        GL11.glGetIntegerv(GL11.GL_VIEWPORT, viewportBuffer);
        savedViewport[0] = viewportBuffer.get(0);
        savedViewport[1] = viewportBuffer.get(1);
        savedViewport[2] = viewportBuffer.get(2);
        savedViewport[3] = viewportBuffer.get(3);
    }

    glStateSaved = true;
}

private void restoreGLState() {
    if (!glStateSaved) return;
    GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, savedFbo);
    GL11.glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);
    glStateSaved = false;
}
```

---

## 纹理格式

| 纹理 | 格式 | 说明 |
|------|------|------|
| `inputTexture` | `GL_RGBA8` | 颜色输入 |
| `outputTexture` | `GL_RGBA8` | 颜色输出 |
| `depthTexture` | `GL_DEPTH_COMPONENT24` | 深度缓冲 |
| `motionTexture` | `GL_RG16F` | 运动矢量 |

---

## 信号量超时

```java
private static final long SEMAPHORE_TIMEOUT_NS = 1_000_000_000L;  // 1秒
```

---

## 相关文档

- [FSR3 互操作](fsr3-glvk-interop.md)
- [零拷贝 FSR 渲染器](zero-copy-fsr-renderer.md)
- [同步管理器](sync-manager-java.md)
