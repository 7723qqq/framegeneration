# FSR3ReactiveMask 反应性掩码管理器

## 概述

`FSR3ReactiveMask` 负责生成和管理 FSR3 的反应性掩码，用于标识需要重新生成的像素区域。

**源码位置**: `src/main/java/com/framegeneration/fsr3/FSR3ReactiveMask.java`

---

## 类结构

```java
package com.framegeneration.fsr3;

public class FSR3ReactiveMask {
    private static volatile FSR3ReactiveMask instance;
    private static final Object LOCK = new Object();

    private int reactiveMaskTexture = 0;
    private int previousDepthTexture = 0;

    private int width = 0;
    private int height = 0;

    private int computeProgram = 0;
    private int paramsUBO = 0;

    private volatile boolean initialized = false;
    private volatile boolean shadersLoaded = false;

    private float currentReactivity = 0.0f;

    private float transparencySensitivity = 0.8f;
    private float motionSensitivity = 0.5f;
    private float depthSensitivity = 100.0f;
    private float particleThreshold = 0.6f;

    private boolean depthInverted = true;

    private final AtomicInteger frameId = new AtomicInteger(0);
    private float lastGenerationTime = 0.0f;
}
```

---

## 单例模式

```java
    public static FSR3ReactiveMask getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3ReactiveMask();
                }
            }
        }
        return instance;
    }
```

---

## 初始化

```java
    public void initialize(int renderWidth, int renderHeight) {
        if (initialized && width == renderWidth && height == renderHeight) {
            return;
        }

        this.width = renderWidth;
        this.height = renderHeight;

        LOGGER.info("Initializing: {}x{}", width, height);

        createReactiveMaskTexture();
        createPreviousDepthTexture();
        loadComputeShader();
        createParamsUBO();

        initialized = true;
        LOGGER.info("Initialized");
    }
```

---

## 纹理创建

### 反应性掩码纹理

```java
    private void createReactiveMaskTexture() {
        if (reactiveMaskTexture != 0) {
            GL11.glDeleteTextures(reactiveMaskTexture);
        }

        reactiveMaskTexture = GL11.glGenTextures();
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, reactiveMaskTexture);

        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_S, GL12.GL_CLAMP_TO_EDGE);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_T, GL12.GL_CLAMP_TO_EDGE);

        GL11.glTexImage2D(
            GL11.GL_TEXTURE_2D, 0, GL30.GL_R8,
            width, height, 0,
            GL11.GL_RED, GL11.GL_UNSIGNED_BYTE, (ByteBuffer) null
        );
    }
```

### 上一帧深度纹理

