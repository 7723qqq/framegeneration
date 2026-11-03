# 资源管理器

## 概述

`ResourceManager.java` 实现了 FSR3 渲染所需的纹理、FBO 和信号量资源管理，支持零拷贝和降级两种模式。

**源码位置**: `src/main/java/com/framegeneration/fsr3/resource/ResourceManager.java`

---

## 核心组件

```java
public class ResourceManager {
    private final FSR3GLVulkanInterop interop;

    // OpenGL 纹理 ID
    private int inputTexId = -1;
    private int outputTexId = -1;
    private int depthTexId = -1;
    private int motionVectorTexId = -1;
    private int reactivityTexId = -1;

    // OpenGL FBO
    private int inputFbo = -1;
    private int outputFbo = -1;

    // Vulkan 图像句柄
    private long vkInputImage = 0;
    private long vkOutputImage = 0;
    private long vkDepthImage = 0;
    private long vkMotionImage = 0;

    // 信号量
    private int glRenderCompleteSemId = -1;
    private int glFSRCompleteSemId = -1;
    private long vkRenderCompleteSem = 0;
    private long vkFSRCompleteSem = 0;

    private boolean zeroCopyEnabled = false;
}
```

---

## 资源创建入口

```java
public boolean createResources(int renderWidth, int renderHeight,
                               int screenWidth, int screenHeight,
                               boolean zeroCopyEnabled) {
    this.zeroCopyEnabled = zeroCopyEnabled;

    if (zeroCopyEnabled) {
        return createZeroCopyResources(renderWidth, renderHeight, screenWidth, screenHeight);
    } else {
        return createFallbackResources(renderWidth, renderHeight, screenWidth, screenHeight);
    }
}
```

---

## 零拷贝资源创建

```java
private boolean createZeroCopyResources(int renderWidth, int renderHeight,
                                       int screenWidth, int screenHeight) {
    int colorFormat = GL11.GL_RGBA8;
    int depthFormat = GL30.GL_DEPTH_COMPONENT24;
    int motionFormat = GL30.GL_RG16F;
    int reactivityFormat = GL30.GL_R8;

    // 输入纹理 (颜色)
    inputTexId = interop.createZeroCopyTexture(renderWidth, renderHeight, colorFormat, false);
    vkInputImage = interop.getVkImage(inputTexId);

    // 输出纹理
    outputTexId = interop.createZeroCopyTexture(screenWidth, screenHeight, colorFormat, false);
    vkOutputImage = interop.getVkImage(outputTexId);

    // 深度纹理
    depthTexId = interop.createZeroCopyTexture(renderWidth, renderHeight, depthFormat, true);
    vkDepthImage = interop.getVkImage(depthTexId);

    // 运动矢量纹理
    motionVectorTexId = interop.createZeroCopyTexture(renderWidth, renderHeight, motionFormat, false);
    vkMotionImage = interop.getVkImage(motionVectorTexId);

    // 反应性纹理
    reactivityTexId = interop.createZeroCopyTexture(renderWidth, renderHeight, reactivityFormat, false);

    // 创建信号量
    glRenderCompleteSemId = createGLSemaphore();
    glFSRCompleteSemId = createGLSemaphore();

    vkRenderCompleteSem = interop.getVkSemaphore(glRenderCompleteSemId);
    vkFSRCompleteSem = interop.getVkSemaphore(glFSRCompleteSemId);

    return true;
}
```

---

## 降级资源创建

```java
private boolean createFallbackResources(int renderWidth, int renderHeight,
                                       int screenWidth, int screenHeight) {
    // 使用普通 OpenGL 纹理
    inputTexId = interop.createZeroCopyTexture(renderWidth, renderHeight, colorFormat, false);
    outputTexId = interop.createZeroCopyTexture(screenWidth, screenHeight, colorFormat, false);
    depthTexId = interop.createZeroCopyTexture(renderWidth, renderHeight, depthFormat, true);
    motionVectorTexId = interop.createZeroCopyTexture(renderWidth, renderHeight, motionFormat, false);
    reactivityTexId = interop.createZeroCopyTexture(renderWidth, renderHeight, reactivityFormat, false);

    // 创建 FBO
    inputFbo = GL30.glGenFramebuffers();
    outputFbo = GL30.glGenFramebuffers();

    return true;
}
```

---

## 信号量创建

```java
private int createGLSemaphore() {
    try {
        return org.lwjgl.opengl.EXTSemaphore.glGenSemaphoresEXT();
    } catch (Exception e) {
        FSR3Logger.error("[{}] Failed to create GL semaphore: {}", TAG, e.getMessage());
        return -1;
    }
}
```

---

## 纹理格式

