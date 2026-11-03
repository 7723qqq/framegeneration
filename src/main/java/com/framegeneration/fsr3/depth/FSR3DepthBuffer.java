package com.framegeneration.fsr3.depth;

import java.nio.ByteBuffer;
import java.nio.FloatBuffer;
import java.util.concurrent.atomic.AtomicInteger;
import org.slf4j.LoggerFactory;
import org.slf4j.Logger;
import org.lwjgl.BufferUtils;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL12;
import org.lwjgl.opengl.GL13;
import org.lwjgl.opengl.GL15;
import org.lwjgl.opengl.GL20;
import org.lwjgl.opengl.GL30;
import org.lwjgl.opengl.GL31;
import org.lwjgl.opengl.GL32;
import org.lwjgl.opengl.GL42;
import org.lwjgl.opengl.GL43;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.resource.ShaderResourceLoader;
import com.framegeneration.mixin.GameRendererAccessor;
import com.mojang.blaze3d.pipeline.RenderTarget;
import com.mojang.blaze3d.systems.RenderSystem;
import net.minecraft.client.Minecraft;

/**
 * @brief FSR3DepthBuffer component for framegeneration
 * @details Provides functionality for the FSR3DepthBuffer module.
 */
public class FSR3DepthBuffer {
    private static final Logger LOGGER = LoggerFactory.getLogger(FSR3Constants.MOD_ID + "/DepthBuffer");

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
    private float farPlane = FSR3Constants.DEFAULT_FAR_PLANE;

    private volatile boolean autoDetected = false;

    private final AtomicInteger frameId = new AtomicInteger(0);

    private float lastCaptureTime = 0.0f;
    private float lastLinearizeTime = 0.0f;

    // P6: Pre-allocated FloatBuffers to avoid per-frame allocation
    private FloatBuffer depthParamsBuffer;
    private FloatBuffer cpuDepthDataBuffer;
    private FloatBuffer cpuLinearDataBuffer;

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

