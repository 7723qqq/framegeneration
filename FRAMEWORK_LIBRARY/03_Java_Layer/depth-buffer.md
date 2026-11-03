# FSR3DepthBuffer 深度缓冲管理器

## 概述

`FSR3DepthBuffer` 负责管理 FSR3 的深度缓冲捕获、线性化处理和 GPU/CPU 双路径实现。

**源码位置**: `src/main/java/com/framegeneration/fsr3/FSR3DepthBuffer.java`

---

## 类结构

```java
package com.framegeneration.fsr3;

public class FSR3DepthBuffer {
    private static volatile FSR3DepthBuffer instance;
    private static final Object LOCK = new Object();

    private int depthTexture = 0;
    private int linearDepthTexture = 0;
    private int depthFBO = 0;

    private int width = 0;
    private int height = 0;

    private int linearizeProgram = 0;
    private int depthParamsUBO = 0;

    private volatile boolean initialized = false;
    private volatile boolean shadersLoaded = false;

    private boolean depthInverted = true;
    private boolean depthInfinite = false;
    private float nearPlane = 0.05f;
    private float farPlane = 600.0f;

    private final AtomicInteger frameId = new AtomicInteger(0);

    private float lastCaptureTime = 0.0f;
    private float lastLinearizeTime = 0.0f;
}
```

---

## 单例模式

```java
    public static FSR3DepthBuffer getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3DepthBuffer();
                }
            }
        }
        return instance;
    }
```

---

## 初始化

```java
    public boolean initialize(int renderWidth, int renderHeight) {
        if (initialized && width == renderWidth && height == renderHeight) {
            return true;
        }

        this.width = renderWidth;
        this.height = renderHeight;

        LOGGER.info("[INIT] Initializing depth buffer: {}x{}", width, height);

        createDepthTexture();
        createLinearDepthTexture();
        if (!createDepthFBO()) {
            cleanup();
            return false;
        }
        loadLinearizeShader();
        createDepthParamsUBO();

        initialized = true;
        return true;
    }
```

---

## 深度纹理创建

```java
    private void createDepthTexture() {
        if (depthTexture != 0) {
            GL11.glDeleteTextures(depthTexture);
        }

        depthTexture = GL11.glGenTextures();
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, depthTexture);

        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_NEAREST);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_NEAREST);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_S, GL12.GL_CLAMP_TO_EDGE);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_T, GL12.GL_CLAMP_TO_EDGE);

        GL11.glTexImage2D(
            GL11.GL_TEXTURE_2D, 0, GL30.GL_DEPTH_COMPONENT24,
            width, height, 0,
            GL11.GL_DEPTH_COMPONENT, GL11.GL_FLOAT, (ByteBuffer) null
        );
    }
```

---

## 线性深度纹理

```java
    private void createLinearDepthTexture() {
        if (linearDepthTexture != 0) {
            GL11.glDeleteTextures(linearDepthTexture);
        }

        linearDepthTexture = GL11.glGenTextures();
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, linearDepthTexture);

        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_S, GL12.GL_CLAMP_TO_EDGE);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_T, GL12.GL_CLAMP_TO_EDGE);

        GL11.glTexImage2D(
            GL11.GL_TEXTURE_2D, 0, GL30.GL_R32F,
            width, height, 0,
            GL11.GL_RED, GL11.GL_FLOAT, (ByteBuffer) null
        );
    }
```

---

## 深度 FBO 创建

```java
    private boolean createDepthFBO() {
        if (depthFBO != 0) {
            GL30.glDeleteFramebuffers(depthFBO);
        }

        depthFBO = GL30.glGenFramebuffers();
        if (depthFBO == 0) {
            return false;
        }

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, depthFBO);

        GL30.glFramebufferTexture2D(
            GL30.GL_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT,
            GL11.GL_TEXTURE_2D, depthTexture, 0
        );

        int status = GL30.glCheckFramebufferStatus(GL30.GL_FRAMEBUFFER);
        if (status != GL30.GL_FRAMEBUFFER_COMPLETE) {
            return false;
        }

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);
        return true;
    }
```