| 纹理 | 格式 | 用途 |
|------|------|------|
| `inputTexId` | `GL_RGBA8` | 渲染输入 |
| `outputTexId` | `GL_RGBA8` | 上采样输出 |
| `depthTexId` | `GL_DEPTH_COMPONENT24` | 深度缓冲 |
| `motionVectorTexId` | `GL_RG16F` | 运动矢量 |
| `reactivityTexId` | `GL_R8` | 像素反应性 |

---

## 资源清理

```java
public void cleanup() {
    // 删除信号量
    if (glRenderCompleteSemId > 0) {
        org.lwjgl.opengl.EXTSemaphore.glDeleteSemaphoresEXT(glRenderCompleteSemId);
        glRenderCompleteSemId = -1;
    }
    if (glFSRCompleteSemId > 0) {
        org.lwjgl.opengl.EXTSemaphore.glDeleteSemaphoresEXT(glFSRCompleteSemId);
        glFSRCompleteSemId = -1;
    }

    // 删除 FBO
    if (inputFbo > 0) { GL30.glDeleteFramebuffers(inputFbo); inputFbo = -1; }
    if (outputFbo > 0) { GL30.glDeleteFramebuffers(outputFbo); outputFbo = -1; }

    // 删除纹理
    if (inputTexId > 0) { GL11.glDeleteTextures(inputTexId); inputTexId = -1; }
    if (outputTexId > 0) { GL11.glDeleteTextures(outputTexId); outputTexId = -1; }
    if (depthTexId > 0) { GL11.glDeleteTextures(depthTexId); depthTexId = -1; }
    if (motionVectorTexId > 0) { GL11.glDeleteTextures(motionVectorTexId); motionVectorTexId = -1; }
    if (reactivityTexId > 0) { GL11.glDeleteTextures(reactivityTexId); reactivityTexId = -1; }

    // 重置 Vulkan 句柄
    vkInputImage = 0;
    vkOutputImage = 0;
    vkDepthImage = 0;
    vkMotionImage = 0;
    vkRenderCompleteSem = 0;
    vkFSRCompleteSem = 0;
}
```

---

## 资源访问方法

```java
// OpenGL 纹理
public int getInputTexId() { return inputTexId; }
public int getOutputTexId() { return outputTexId; }
public int getDepthTexId() { return depthTexId; }
public int getMotionVectorTexId() { return motionVectorTexId; }
public int getReactivityTexId() { return reactivityTexId; }

// OpenGL FBO
public int getInputFbo() { return inputFbo; }
public int getOutputFbo() { return outputFbo; }

// Vulkan 句柄
public long getVkInputImage() { return vkInputImage; }
public long getVkOutputImage() { return vkOutputImage; }
public long getVkDepthImage() { return vkDepthImage; }
public long getVkMotionImage() { return vkMotionImage; }

// 信号量
public int getGlRenderCompleteSemId() { return glRenderCompleteSemId; }
public int getGlFSRCompleteSemId() { return glFSRCompleteSemId; }
public long getVkRenderCompleteSem() { return vkRenderCompleteSem; }
public long getVkFSRCompleteSem() { return vkFSRCompleteSem; }

public boolean isZeroCopyEnabled() { return zeroCopyEnabled; }
```

---

## 资源关系图

```
                    ResourceManager
                           |
        +------------------+------------------+
        |                                     |
   ZeroCopy                                  Fallback
        |                                     |
        v                                     v
  Vulkan Images                         OpenGL Textures
  +-----------+                        +-----------+
  |vkInputImg |                        |inputTexId |
  |vkOutputImg|                        |outputTexId|
  |vkDepthImg |                        |depthTexId |
  |vkMotionImg|                        |motionTexId|
  +-----------+                        +-----------+
        |                                     |
        v                                     v
   Semaphores                              FBO
  +-----------+                        +-----------+
  |vkSemRender|                        |inputFbo   |
  |vkSemFSR   |                        |outputFbo  |
  +-----------+                        +-----------+
```

---

## 使用示例

```java
ResourceManager manager = new ResourceManager(interop);

// 创建资源
boolean success = manager.createResources(
    1280, 720,    // 渲染分辨率
    1920, 1080,   // 显示分辨率
    true          // 启用零拷贝
);

if (!success) {
    // 处理错误
}

// 获取纹理进行渲染
int colorTex = manager.getInputTexId();
int depthTex = manager.getDepthTexId();
int motionTex = manager.getMotionVectorTexId();

// 获取 Vulkan 句柄
long vkColor = manager.getVkInputImage();
long vkDepth = manager.getVkDepthImage();

// 清理
manager.cleanup();
```

---

## 相关文档

- [FSR3 互操作](fsr3-glvk-interop.md)
- [零拷贝帧同步](zero-copy-frame-sync.md)
- [资源追踪](../10_Resource_Management/tracker.md)