```java
    private void createPreviousDepthTexture() {
        if (previousDepthTexture != 0) {
            GL11.glDeleteTextures(previousDepthTexture);
        }

        previousDepthTexture = GL11.glGenTextures();
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, previousDepthTexture);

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

## Compute Shader

### 加载

```java
    private void loadComputeShader() {
        String computeSource = loadShaderFromResources();

        if (computeSource == null) {
            LOGGER.warn("CPU fallback mode");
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

        computeProgram = GL20.glCreateProgram();
        GL20.glAttachShader(computeProgram, computeShader);
        GL20.glLinkProgram(computeProgram);

        if (GL20.glGetProgrami(computeProgram, GL20.GL_LINK_STATUS) == GL11.GL_FALSE) {
            shadersLoaded = false;
            return;
        }

        shadersLoaded = true;
    }
```

### Fallback Shader 源码

```glsl
    #version 430 core
    layout(local_size_x = 8, local_size_y = 8) in;
    layout(r8, binding = 0) writeonly uniform image2D u_reactiveMask;
    uniform sampler2D u_colorTexture;
    uniform sampler2D u_depthTexture;
    uniform sampler2D u_previousDepthTexture;
    uniform sampler2D u_motionVectorTexture;
    uniform vec2 u_resolution;
    uniform float u_transparencySensitivity;
    uniform float u_motionSensitivity;
    uniform float u_depthSensitivity;
    uniform float u_particleThreshold;
    uniform int u_frameId;
    uniform bool u_depthInverted;

    void main() {
        ivec2 pixelCoord = ivec2(gl_GlobalInvocationID.xy);
        if (pixelCoord.x >= int(u_resolution.x) || pixelCoord.y >= int(u_resolution.y)) return;

        vec2 uv = (vec2(pixelCoord) + 0.5) / u_resolution;

        vec4 color = texture(u_colorTexture, uv);
        float depth = texture(u_depthTexture, uv).r;
        float prevDepth = texture(u_previousDepthTexture, uv).r;
        vec2 motion = texture(u_motionVectorTexture, uv).xy;

        float mask = 0.0;

        // 半透明检测
        float alpha = color.a;
        if (alpha > 0.01 && alpha < 0.99) {
            mask = (1.0 - abs(alpha - 0.5) * 2.0) * u_transparencySensitivity;
        }

        // 深度变化检测
        float depthDiff = abs(depth - prevDepth);
        if (depthDiff > 0.001) {
            mask = max(mask, depthDiff * u_depthSensitivity);
        }

        // 运动检测
        float motionMag = length(motion);
        if (motionMag > 1.0) {
            mask = max(mask, min(motionMag / 100.0, 1.0) * u_motionSensitivity);
        }

        // 粒子检测
        float luminance = dot(color.rgb, vec3(0.299, 0.587, 0.114));
        if (alpha > 0.1 && alpha < 0.9 && luminance > u_particleThreshold) {
            mask = max(mask, (1.0 - abs(alpha - 0.5) * 2.0) * luminance);
        }

        mask = clamp(mask, 0.0, 1.0);
        imageStore(u_reactiveMask, pixelCoord, vec4(mask, 0.0, 0.0, 1.0));
    }
```

---

## 掩码生成

### 主方法

```java
    public void generateFromDepthAndColor(int colorTexture, int depthTexture,
                                           int motionVectorTexture) {
        if (!initialized || colorTexture == 0 || depthTexture == 0) {
            return;
        }

        long startTime = System.nanoTime();

        if (shadersLoaded && computeProgram != 0) {
            generateReactiveMaskGPU(colorTexture, depthTexture, motionVectorTexture);
        } else {
            generateReactiveMaskCPU(colorTexture, depthTexture);
        }

        copyDepthToPrevious(depthTexture);

        frameId.incrementAndGet();
        lastGenerationTime = (System.nanoTime() - startTime) / 1_000_000.0f;
    }
```

### GPU 路径

```java
    private void generateReactiveMaskGPU(int colorTexture, int depthTexture,
                                          int motionVectorTexture) {
        GL20.glUseProgram(computeProgram);
        updateParamsUBO();

        GL13.glActiveTexture(GL13.GL_TEXTURE0);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, colorTexture);
        GL32.glUniform1i(GL20.glGetUniformLocation(computeProgram, "u_colorTexture"), 0);

        GL13.glActiveTexture(GL13.GL_TEXTURE1);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, depthTexture);
        GL32.glUniform1i(GL20.glGetUniformLocation(computeProgram, "u_depthTexture"), 1);

        GL13.glActiveTexture(GL13.GL_TEXTURE2);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, previousDepthTexture);
        GL32.glUniform1i(GL20.glGetUniformLocation(computeProgram, "u_previousDepthTexture"), 2);

        GL13.glActiveTexture(GL13.GL_TEXTURE3);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, motionVectorTexture);
        GL32.glUniform1i(GL20.glGetUniformLocation(computeProgram, "u_motionVectorTexture"), 3);

        GL42.glBindImageTexture(0, reactiveMaskTexture, 0, false, 0,
            GL15.GL_WRITE_ONLY, GL30.GL_R8);

        int workGroupsX = (width + 7) / 8;
        int workGroupsY = (height + 7) / 8;

        GL43.glDispatchCompute(workGroupsX, workGroupsY, 1);
        GL42.glMemoryBarrier(GL42.GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);

        GL20.glUseProgram(0);
    }
