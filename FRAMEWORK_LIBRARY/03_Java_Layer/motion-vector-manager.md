# FSR3MotionVectorManager 运动矢量管理器

## 概述

`FSR3MotionVectorManager` 负责管理 FSR3 的运动矢量计算、纹理创建和帧间矩阵追踪。

**源码位置**: `src/main/java/com/framegeneration/fsr3/FSR3MotionVectorManager.java`

---

## 类结构

```java
package com.framegeneration.fsr3;

public class FSR3MotionVectorManager {
    private static volatile FSR3MotionVectorManager instance;
    private static final Object LOCK = new Object();

    private int motionVectorTextureId = -1;
    private int motionVectorFramebufferId = -1;
    private int motionVectorWidth = 0;
    private int motionVectorHeight = 0;

    private Matrix4f currentViewMatrix = new Matrix4f();
    private Matrix4f currentProjectionMatrix = new Matrix4f();
    private Matrix4f previousViewMatrix = new Matrix4f();
    private Matrix4f previousProjectionMatrix = new Matrix4f();

    private float[] currentJitter = new float[2];
    private float[] previousJitter = new float[2];

    private int computeShaderProgram = -1;
    private boolean computeShaderSupported = false;
    private int depthTextureId = 0;

    private boolean depthInverted = true;
    private boolean depthInfinite = false;
    private float nearPlane = 0.05f;
    private float farPlane = 600.0f;
}
```

---

## 单例模式

```java
    public static FSR3MotionVectorManager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3MotionVectorManager();
                }
            }
        }
        return instance;
    }
```

---

## 初始化

### 基本初始化

```java
    public void initialize() {
        FSR3Logger.info("Initializing motion vectors...");

        Minecraft minecraft = MinecraftHelper.getMinecraft();
        motionVectorWidth = MinecraftHelper.getWindowWidth();
        motionVectorHeight = MinecraftHelper.getWindowHeight();

        createMotionVectorTexture();
        createMotionVectorFramebuffer();
        initializeMatrices();
        checkComputeShaderSupport();
    }
```

---

## 运动矢量纹理

### 纹理创建

```java
    private void createMotionVectorTexture() {
        if (motionVectorTextureId >= 0) {
            GL32C.glDeleteTextures(new int[]{motionVectorTextureId});
        }

        int[] textures = new int[1];
        GL32C.glGenTextures(textures);
        motionVectorTextureId = textures[0];

        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, motionVectorTextureId);

        GL32C.glTexParameteri(GL32C.GL_TEXTURE_2D, GL32C.GL_TEXTURE_MIN_FILTER, GL32C.GL_LINEAR);
        GL32C.glTexParameteri(GL32C.GL_TEXTURE_2D, GL32C.GL_TEXTURE_MAG_FILTER, GL32C.GL_LINEAR);
        GL32C.glTexParameteri(GL32C.GL_TEXTURE_2D, GL32C.GL_TEXTURE_WRAP_S, GL32C.GL_CLAMP_TO_EDGE);
        GL32C.glTexParameteri(GL32C.GL_TEXTURE_2D, GL32C.GL_TEXTURE_WRAP_T, GL32C.GL_CLAMP_TO_EDGE);

        GL32C.glTexImage2D(
            GL32C.GL_TEXTURE_2D,
            0,
            GL30.GL_RG16F,
            motionVectorWidth,
            motionVectorHeight,
            0,
            GL32C.GL_RG,
            GL32C.GL_HALF_FLOAT,
            (ByteBuffer) null
        );
    }
```

---

## 帧缓冲创建

```java
    private void createMotionVectorFramebuffer() {
        int[] framebuffers = new int[1];
        GL32C.glGenFramebuffers(framebuffers);
        motionVectorFramebufferId = framebuffers[0];

        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, motionVectorFramebufferId);

        GL32C.glFramebufferTexture2D(
            GL32C.GL_FRAMEBUFFER,
            GL32C.GL_COLOR_ATTACHMENT0,
            GL32C.GL_TEXTURE_2D,
            motionVectorTextureId,
            0
        );

        int status = GL32C.glCheckFramebufferStatus(GL32C.GL_FRAMEBUFFER);
        if (status != GL32C.GL_FRAMEBUFFER_COMPLETE) {
            FSR3Logger.error("Framebuffer incomplete: status={}", status);
        }
    }
```

---

## Compute Shader

### 支持检测

```java
    private void checkComputeShaderSupport() {
        String version = GL11.glGetString(GL11.GL_VERSION);
        if (version != null && version.contains("4.3")) {
            computeShaderSupported = true;
        }

        String extensions = GL11.glGetString(GL11.GL_EXTENSIONS);
        if (extensions != null && extensions.contains("GL_ARB_compute_shader")) {
            computeShaderSupported = true;
        }

        if (computeShaderSupported) {
            compileComputeShader();
        }
    }
```

### Shader 源码