---

## Shader 加载

### 线性化 Compute Shader

```java
    private void loadLinearizeShader() {
        String computeSource = loadShaderFromResources();

        if (computeSource == null) {
            LOGGER.warn("CPU fallback mode (GPU compute not available)");
            shadersLoaded = false;
            return;
        }

        int computeShader = GL20.glCreateShader(GL43.GL_COMPUTE_SHADER);
        GL20.glShaderSource(computeShader, computeSource);
        GL20.glCompileShader(computeShader);

        if (GL20.glGetShaderi(computeShader, GL20.GL_COMPILE_STATUS) == GL11.GL_FALSE) {
            shadersLoaded = false;
            return;
        }

        linearizeProgram = GL20.glCreateProgram();
        GL20.glAttachShader(linearizeProgram, computeShader);
        GL20.glLinkProgram(linearizeProgram);

        if (GL20.glGetProgrami(linearizeProgram, GL20.GL_LINK_STATUS) == GL11.GL_FALSE) {
            shadersLoaded = false;
            return;
        }

        shadersLoaded = true;
    }
```

### Fallback Shader

```glsl
    #version 430 core
    layout(local_size_x = 8, local_size_y = 8) in;
    layout(r32f, binding = 0) writeonly uniform image2D u_linearDepth;
    uniform sampler2D u_depthTexture;
    uniform vec2 u_resolution;
    uniform float u_nearPlane;
    uniform float u_farPlane;
    uniform bool u_depthInverted;
    uniform bool u_depthInfinite;

    float linearizeDepth(float depth) {
        if (depth < 0.0001 || depth > 0.9999) {
            return u_depthInfinite ? 1e10 : u_farPlane;
        }

        if (u_depthInverted) {
            if (u_depthInfinite) {
                return u_nearPlane / (depth + 0.0001);
            } else {
                return (u_nearPlane * u_farPlane) / (u_farPlane - depth * (u_farPlane - u_nearPlane));
            }
        } else {
            if (u_depthInfinite) {
                return u_nearPlane / (1.0 - depth + 0.0001);
            } else {
                return (u_nearPlane * u_farPlane) / (u_farPlane - depth * (u_farPlane - u_nearPlane));
            }
        }
    }

    void main() {
        ivec2 pixelCoord = ivec2(gl_GlobalInvocationID.xy);
        vec2 uv = (vec2(pixelCoord) + 0.5) / u_resolution;
        float depth = texture(u_depthTexture, uv).r;
        float linear = linearizeDepth(depth);
        imageStore(u_linearDepth, pixelCoord, vec4(linear, 0.0, 0.0, 1.0));
    }
```

---

## 深度捕获

```java
    public void captureDepth() {
        if (!initialized) return;

        long startTime = System.nanoTime();

        int[] currentFBO = new int[1];
        GL11.glGetIntegerv(GL30.GL_FRAMEBUFFER_BINDING, currentFBO);

        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, currentFBO[0]);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, depthFBO);

        GL30.glBlitFramebuffer(
            0, 0, width, height,
            0, 0, width, height,
            GL11.GL_DEPTH_BUFFER_BIT, GL11.GL_NEAREST
        );

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, currentFBO[0]);

        lastCaptureTime = (System.nanoTime() - startTime) / 1_000_000.0f;
        frameId.incrementAndGet();
    }
```

---

## 深度线性化

### 主方法

```java
    public void linearizeDepth() {
        if (!initialized || depthTexture == 0) return;

        long startTime = System.nanoTime();

        if (shadersLoaded && linearizeProgram != 0) {
            linearizeDepthGPU();
        } else {
            linearizeDepthCPU();
        }

        lastLinearizeTime = (System.nanoTime() - startTime) / 1_000_000.0f;
    }
```

### GPU 路径

