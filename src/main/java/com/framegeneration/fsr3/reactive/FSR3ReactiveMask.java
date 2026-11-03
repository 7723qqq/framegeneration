package com.framegeneration.fsr3.reactive;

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
import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.resource.ShaderResourceLoader;

/**
 * @brief FSR3ReactiveMask component for framegeneration
 * @details Provides functionality for the FSR3ReactiveMask module.
 */
public class FSR3ReactiveMask {
    private static final Logger LOGGER = LoggerFactory.getLogger(FSR3Constants.MOD_ID + "/ReactiveMask");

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

    protected FSR3ReactiveMask() {
    }

    public void initialize(int renderWidth, int renderHeight) {
        if (initialized && width == renderWidth && height == renderHeight) {
            return;
        }

        this.width = renderWidth;
        this.height = renderHeight;

        LOGGER.info("Initializing reactive mask: {}x{}", width, height);

        createReactiveMaskTexture();
        createPreviousDepthTexture();
        loadComputeShader();
        createParamsUBO();

        initialized = true;
        LOGGER.info("Reactive mask initialized successfully");
    }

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

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

        LOGGER.info("Created reactive mask texture (GL_R8): {}x{}", width, height);
    }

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

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
    }

    private static final String REACTIVE_MASK_SHADER_RESOURCE =
        "/shaders/reactive_mask_compute.comp";

    private void loadComputeShader() {
        String computeSource = ShaderResourceLoader.loadShader(REACTIVE_MASK_SHADER_RESOURCE);

        if (computeSource == null) {
            LOGGER.warn("Reactive mask compute shader not available, using CPU fallback");
            shadersLoaded = false;
            return;
        }

        int computeShader = GL20.glCreateShader(GL43.GL_COMPUTE_SHADER);
        GL20.glShaderSource(computeShader, computeSource);
        GL20.glCompileShader(computeShader);

        if (GL20.glGetShaderi(computeShader, GL20.GL_COMPILE_STATUS) == GL11.GL_FALSE) {
            String log = GL20.glGetShaderInfoLog(computeShader, 1024);
            LOGGER.error("Reactive mask shader compile failed: {}", log);
            GL20.glDeleteShader(computeShader);
            shadersLoaded = false;
            return;
        }

        computeProgram = GL20.glCreateProgram();
        GL20.glAttachShader(computeProgram, computeShader);
        GL20.glLinkProgram(computeProgram);

        if (GL20.glGetProgrami(computeProgram, GL20.GL_LINK_STATUS) == GL11.GL_FALSE) {
            String log = GL20.glGetProgramInfoLog(computeProgram, 1024);
            LOGGER.error("Reactive mask program link failed: {}", log);
            GL20.glDeleteProgram(computeProgram);
            GL20.glDeleteShader(computeShader);
            computeProgram = 0;
            shadersLoaded = false;
            return;
        }

        GL20.glDetachShader(computeProgram, computeShader);
        GL20.glDeleteShader(computeShader);

        shadersLoaded = true;
        LOGGER.info("Reactive mask compute shader compiled from resource: program={}", computeProgram);
    }

    private void createParamsUBO() {
        paramsUBO = GL15.glGenBuffers();
        GL15.glBindBuffer(GL31.GL_UNIFORM_BUFFER, paramsUBO);
        GL15.glBufferData(GL31.GL_UNIFORM_BUFFER, 64, GL15.GL_DYNAMIC_DRAW);
        GL30.glBindBufferBase(GL31.GL_UNIFORM_BUFFER, 1, paramsUBO);
        GL15.glBindBuffer(GL31.GL_UNIFORM_BUFFER, 0);
    }

    public void generateFromDepthAndColor(int colorTexture, int depthTexture, int motionVectorTexture) {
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

    private void generateReactiveMaskGPU(int colorTexture, int depthTexture, int motionVectorTexture) {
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

        GL42.glBindImageTexture(0, reactiveMaskTexture, 0, false, 0, GL15.GL_WRITE_ONLY, GL30.GL_R8);

        int workGroupsX = (width + 7) / 8;
        int workGroupsY = (height + 7) / 8;

        GL43.glDispatchCompute(workGroupsX, workGroupsY, 1);
        GL42.glMemoryBarrier(GL42.GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);

        GL20.glUseProgram(0);

        if (frameId.get() % 60 == 0) {
            LOGGER.debug("GPU reactive mask generated: frame={}, time={}ms", frameId.get(), String.format("%.2f", lastGenerationTime));
        }
    }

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

    private void generateReactiveMaskCPU(int colorTexture, int depthTexture) {
        FloatBuffer colorData = BufferUtils.createFloatBuffer(width * height * 4);
        FloatBuffer depthData = BufferUtils.createFloatBuffer(width * height);
        ByteBuffer maskData = BufferUtils.createByteBuffer(width * height);

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, colorTexture);
        GL11.glGetTexImage(GL11.GL_TEXTURE_2D, 0, GL11.GL_RGBA, GL11.GL_FLOAT, colorData);

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, depthTexture);
        GL11.glGetTexImage(GL11.GL_TEXTURE_2D, 0, GL11.GL_DEPTH_COMPONENT, GL11.GL_FLOAT, depthData);

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

        colorData.rewind();
        depthData.rewind();

        for (int i = 0; i < width * height; i++) {
            float alpha = colorData.get(i * 4 + 3);
            float depth = depthData.get(i);

            float mask = 0.0f;

            if (alpha > 0.01f && alpha < 0.99f) {
                mask = (1.0f - Math.abs(alpha - 0.5f) * 2.0f) * transparencySensitivity;
            }

            if (depth > 0.0001f && depth < 0.9999f) {
                float luminance = (colorData.get(i * 4) + colorData.get(i * 4 + 1) + colorData.get(i * 4 + 2)) / 3.0f;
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
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
    }

    private int depthCopyReadFBO = 0;
    private int depthCopyDrawFBO = 0;

    private void copyDepthToPrevious(int depthTexture) {
        if (depthCopyReadFBO == 0) {
            depthCopyReadFBO = GL30.glGenFramebuffers();
            if (depthCopyReadFBO == 0) {
                LOGGER.error("[copyDepthToPrevious] glGenFramebuffers read failed");
                return;
            }
        }
        if (depthCopyDrawFBO == 0) {
            depthCopyDrawFBO = GL30.glGenFramebuffers();
            if (depthCopyDrawFBO == 0) {
                LOGGER.error("[copyDepthToPrevious] glGenFramebuffers draw failed");
                return;
            }
        }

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

        GL30.glFramebufferTexture2D(GL30.GL_READ_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT,
            GL11.GL_TEXTURE_2D, 0, 0);
        GL30.glFramebufferTexture2D(GL30.GL_DRAW_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT,
            GL11.GL_TEXTURE_2D, 0, 0);

        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, savedReadFBO);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, savedDrawFBO);
    }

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
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
    }

    public void markParticles(int x, int y, int w, int h) {
        markTransparency(x, y, w, h, 0.9f);
    }

    public int getReactiveMaskTexture() {
        return reactiveMaskTexture;
    }

    public void setParameters(float transparencySens, float motionSens, float depthSens, float particleThresh) {
        this.transparencySensitivity = transparencySens;
        this.motionSensitivity = motionSens;
        this.depthSensitivity = depthSens;
        this.particleThreshold = particleThresh;
    }

    public void setReactivity(float value) {
        if (value < 0.0f || value > 1.0f) {
            LOGGER.warn("Invalid reactivity value: {}, clamping to [0.0, 1.0]", value);
            value = Math.max(0.0f, Math.min(1.0f, value));
        }

        this.currentReactivity = value;

        if (paramsUBO != 0) {
            java.nio.ByteBuffer buffer = java.nio.ByteBuffer.allocateDirect(4);
            buffer.order(java.nio.ByteOrder.nativeOrder());
            buffer.putFloat(value);
            buffer.flip();

            org.lwjgl.opengl.GL31.glBindBuffer(org.lwjgl.opengl.GL31.GL_UNIFORM_BUFFER, paramsUBO);
            org.lwjgl.opengl.GL31.glBufferSubData(org.lwjgl.opengl.GL31.GL_UNIFORM_BUFFER, 40, buffer);
            org.lwjgl.opengl.GL31.glBindBuffer(org.lwjgl.opengl.GL31.GL_UNIFORM_BUFFER, 0);
        }

        if (FSR3Config.isDebugMode() && value > 0.0f) {
            LOGGER.debug("Reactivity set to {} for current render pass", value);
        }
    }

    public void setDepthConfiguration(boolean inverted) {
        this.depthInverted = inverted;
    }

    public boolean validateReactiveMask() {
        if (!initialized) return false;
        return GL11.glIsTexture(reactiveMaskTexture);
    }

    public float getLastGenerationTime() {
        return lastGenerationTime;
    }

    public int getFrameId() {
        return frameId.get();
    }

    public boolean isInitialized() {
        return initialized;
    }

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

    public void printDebugInfo() {
        LOGGER.info("ReactiveMask: texture={}, size={}x{}, initialized={}, frameId={}",
                   reactiveMaskTexture, width, height, initialized, frameId.get());
    }
}