```glsl
    #version 430 core
    layout(local_size_x = 16, local_size_y = 16) in;

    layout(rgba16f, binding = 0) uniform image2D u_MotionVectorImage;
    uniform sampler2D u_DepthTexture;

    uniform mat4 u_CurrentViewMatrix;
    uniform mat4 u_CurrentProjectionMatrix;
    uniform mat4 u_PreviousViewMatrix;
    uniform mat4 u_PreviousProjectionMatrix;
    uniform vec2 u_JitterOffset;
    uniform vec2 u_Resolution;
    uniform int u_depthInverted;
    uniform int u_depthInfinite;
    uniform float u_nearPlane;
    uniform float u_farPlane;

    vec4 clipToWorld(mat4 invProj, mat4 invView, vec3 clipPos) {
        vec4 viewPos = invProj * vec4(clipPos, 1.0);
        viewPos /= viewPos.w;
        return invView * viewPos;
    }

    void main() {
        ivec2 pixelCoord = ivec2(gl_GlobalInvocationID.xy);
        vec2 uv = (vec2(pixelCoord) + 0.5) / imageSize(u_MotionVectorImage);
        float depth = texture(u_DepthTexture, uv).r;
        if (u_depthInverted == 1) depth = 1.0 - depth;

        if (depth >= 1.0) {
            imageStore(u_MotionVectorImage, pixelCoord, vec4(0.0, 0.0, 0.0, 1.0));
            return;
        }

        vec4 currentClip = vec4(uv * 2.0 - 1.0, depth, 1.0);
        mat4 invCurrentProj = inverse(u_CurrentProjectionMatrix);
        mat4 invCurrentView = inverse(u_CurrentViewMatrix);
        vec4 currentWorld = clipToWorld(invCurrentProj, invCurrentView, currentClip.xyz);

        mat4 invPrevProj = inverse(u_PreviousProjectionMatrix);
        mat4 invPrevView = inverse(u_PreviousViewMatrix);
        vec4 prevClip = u_PreviousProjectionMatrix * u_PreviousViewMatrix * currentWorld;
        prevClip /= prevClip.w;

        vec2 prevUV = prevClip.xy * 0.5 + 0.5;
        vec2 motionVector = uv - prevUV + u_JitterOffset;

        imageStore(u_MotionVectorImage, pixelCoord, vec4(motionVector, 0.0, 1.0));
    }
```

---

## 矩阵更新

```java
    private final Object matrixLock = new Object();

    public void updateMatrices(Matrix4f viewMatrix, Matrix4f projectionMatrix,
                               float jitterX, float jitterY) {
        synchronized (matrixLock) {
            previousViewMatrix.set(currentViewMatrix);
            previousProjectionMatrix.set(currentProjectionMatrix);
            previousJitter[0] = currentJitter[0];
            previousJitter[1] = currentJitter[1];

            currentViewMatrix.set(viewMatrix);
            currentProjectionMatrix.set(projectionMatrix);
            currentJitter[0] = jitterX;
            currentJitter[1] = jitterY;

            frameCounter++;
        }
    }
```

---

## 帧控制

### 开始帧

```java
    public void beginFrame() {
        synchronized (matrixLock) {
            if (!motionVectorTextureCreated) {
                createMotionVectorTexture();
                createMotionVectorFramebuffer();
            }
        }

        if (motionVectorFramebufferId >= 0) {
            GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, motionVectorFramebufferId);
            GL32C.glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
            GL32C.glClear(GL32C.GL_COLOR_BUFFER_BIT);
            GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, 0);
        }
    }
```

### 结束帧

```java
    public void endFrame() {
        if (debugVisualization && frameCounter % 60 == 0) {
            validateMotionVectors();
        }
    }
```

---

## 运动矢量计算

### 屏幕空间运动矢量

```java
    public float[] calculateScreenSpaceMotionVector(float worldX, float worldY, float worldZ) {
        if (!matricesInitialized) {
            return new float[]{0.0f, 0.0f};
        }

        float[] currentScreenPos = worldToScreen(worldX, worldY, worldZ,
            currentViewMatrix, currentProjectionMatrix, currentJitter);
        float[] previousScreenPos = worldToScreen(worldX, worldY, worldZ,
            previousViewMatrix, previousProjectionMatrix, previousJitter);

        float motionX = currentScreenPos[0] - previousScreenPos[0];
        float motionY = currentScreenPos[1] - previousScreenPos[1];

        return new float[]{motionX, motionY};
    }

    private float[] worldToScreen(float worldX, float worldY, float worldZ,
                                   Matrix4f viewMatrix, Matrix4f projectionMatrix, float[] jitter) {
        org.joml.Vector4f worldPos = new org.joml.Vector4f(worldX, worldY, worldZ, 1.0f);
        org.joml.Vector4f viewPos = viewMatrix.transform(worldPos);
        org.joml.Vector4f clipPos = projectionMatrix.transform(viewPos);

        float screenX = (clipPos.x * 0.5f + 0.5f) * motionVectorWidth + jitter[0];
        float screenY = (clipPos.y * 0.5f + 0.5f) * motionVectorHeight + jitter[1];

        return new float[]{screenX, screenY};
    }
```

---

## Half Float 转换