```java
    private void linearizeDepthGPU() {
        GL20.glUseProgram(linearizeProgram);
        updateDepthParamsUBO();

        GL13.glActiveTexture(GL13.GL_TEXTURE0);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, depthTexture);
        GL32.glUniform1i(GL20.glGetUniformLocation(linearizeProgram, "u_depthTexture"), 0);

        GL42.glBindImageTexture(0, linearDepthTexture, 0, false, 0, GL15.GL_WRITE_ONLY, GL30.GL_R32F);

        int workGroupsX = (width + 7) / 8;
        int workGroupsY = (height + 7) / 8;

        GL43.glDispatchCompute(workGroupsX, workGroupsY, 1);
        GL42.glMemoryBarrier(GL42.GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);

        GL20.glUseProgram(0);
    }
```

### CPU 路径

```java
    private void linearizeDepthCPU() {
        FloatBuffer depthData = BufferUtils.createFloatBuffer(width * height);
        FloatBuffer linearData = BufferUtils.createFloatBuffer(width * height);

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, depthTexture);
        GL11.glGetTexImage(GL11.GL_TEXTURE_2D, 0, GL11.GL_DEPTH_COMPONENT, GL11.GL_FLOAT, depthData);

        depthData.rewind();

        for (int i = 0; i < width * height; i++) {
            float depth = depthData.get();
            float linear = linearizeDepthValue(depth);
            linearData.put(linear);
        }

        linearData.flip();

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, linearDepthTexture);
        GL11.glTexSubImage2D(GL11.GL_TEXTURE_2D, 0, 0, 0, width, height,
            GL11.GL_RED, GL11.GL_FLOAT, linearData);
    }

    private float linearizeDepthValue(float depth) {
        if (depth < 0.0001f || depth > 0.9999f) {
            return depthInfinite ? 1e10f : farPlane;
        }

        if (depthInverted) {
            if (depthInfinite) {
                return nearPlane / (depth + 0.0001f);
            } else {
                return (nearPlane * farPlane) / (farPlane - depth * (farPlane - nearPlane));
            }
        } else {
            if (depthInfinite) {
                return nearPlane / (1.0f - depth + 0.0001f);
            } else {
                return (nearPlane * farPlane) / (farPlane - depth * (farPlane - nearPlane));
            }
        }
    }
```

---

## 自动深度配置检测

```java
    public void autoDetectDepthConfiguration() {
        if (autoDetected) return;

        try {
            Minecraft mc = MinecraftHelper.getMinecraft();
            if (mc != null && mc.gameRenderer != null) {
                float[] projectionMatrix = getProjectionMatrixFromGameRenderer(mc.gameRenderer);
                if (projectionMatrix != null) {
                    analyzeDepthConfigFromProjectionMatrix(projectionMatrix);
                } else {
                    useDefaultDepthConfig();
                }
                autoDetected = true;
            }
        } catch (Exception e) {
            useDefaultDepthConfig();
        }
    }

    private void analyzeDepthConfigFromProjectionMatrix(float[] matrix) {
        float m10 = matrix[10];
        depthInverted = (m10 > 0.0f);

        float m14 = matrix[14];
        depthInfinite = (Math.abs(m14 + 1.0f) < 0.01f) || (Math.abs(m14 + nearPlane) < 0.001f);

        if (depthInverted) {
            if (depthInfinite) {
                nearPlane = Math.abs(m14);
                farPlane = Float.POSITIVE_INFINITY;
            }
        }
    }
```

---

## Minecraft 深度纹理捕获