```

### CPU 路径

```java
    private void generateReactiveMaskCPU(int colorTexture, int depthTexture) {
        FloatBuffer colorData = BufferUtils.createFloatBuffer(width * height * 4);
        FloatBuffer depthData = BufferUtils.createFloatBuffer(width * height);
        ByteBuffer maskData = BufferUtils.createByteBuffer(width * height);

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, colorTexture);
        GL11.glGetTexImage(GL11.GL_TEXTURE_2D, 0, GL11.GL_RGBA, GL11.GL_FLOAT, colorData);

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, depthTexture);
        GL11.glGetTexImage(GL11.GL_TEXTURE_2D, 0, GL11.GL_DEPTH_COMPONENT, GL11.GL_FLOAT, depthData);

        colorData.rewind();
        depthData.rewind();

        for (int i = 0; i < width * height; i++) {
            float alpha = colorData.get(i * 4 + 3);
            float depth = depthData.get();

            float mask = 0.0f;

            if (alpha > 0.01f && alpha < 0.99f) {
                mask = (1.0f - Math.abs(alpha - 0.5f) * 2.0f) * transparencySensitivity;
            }

            if (depth > 0.0001f && depth < 0.9999f) {
                float luminance = (colorData.get(i * 4) + colorData.get(i * 4 + 1) +
                                  colorData.get(i * 4 + 2)) / 3.0f;
                if (alpha > 0.1f && alpha < 0.9f && luminance > particleThreshold) {
                    mask = Math.max(mask, (1.0f - Math.abs(alpha - 0.5f) * 2.0f) * luminance);
                }
            }

            maskData.put((byte) (Math.min(mask, 1.0f) * 255));
        }

        maskData.flip();

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, reactiveMaskTexture);
        GL11.glTexSubImage2D(GL11.GL_TEXTURE_2D, 0, 0, 0, width, height,
            GL11.GL_RED, GL11.GL_UNSIGNED_BYTE, maskData);
    }
```

---

## 参数 UBO 更新

```java
    private void updateParamsUBO() {
        FloatBuffer buffer = BufferUtils.createFloatBuffer(16);

        buffer.put((float) width);
        buffer.put((float) height);
        buffer.put((float) width);
        buffer.put((float) height);
        buffer.put(transparencySensitivity);
        buffer.put(motionSensitivity);
        buffer.put(depthSensitivity);
        buffer.put(particleThreshold);
        buffer.put((float) frameId.get());
        buffer.put(depthInverted ? 1.0f : 0.0f);
        buffer.put(0.0f);
        buffer.put(0.0f);

        buffer.flip();

        GL15.glBindBuffer(GL31.GL_UNIFORM_BUFFER, paramsUBO);
        GL15.glBufferSubData(GL31.GL_UNIFORM_BUFFER, 0, buffer);
        GL15.glBindBuffer(GL31.GL_UNIFORM_BUFFER, 0);
    }
```

---

## 深度复制

```java
    private void copyDepthToPrevious(int depthTexture) {
        int savedReadFBO = GL11.glGetInteger(GL30.GL_READ_FRAMEBUFFER_BINDING);
        int savedDrawFBO = GL11.glGetInteger(GL30.GL_DRAW_FRAMEBUFFER_BINDING);

        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, depthCopyReadFBO);
        GL30.glFramebufferTexture2D(GL30.GL_READ_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT,
            GL11.GL_TEXTURE_2D, depthTexture, 0);

        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, depthCopyDrawFBO);
        GL30.glFramebufferTexture2D(GL30.GL_DRAW_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT,
            GL11.GL_TEXTURE_2D, previousDepthTexture, 0);

        GL30.glBlitFramebuffer(
            0, 0, width, height,
            0, 0, width, height,
            GL11.GL_DEPTH_BUFFER_BIT, GL11.GL_NEAREST
        );

        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, savedReadFBO);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, savedDrawFBO);
    }