```java
    private float halfToFloat(short half) {
        int mantissa = half & 0x03ff;
        int exponent = (half >> 10) & 0x1f;
        int sign = (half >> 15) & 0x1;

        if (exponent == 0) {
            if (mantissa == 0) {
                return sign == 0 ? 0.0f : -0.0f;
            } else {
                return (float) ((sign == 0 ? 1 : -1) * Math.pow(2, -14) * (mantissa / 1024.0));
            }
        } else if (exponent == 31) {
            return mantissa == 0 ?
                (sign == 0 ? Float.POSITIVE_INFINITY : Float.NEGATIVE_INFINITY) : Float.NaN;
        } else {
            return (float) ((sign == 0 ? 1 : -1) * Math.pow(2, exponent - 15) * (1 + mantissa / 1024.0));
        }
    }
```

---

## 可视化生成

```java
    public ByteBuffer generateMotionVectorVisualization() {
        if (motionVectorTextureId < 0 || motionVectorWidth <= 0 || motionVectorHeight <= 0) {
            return null;
        }

        ByteBuffer motionData = readMotionVectorData();
        ByteBuffer visualizationData = BufferUtils.createByteBuffer(totalPixels * 4);

        for (int i = 0; i < totalPixels; i++) {
            short r = motionData.getShort(i * 4);
            short g = motionData.getShort(i * 4 + 2);

            float motionX = halfToFloat(r);
            float motionY = halfToFloat(g);

            float magnitude = (float) Math.sqrt(motionX * motionX + motionY * motionY);
            float angle = (float) Math.atan2(motionY, motionX);

            float red = (float) (0.5 + 0.5 * Math.cos(angle));
            float green = (float) (0.5 + 0.5 * Math.sin(angle));
            float blue = Math.min(1.0f, magnitude / 10.0f);

            // 编码为 RGBA
        }

        return visualizationData;
    }
```

---

## 深度配置

```java
    public void setDepthConfiguration(boolean inverted, boolean infinite, float near, float far) {
        this.depthInverted = inverted;
        this.depthInfinite = infinite;
        this.nearPlane = near;
        this.farPlane = far;
    }

    public void setDepthTexture(int depthTexture) {
        this.depthTextureId = depthTexture;
    }
```

---

## Compute Shader 分发

```java
    private void dispatchComputeShader() {
        if (computeShaderProgram <= 0) return;

        org.lwjgl.opengl.GL43.glUseProgram(computeShaderProgram);

        // 设置 Uniforms
        int viewMatrixLoc = org.lwjgl.opengl.GL43.glGetUniformLocation(
            computeShaderProgram, "u_CurrentViewMatrix");
        org.lwjgl.opengl.GL43.glUniformMatrix4fv(viewMatrixLoc, false, matrixBuffer);

        // 设置 Jitter
        int jitterLoc = org.lwjgl.opengl.GL43.glGetUniformLocation(
            computeShaderProgram, "u_JitterOffset");
        org.lwjgl.opengl.GL43.glUniform2f(jitterLoc,
            currentJitter[0] - previousJitter[0],
            currentJitter[1] - previousJitter[1]);

        int groupsX = (motionVectorWidth + 15) / 16;
        int groupsY = (motionVectorHeight + 15) / 16;

        org.lwjgl.opengl.GL43.glDispatchCompute(groupsX, groupsY, 1);

        org.lwjgl.opengl.GL43.glMemoryBarrier(
            org.lwjgl.opengl.GL43.GL_SHADER_IMAGE_ACCESS_BARRIER_BIT |
            org.lwjgl.opengl.GL43.GL_TEXTURE_FETCH_BARRIER_BIT);
    }
```

---

## 清理

```java
    public void cleanup() {
        if (motionVectorTextureId >= 0) {
            GL32C.glDeleteTextures(new int[]{motionVectorTextureId});
            motionVectorTextureId = -1;
        }

        if (motionVectorFramebufferId >= 0) {
            GL32C.glDeleteFramebuffers(new int[]{motionVectorFramebufferId});
            motionVectorFramebufferId = -1;
        }

        motionVectorWidth = 0;
        motionVectorHeight = 0;
        matricesInitialized = false;
        frameCounter = 0;

        instance = null;
    }
```

---

## 使用示例

```java
// 获取实例
FSR3MotionVectorManager mvm = FSR3MotionVectorManager.getInstance();

// 初始化
mvm.initialize();

// 设置深度配置
mvm.setDepthConfiguration(true, false, 0.05f, 600.0f);
mvm.setDepthTexture(depthTextureId);

// 在渲染循环中更新矩阵
mvm.updateMatrices(viewMatrix, projectionMatrix, jitterX, jitterY);

// 开始帧
mvm.beginFrame();

// 生成运动矢量
mvm.generateMotionVectors();

// 结束帧
mvm.endFrame();

// 清理
mvm.cleanup();
```

---

## 相关文档

- [FSR3DepthBuffer](depth-buffer.md) - 深度缓冲管理
- [FSR3ReactiveMask](reactive-mask.md) - 反应性掩码
- [帧生成概述](08_FSR_Versions/fsr3-framegen.md) - FSR3 算法