    protected FSR3DepthBuffer() {
    }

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
            LOGGER.error("[initialize] createDepthFBO failed");
            cleanup();
            return false;
        }
        loadLinearizeShader();
        createDepthParamsUBO();

        initialized = true;
        LOGGER.info("[OK] Initialized");
        return true;
    }

    private void createDepthTexture() {
        if (depthTexture != 0) {
            GL11.glDeleteTextures(depthTexture);
        }

        depthTexture = GL11.glGenTextures();
        if (depthTexture == 0) {
            LOGGER.error("[createDepthTexture] glGenTextures failed");
            return;
        }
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

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

        LOGGER.info("[OK] Depth texture created: GL_DEPTH_COMPONENT24 {}x{}", width, height);
    }

    private void createLinearDepthTexture() {
        if (linearDepthTexture != 0) {
            GL11.glDeleteTextures(linearDepthTexture);
        }

        linearDepthTexture = GL11.glGenTextures();
        if (linearDepthTexture == 0) {
            LOGGER.error("[createLinearDepthTexture] glGenTextures failed");
            return;
        }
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

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

        LOGGER.info("Depth texture created: GL_R32F {}x{}", width, height);
    }

    private boolean createDepthFBO() {
        if (depthFBO != 0) {
            GL30.glDeleteFramebuffers(depthFBO);
        }

        depthFBO = GL30.glGenFramebuffers();
        if (depthFBO == 0) {
            int error = GL11.glGetError();
            LOGGER.error("[createDepthFBO] glGenFramebuffers failed: 0x{}", Integer.toHexString(error));
            return false;
        }
        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, depthFBO);

        GL30.glFramebufferTexture2D(
            GL30.GL_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT,
            GL11.GL_TEXTURE_2D, depthTexture, 0
        );
        int error = GL11.glGetError();
        if (error != GL11.GL_NO_ERROR) {
            LOGGER.error("[createDepthFBO] glFramebufferTexture2D failed: 0x{}", Integer.toHexString(error));
            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);
            return false;
        }

        int status = GL30.glCheckFramebufferStatus(GL30.GL_FRAMEBUFFER);
        if (status != GL30.GL_FRAMEBUFFER_COMPLETE) {
            LOGGER.error("[createDepthFBO] FBO incomplete: 0x{}", Integer.toHexString(status));
            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);
            return false;
        }

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);
        LOGGER.info("Depth FBO created");
        return true;
    }

    private static final String DEPTH_LINEARIZE_SHADER_RESOURCE =
        "/shaders/depth_linearize.comp";

    private void loadLinearizeShader() {
        String computeSource = ShaderResourceLoader.loadShader(DEPTH_LINEARIZE_SHADER_RESOURCE);

        if (computeSource == null) {
            LOGGER.warn("Depth linearize compute shader not available, using CPU fallback");
            shadersLoaded = false;
            return;
        }

        int computeShader = GL20.glCreateShader(GL43.GL_COMPUTE_SHADER);
        if (computeShader == 0) {
            LOGGER.error("[loadLinearizeShader] glCreateShader failed");
            shadersLoaded = false;
            return;
        }
        GL20.glShaderSource(computeShader, computeSource);
        GL20.glCompileShader(computeShader);

        if (GL20.glGetShaderi(computeShader, GL20.GL_COMPILE_STATUS) == GL11.GL_FALSE) {
            String log = GL20.glGetShaderInfoLog(computeShader, 1024);
            LOGGER.error("Depth linearize shader compile failed: {}", log);
            GL20.glDeleteShader(computeShader);
            shadersLoaded = false;
            return;
        }

        linearizeProgram = GL20.glCreateProgram();
        if (linearizeProgram == 0) {
            LOGGER.error("[loadLinearizeShader] glCreateProgram failed");
            GL20.glDeleteShader(computeShader);
            shadersLoaded = false;
            return;
        }
        GL20.glAttachShader(linearizeProgram, computeShader);
        GL20.glLinkProgram(linearizeProgram);

        if (GL20.glGetProgrami(linearizeProgram, GL20.GL_LINK_STATUS) == GL11.GL_FALSE) {
            String log = GL20.glGetProgramInfoLog(linearizeProgram, 1024);
            LOGGER.error("Depth linearize program link failed: {}", log);
            GL20.glDeleteProgram(linearizeProgram);
            GL20.glDeleteShader(computeShader);
            linearizeProgram = 0;
            shadersLoaded = false;
            return;
        }

        GL20.glDetachShader(linearizeProgram, computeShader);
        GL20.glDeleteShader(computeShader);

        shadersLoaded = true;
        LOGGER.info("Depth linearize shader compiled from resource: program={}", linearizeProgram);
    }

    private void createDepthParamsUBO() {
        depthParamsUBO = GL15.glGenBuffers();
        if (depthParamsUBO == 0) {
            LOGGER.error("[createDepthParamsUBO] glGenBuffers failed");
            return;
        }
        GL15.glBindBuffer(GL31.GL_UNIFORM_BUFFER, depthParamsUBO);
        GL15.glBufferData(GL31.GL_UNIFORM_BUFFER, 32, GL15.GL_DYNAMIC_DRAW);
        GL30.glBindBufferBase(GL31.GL_UNIFORM_BUFFER, 2, depthParamsUBO);
        GL15.glBindBuffer(GL31.GL_UNIFORM_BUFFER, 0);
    }

    public void captureDepth() {
        if (!initialized) {
            return;
        }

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

    public void linearizeDepth() {
        if (!initialized || depthTexture == 0) {
            return;
        }

        long startTime = System.nanoTime();

        if (shadersLoaded && linearizeProgram != 0) {
            linearizeDepthGPU();
        } else {
            linearizeDepthCPU();
        }

        lastLinearizeTime = (System.nanoTime() - startTime) / 1_000_000.0f;
    }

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

    private void updateDepthParamsUBO() {
        if (depthParamsBuffer == null || depthParamsBuffer.capacity() < 8) {
            depthParamsBuffer = BufferUtils.createFloatBuffer(8);
        }
        depthParamsBuffer.clear();

        depthParamsBuffer.put(nearPlane);
        depthParamsBuffer.put(farPlane);
        depthParamsBuffer.put(0.0f);
        depthParamsBuffer.put(0.0f);
        depthParamsBuffer.put((float) width);
        depthParamsBuffer.put((float) height);
        depthParamsBuffer.put(depthInverted ? 1.0f : 0.0f);
        depthParamsBuffer.put(depthInfinite ? 1.0f : 0.0f);

        depthParamsBuffer.flip();

        GL15.glBindBuffer(GL31.GL_UNIFORM_BUFFER, depthParamsUBO);
        GL15.glBufferSubData(GL31.GL_UNIFORM_BUFFER, 0, depthParamsBuffer);
        GL15.glBindBuffer(GL31.GL_UNIFORM_BUFFER, 0);
    }

    private void linearizeDepthCPU() {
        // P6: Pre-allocate buffers to avoid per-frame allocation
        int size = width * height;
        if (cpuDepthDataBuffer == null || cpuDepthDataBuffer.capacity() < size) {
            cpuDepthDataBuffer = BufferUtils.createFloatBuffer(size);
        }
        if (cpuLinearDataBuffer == null || cpuLinearDataBuffer.capacity() < size) {
            cpuLinearDataBuffer = BufferUtils.createFloatBuffer(size);
        }
        cpuDepthDataBuffer.clear();
        cpuLinearDataBuffer.clear();

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, depthTexture);
        GL11.glGetTexImage(GL11.GL_TEXTURE_2D, 0, GL11.GL_DEPTH_COMPONENT, GL11.GL_FLOAT, cpuDepthDataBuffer);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

        cpuDepthDataBuffer.rewind();

        for (int i = 0; i < size; i++) {
            float depth = cpuDepthDataBuffer.get();
            float linear = linearizeDepthValue(depth);
            cpuLinearDataBuffer.put(linear);
        }

        cpuLinearDataBuffer.flip();

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, linearDepthTexture);
        GL11.glTexSubImage2D(GL11.GL_TEXTURE_2D, 0, 0, 0, width, height,
            GL11.GL_RED, GL11.GL_FLOAT, cpuLinearDataBuffer);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
    }

    private float linearizeDepthValue(float depth) {
        if (depth < 0.0001f || depth > 0.9999f) {
            return depthInfinite ? 1e10f : farPlane;
        }

        float linear;

        if (depthInverted) {
            if (depthInfinite) {
                linear = nearPlane / (depth + 0.0001f);
            } else {
                linear = (nearPlane * farPlane) / (farPlane - depth * (farPlane - nearPlane));
            }
        } else {
            if (depthInfinite) {
                linear = nearPlane / (1.0f - depth + 0.0001f);
            } else {
                linear = (nearPlane * farPlane) / (farPlane - depth * (farPlane - nearPlane));
            }
        }

        return linear;
    }

    public void autoDetectDepthConfiguration() {
        if (autoDetected) {
            return;
        }

        try {
            Minecraft mc = Minecraft.getInstance();
            if (mc != null && mc.gameRenderer != null) {
                float[] projectionMatrix = getProjectionMatrixFromGameRenderer(mc.gameRenderer);

                if (projectionMatrix != null && projectionMatrix.length == 16) {
                    analyzeDepthConfigFromProjectionMatrix(projectionMatrix);
                } else {
                    useDefaultDepthConfig();
                }

                autoDetected = true;
                LOGGER.info("Auto-detected depth config: near={}, far={}, inverted={}, infinite={}",
                    nearPlane, farPlane, depthInverted, depthInfinite);
            } else {
                useDefaultDepthConfig();
            }
        } catch (Exception e) {
            LOGGER.warn("Warning: Failed to detect depth config", e);
            useDefaultDepthConfig();
        }
    }

    private float[] getProjectionMatrixFromGameRenderer(net.minecraft.client.renderer.GameRenderer renderer) {
        try {
            org.joml.Matrix4f projMatrix = ((GameRendererAccessor)(Object) renderer)
                .framegeneration$getProjectionMatrix(0.0);

            if (projMatrix != null) {
                float[] matrix = new float[16];
                projMatrix.get(matrix);
                LOGGER.debug("Retrieved projection matrix from GameRenderer via accessor");
                return matrix;
            }
        } catch (Exception e) {
            LOGGER.debug("Failed to get projection matrix via accessor: {}", e.getMessage());
        }

        try {
            org.joml.Matrix4f projMatrix = ((GameRendererAccessor)(Object) renderer)
                .framegeneration$getProjectionMatrix(1.0);

            if (projMatrix != null) {
                float[] matrix = new float[16];
                projMatrix.get(matrix);
                LOGGER.debug("Retrieved projection matrix from GameRenderer via accessor field fallback");
                return matrix;
            }
        } catch (Exception e) {
            LOGGER.debug("Failed to get projection matrix via accessor field: {}", e.getMessage());
        }

        LOGGER.warn("Failed to extract projection matrix, using default");
        return createDefaultProjectionMatrix();
    }

    private float[] createDefaultProjectionMatrix() {
        float near = 0.05f;
        float far = Minecraft.getInstance().options.renderDistance().get() * 16.0f;
        if (far <= near) {
            far = 300.0f;
        }

        org.joml.Matrix4f defaultProj = new org.joml.Matrix4f();
        defaultProj.setPerspective((float) Math.toRadians(70.0), 16.0f / 9.0f, near, far, true);

        float[] matrix = new float[16];
        defaultProj.get(matrix);
        LOGGER.debug("Created default projection matrix: near={}, far={}", near, far);
        return matrix;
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
            } else {
                float m11 = matrix[11];
                if (Math.abs(m11) > 0.001f) {
                    nearPlane = 0.05f;
                    farPlane = Minecraft.getInstance().options.renderDistance().get() * 16;
                }
            }
        } else {
            nearPlane = FSR3Constants.DEFAULT_NEAR_PLANE;
            farPlane = FSR3Constants.DEFAULT_FAR_PLANE;
        }

        if (nearPlane <= 0.0f || nearPlane > 100.0f) {
            nearPlane = 0.05f;
        }

        if (!depthInfinite && (farPlane <= nearPlane || farPlane > 100000.0f)) {
            farPlane = Minecraft.getInstance().options.renderDistance().get() * 16;
        }

        LOGGER.debug("Analyzed depth config: m10={}, m14={}, inverted={}, infinite={}, near={}, far={}",
            m10, m14, depthInverted, depthInfinite, nearPlane, farPlane);
    }

    private void useDefaultDepthConfig() {
        nearPlane = 0.05f;
        farPlane = Minecraft.getInstance().options.renderDistance().get() * 16;
        depthInverted = true;
        depthInfinite = false;

        LOGGER.debug("Using default depth config: near={}, far={}, inverted={}, infinite={}",
            nearPlane, farPlane, depthInverted, depthInfinite);
    }

    public int getDepthTexture() {
        return depthTexture;
    }

    public int getLinearDepthTexture() {
        return linearDepthTexture;
    }

    public void setDepthConfiguration(boolean inverted, boolean infinite, float near, float far) {
        this.depthInverted = inverted;
        this.depthInfinite = infinite;
        this.nearPlane = near;
        this.farPlane = far;
        this.autoDetected = true;

        LOGGER.info("Depth configuration set: near={}, far={}, inverted={}, infinite={}", near, far, inverted, infinite);
    }

    public boolean validateDepthTexture() {
        if (!initialized) return false;
        return GL11.glIsTexture(depthTexture);
    }

    public boolean isDepthInverted() {
        return depthInverted;
    }

    public boolean isDepthInfinite() {
        return depthInfinite;
    }

    public float getNearPlane() {
        return nearPlane;
    }

    public float getFarPlane() {
        return farPlane;
    }

    public float getLastCaptureTime() {
        return lastCaptureTime;
    }

    public float getLastLinearizeTime() {
        return lastLinearizeTime;
    }

    public int getFrameId() {
        return frameId.get();
    }

    public boolean isInitialized() {
        return initialized;
    }

    public void captureDepthTextureFromMinecraft() {
        if (!initialized) {
            return;
        }

        try {
            Minecraft mc = Minecraft.getInstance();
            RenderTarget mainTarget = getMainRenderTarget(mc);
            if (mc == null || mainTarget == null) {
                return;
            }

            int mainDepthTexture = com.framegeneration.util.RenderTargetHelper.getDepthTextureId(mainTarget);
            if (mainDepthTexture <= 0) {
                LOGGER.error("[captureDepthTextureFromMinecraft] Invalid main depth texture: {}", mainDepthTexture);
                return;
            }

            int savedReadFBO = GL11.glGetInteger(GL30.GL_READ_FRAMEBUFFER_BINDING);
            int savedDrawFBO = GL11.glGetInteger(GL30.GL_DRAW_FRAMEBUFFER_BINDING);

            int readFBO = GL30.glGenFramebuffers();
            int drawFBO = GL30.glGenFramebuffers();
            if (readFBO == 0 || drawFBO == 0) {
                LOGGER.error("[captureDepthTextureFromMinecraft] glGenFramebuffers failed");
                if (readFBO != 0) GL30.glDeleteFramebuffers(readFBO);
                if (drawFBO != 0) GL30.glDeleteFramebuffers(drawFBO);
                return;
            }

            try {
                GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, readFBO);
                GL30.glFramebufferTexture2D(GL30.GL_READ_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT,
                    GL11.GL_TEXTURE_2D, mainDepthTexture, 0);

                GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, drawFBO);
                GL30.glFramebufferTexture2D(GL30.GL_DRAW_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT,
                    GL11.GL_TEXTURE_2D, depthTexture, 0);

                int readStatus = GL30.glCheckFramebufferStatus(GL30.GL_READ_FRAMEBUFFER);
                int drawStatus = GL30.glCheckFramebufferStatus(GL30.GL_DRAW_FRAMEBUFFER);
                if (readStatus != GL30.GL_FRAMEBUFFER_COMPLETE || drawStatus != GL30.GL_FRAMEBUFFER_COMPLETE) {
                    LOGGER.error("[captureDepthTextureFromMinecraft] FBO incomplete: read=0x{}, draw=0x{}",
                        Integer.toHexString(readStatus), Integer.toHexString(drawStatus));
                    return;
                }

                GL30.glBlitFramebuffer(
                    0, 0, width, height,
                    0, 0, width, height,
                    GL11.GL_DEPTH_BUFFER_BIT, GL11.GL_NEAREST
                );

                frameId.incrementAndGet();
                LOGGER.debug("[captureDepthTextureFromMinecraft] Captured depth from Minecraft: {}", mainDepthTexture);
            } finally {
                GL30.glFramebufferTexture2D(GL30.GL_READ_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT,
                    GL11.GL_TEXTURE_2D, 0, 0);
                GL30.glFramebufferTexture2D(GL30.GL_DRAW_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT,
                    GL11.GL_TEXTURE_2D, 0, 0);
                GL30.glDeleteFramebuffers(readFBO);
                GL30.glDeleteFramebuffers(drawFBO);
                GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, savedReadFBO);
                GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, savedDrawFBO);
            }
        } catch (Exception e) {
            LOGGER.error("[captureDepthTextureFromMinecraft] Failed", e);
        }
    }

    public int getGlDepthTexture() {
        return depthTexture;
    }

    private RenderTarget getMainRenderTarget(Minecraft mc) {
        return mc == null ? null : mc.getMainRenderTarget();
    }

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
        depthParamsBuffer = null;
        cpuDepthDataBuffer = null;
        cpuLinearDataBuffer = null;
        initialized = false;
        shadersLoaded = false;
        autoDetected = false;
        frameId.set(0);
    }

    public void printDebugInfo() {
        LOGGER.info("Depth textures: depth={}, linear={}, size={}x{}, initialized={}, frameId={}",
                   depthTexture, linearDepthTexture, width, height, initialized, frameId.get());
        LOGGER.info("Depth config: inverted={}, infinite={}, near={}, far={}",
                   depthInverted, depthInfinite, nearPlane, farPlane);
    }

    private boolean skyRendering = false;
    private boolean cloudRendering = false;

    public void setSkyRendering(boolean rendering) {
        this.skyRendering = rendering;
    }

    public void setCloudRendering(boolean rendering) {
        this.cloudRendering = rendering;
    }

    public boolean isSkyRendering() { return skyRendering; }
    public boolean isCloudRendering() { return cloudRendering; }
}