```

---

## 手动标记

```java
    public void markTransparency(int x, int y, int w, int h, float value) {
        if (!initialized) return;

        ByteBuffer maskData = BufferUtils.createByteBuffer(w * h);
        byte maskValue = (byte) (Math.min(value, 1.0f) * 255);
        for (int i = 0; i < w * h; i++) {
            maskData.put(maskValue);
        }
        maskData.flip();

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, reactiveMaskTexture);
        GL11.glTexSubImage2D(GL11.GL_TEXTURE_2D, 0, x, y, w, h,
            GL11.GL_RED, GL11.GL_UNSIGNED_BYTE, maskData);
    }

    public void markParticles(int x, int y, int w, int h) {
        markTransparency(x, y, w, h, 0.9f);
    }
```

---

## 参数设置

```java
    public void setParameters(float transparencySens, float motionSens,
                              float depthSens, float particleThresh) {
        this.transparencySensitivity = transparencySens;
        this.motionSensitivity = motionSens;
        this.depthSensitivity = depthSens;
        this.particleThreshold = particleThresh;
    }

    public void setReactivity(float value) {
        value = Math.max(0.0f, Math.min(1.0f, value));
        this.currentReactivity = value;

        if (paramsUBO != 0) {
            java.nio.ByteBuffer buffer = java.nio.ByteBuffer.allocateDirect(4);
            buffer.order(java.nio.ByteOrder.nativeOrder());
            buffer.putFloat(value);
            buffer.flip();

            GL31.glBindBuffer(GL31.GL_UNIFORM_BUFFER, paramsUBO);
            GL31.glBufferSubData(GL31.GL_UNIFORM_BUFFER, 40, buffer);
            GL31.glBindBuffer(GL31.GL_UNIFORM_BUFFER, 0);
        }
    }

    public void setDepthConfiguration(boolean inverted) {
        this.depthInverted = inverted;
    }
```

---

## 清理

```java
    public void cleanup() {
        if (reactiveMaskTexture != 0) {
            GL11.glDeleteTextures(reactiveMaskTexture);
            reactiveMaskTexture = 0;
        }
        if (previousDepthTexture != 0) {
            GL11.glDeleteTextures(previousDepthTexture);
            previousDepthTexture = 0;
        }
        if (computeProgram != 0) {
            GL20.glDeleteProgram(computeProgram);
            computeProgram = 0;
        }
        if (paramsUBO != 0) {
            GL15.glDeleteBuffers(paramsUBO);
            paramsUBO = 0;
        }
        if (depthCopyReadFBO != 0) {
            GL30.glDeleteFramebuffers(depthCopyReadFBO);
            depthCopyReadFBO = 0;
        }
        if (depthCopyDrawFBO != 0) {
            GL30.glDeleteFramebuffers(depthCopyDrawFBO);
            depthCopyDrawFBO = 0;
        }
        initialized = false;
        shadersLoaded = false;
        frameId.set(0);
    }
```

---

## 使用示例

```java
// 获取实例
FSR3ReactiveMask reactiveMask = FSR3ReactiveMask.getInstance();

// 初始化
reactiveMask.initialize(renderWidth, renderHeight);

// 设置参数
reactiveMask.setParameters(
    0.8f,  // transparencySensitivity
    0.5f,  // motionSensitivity
    100.0f, // depthSensitivity
    0.6f   // particleThreshold
);

// 设置反应性值
reactiveMask.setReactivity(0.5f);

// 设置深度配置
reactiveMask.setDepthConfiguration(true);

// 生成掩码
reactiveMask.generateFromDepthAndColor(
    colorTexture, depthTexture, motionVectorTexture
);

// 获取掩码纹理
int maskTexture = reactiveMask.getReactiveMaskTexture();

// 手动标记透明区域
reactiveMask.markTransparency(x, y, w, h, 0.8f);

// 手动标记粒子
reactiveMask.markParticles(x, y, w, h);

// 清理
reactiveMask.cleanup();
```

---

## 相关文档

- [FSR3DepthBuffer](depth-buffer.md) - 深度缓冲管理
- [FSR3MotionVectorManager](motion-vector-manager.md) - 运动矢量管理
- [帧生成概述](08_FSR_Versions/fsr3-framegen.md) - FSR3 算法