```java
    public void captureDepthTextureFromMinecraft() {
        if (!initialized) return;

        try {
            Minecraft mc = MinecraftHelper.getMinecraft();
            RenderTarget mainTarget = getMainRenderTarget(mc);
            if (mc == null || mainTarget == null) return;

            int mainDepthTexture = RenderTargetHelper.getDepthTextureId(mainTarget);

            int savedReadFBO = GL11.glGetInteger(GL30.GL_READ_FRAMEBUFFER_BINDING);
            int savedDrawFBO = GL11.glGetInteger(GL30.GL_DRAW_FRAMEBUFFER_BINDING);

            int readFBO = GL30.glGenFramebuffers();
            int drawFBO = GL30.glGenFramebuffers();

            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, readFBO);
            GL30.glFramebufferTexture2D(GL30.GL_READ_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT,
                GL11.GL_TEXTURE_2D, mainDepthTexture, 0);

            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, drawFBO);
            GL30.glFramebufferTexture2D(GL30.GL_DRAW_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT,
                GL11.GL_TEXTURE_2D, depthTexture, 0);

            GL30.glBlitFramebuffer(
                0, 0, width, height,
                0, 0, width, height,
                GL11.GL_DEPTH_BUFFER_BIT, GL11.GL_NEAREST
            );

            GL30.glDeleteFramebuffers(readFBO);
            GL30.glDeleteFramebuffers(drawFBO);
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, savedReadFBO);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, savedDrawFBO);

            frameId.incrementAndGet();
        } catch (Exception e) {
            LOGGER.error("Failed", e);
        }
    }
```

---

## 参数 UBO 更新

```java
    private void updateDepthParamsUBO() {
        FloatBuffer buffer = BufferUtils.createFloatBuffer(8);

        buffer.put(nearPlane);
        buffer.put(farPlane);
        buffer.put(0.0f);
        buffer.put(0.0f);
        buffer.put((float) width);
        buffer.put((float) height);
        buffer.put(depthInverted ? 1.0f : 0.0f);
        buffer.put(depthInfinite ? 1.0f : 0.0f);

        buffer.flip();

        GL15.glBindBuffer(GL31.GL_UNIFORM_BUFFER, depthParamsUBO);
        GL15.glBufferSubData(GL31.GL_UNIFORM_BUFFER, 0, buffer);
        GL15.glBindBuffer(GL31.GL_UNIFORM_BUFFER, 0);
    }
```

---

## 配置设置

```java
    public void setDepthConfiguration(boolean inverted, boolean infinite, float near, float far) {
        this.depthInverted = inverted;
        this.depthInfinite = infinite;
        this.nearPlane = near;
        this.farPlane = far;
        this.autoDetected = true;
    }
```

---

## 清理

```java
    public void cleanup() {
        if (depthTexture != 0) {
            GL11.glDeleteTextures(depthTexture);
            depthTexture = 0;
        }
        if (linearDepthTexture != 0) {
            GL11.glDeleteTextures(linearDepthTexture);
            linearDepthTexture = 0;
        }
        if (depthFBO != 0) {
            GL30.glDeleteFramebuffers(depthFBO);
            depthFBO = 0;
        }
        if (linearizeProgram != 0) {
            GL20.glDeleteProgram(linearizeProgram);
            linearizeProgram = 0;
        }
        if (depthParamsUBO != 0) {
            GL15.glDeleteBuffers(depthParamsUBO);
            depthParamsUBO = 0;
        }
        initialized = false;
        shadersLoaded = false;
        autoDetected = false;
    }
```

---

## 使用示例

```java
// 获取实例
FSR3DepthBuffer depthBuffer = FSR3DepthBuffer.getInstance();

// 初始化
depthBuffer.initialize(renderWidth, renderHeight);

// 自动检测深度配置
depthBuffer.autoDetectDepthConfiguration();

// 或手动设置
depthBuffer.setDepthConfiguration(true, false, 0.05f, 600.0f);

// 捕获深度
depthBuffer.captureDepth();

// 线性化深度
depthBuffer.linearizeDepth();

// 从 Minecraft 捕获深度纹理
depthBuffer.captureDepthTextureFromMinecraft();

// 获取纹理
int depthTex = depthBuffer.getDepthTexture();
int linearDepthTex = depthBuffer.getLinearDepthTexture();

// 清理
depthBuffer.cleanup();
```

---

## 相关文档

- [FSR3MotionVectorManager](motion-vector-manager.md) - 运动矢量管理
- [FSR3ReactiveMask](reactive-mask.md) - 反应性掩码
- [GL-VK 互操作核心](09_GL_VK_Interop/core.md) - 互操作详解
