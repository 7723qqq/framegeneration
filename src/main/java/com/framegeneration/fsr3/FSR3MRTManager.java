package com.framegeneration.fsr3;

import java.nio.ByteBuffer;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL12;
import org.lwjgl.opengl.GL30;
import org.lwjgl.opengl.GL32;

/**
 * @brief FSR3MRTManager - manager for framegeneration
 * @details Provides functionality for the FSR3MRTManager module.
 */
public class FSR3MRTManager {

    private static volatile FSR3MRTManager instance;
    private static final Object LOCK = new Object();

    private volatile int framebufferId = 0;

    private volatile int colorTextureId = 0;
    private volatile int depthTextureId = 0;
    private volatile int motionVectorTextureId = 0;
    private volatile int reactiveMaskTextureId = 0;

    private volatile int width = 0;
    private volatile int height = 0;

    private volatile boolean initialized = false;

    public static FSR3MRTManager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3MRTManager();
                }
            }
        }
        return instance;
    }

    private FSR3MRTManager() {
    }

    public void initialize(int renderWidth, int renderHeight) {
        if (initialized && width == renderWidth && height == renderHeight) {
            return;
        }

        cleanup();

        this.width = renderWidth;
        this.height = renderHeight;

        FSR3Logger.info("MRT initialization: {}x{}", width, height);

        createFramebuffer();
        createColorTexture();
        createDepthTexture();
        createMotionVectorTexture();
        createReactiveMaskTexture();
        attachTextures();

        int status = GL30.glCheckFramebufferStatus(GL30.GL_FRAMEBUFFER);
        if (status != GL30.GL_FRAMEBUFFER_COMPLETE) {
            FSR3Logger.error("MRT framebuffer incomplete: {}", getFramebufferStatusString(status));
            cleanup();
            return;
        }

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);

        initialized = true;
        FSR3Logger.info("MRT initialized successfully");
    }

    private void createFramebuffer() {
        framebufferId = GL30.glGenFramebuffers();
        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, framebufferId);
        FSR3Logger.debug("Framebuffer created: ID={}", framebufferId);
    }

    private void createColorTexture() {
        colorTextureId = GL11.glGenTextures();
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, colorTextureId);

        GL11.glTexImage2D(
            GL11.GL_TEXTURE_2D, 0, GL11.GL_RGBA8,
            width, height, 0,
            GL11.GL_RGBA, GL11.GL_UNSIGNED_BYTE, (ByteBuffer) null
        );

        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_S, GL12.GL_CLAMP_TO_EDGE);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_T, GL12.GL_CLAMP_TO_EDGE);

        FSR3Logger.debug("Color texture created: ID={}", colorTextureId);
    }

    private void createDepthTexture() {
        depthTextureId = GL11.glGenTextures();
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, depthTextureId);

        GL11.glTexImage2D(
            GL11.GL_TEXTURE_2D, 0, GL30.GL_DEPTH_COMPONENT24,
            width, height, 0,
            GL11.GL_DEPTH_COMPONENT, GL11.GL_FLOAT, (ByteBuffer) null
        );

        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_NEAREST);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_NEAREST);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_S, GL12.GL_CLAMP_TO_EDGE);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_T, GL12.GL_CLAMP_TO_EDGE);

        FSR3Logger.debug("Depth texture created: ID={}", depthTextureId);
    }

    private void createMotionVectorTexture() {
        motionVectorTextureId = GL11.glGenTextures();
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, motionVectorTextureId);

        GL11.glTexImage2D(
            GL11.GL_TEXTURE_2D, 0, GL30.GL_RG16F,
            width, height, 0,
            GL30.GL_RG, GL11.GL_FLOAT, (ByteBuffer) null
        );

        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_S, GL12.GL_CLAMP_TO_EDGE);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_T, GL12.GL_CLAMP_TO_EDGE);

        FSR3Logger.debug("Motion vector texture created: ID={}, format=RG16F", motionVectorTextureId);
    }

    private void createReactiveMaskTexture() {
        reactiveMaskTextureId = GL11.glGenTextures();
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, reactiveMaskTextureId);

        GL11.glTexImage2D(
            GL11.GL_TEXTURE_2D, 0, GL30.GL_R8,
            width, height, 0,
            GL11.GL_RED, GL11.GL_UNSIGNED_BYTE, (ByteBuffer) null
        );

        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_NEAREST);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_NEAREST);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_S, GL12.GL_CLAMP_TO_EDGE);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_T, GL12.GL_CLAMP_TO_EDGE);

        FSR3Logger.debug("Reactive mask texture created: ID={}", reactiveMaskTextureId);
    }

    private void attachTextures() {
        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, framebufferId);

        GL30.glFramebufferTexture2D(
            GL30.GL_FRAMEBUFFER, GL30.GL_COLOR_ATTACHMENT0, GL11.GL_TEXTURE_2D, colorTextureId, 0
        );

        GL30.glFramebufferTexture2D(
            GL30.GL_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT, GL11.GL_TEXTURE_2D, depthTextureId, 0
        );

        GL30.glFramebufferTexture2D(
            GL30.GL_FRAMEBUFFER, GL30.GL_COLOR_ATTACHMENT1, GL11.GL_TEXTURE_2D, motionVectorTextureId, 0
        );

        GL30.glFramebufferTexture2D(
            GL30.GL_FRAMEBUFFER, GL30.GL_COLOR_ATTACHMENT2, GL11.GL_TEXTURE_2D, reactiveMaskTextureId, 0
        );

        int[] drawBuffers = {
            GL30.GL_COLOR_ATTACHMENT0,
            GL30.GL_COLOR_ATTACHMENT1,
            GL30.GL_COLOR_ATTACHMENT2
        };

        java.nio.IntBuffer buffer = java.nio.IntBuffer.wrap(drawBuffers);
        GL32.glDrawBuffers(buffer);

        FSR3Logger.debug("MRT textures attached to framebuffer");
    }

    public void bindForRendering() {
        if (!initialized) {
            return;
        }

        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, framebufferId);

        int[] drawBuffers = {
            GL30.GL_COLOR_ATTACHMENT0,
            GL30.GL_COLOR_ATTACHMENT1,
            GL30.GL_COLOR_ATTACHMENT2
        };
        java.nio.IntBuffer buffer = java.nio.IntBuffer.wrap(drawBuffers);
        GL32.glDrawBuffers(buffer);
    }

    public void unbind() {
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);
    }

    public void clearAll() {
        if (!initialized) {
            return;
        }

        bindForRendering();

        GL11.glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        GL11.glClearDepth(1.0);
        GL11.glClear(GL11.GL_COLOR_BUFFER_BIT | GL11.GL_DEPTH_BUFFER_BIT);

        unbind();
    }

    public int getColorTextureId() {
        return colorTextureId;
    }

    public int getDepthTextureId() {
        return depthTextureId;
    }

    public int getMotionVectorTextureId() {
        return motionVectorTextureId;
    }

    public int getReactiveMaskTextureId() {
        return reactiveMaskTextureId;
    }

    public int getWidth() {
        return width;
    }

    public int getHeight() {
        return height;
    }

    public boolean isInitialized() {
        return initialized;
    }

    private String getFramebufferStatusString(int status) {
        switch (status) {
            case GL30.GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT:
                return "GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT";
            case GL30.GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT:
                return "GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT";
            case GL30.GL_FRAMEBUFFER_INCOMPLETE_DRAW_BUFFER:
                return "GL_FRAMEBUFFER_INCOMPLETE_DRAW_BUFFER";
            case GL30.GL_FRAMEBUFFER_INCOMPLETE_READ_BUFFER:
                return "GL_FRAMEBUFFER_INCOMPLETE_READ_BUFFER";
            case GL30.GL_FRAMEBUFFER_UNSUPPORTED:
                return "GL_FRAMEBUFFER_UNSUPPORTED";
            case GL30.GL_FRAMEBUFFER_INCOMPLETE_MULTISAMPLE:
                return "GL_FRAMEBUFFER_INCOMPLETE_MULTISAMPLE";
            case GL32.GL_FRAMEBUFFER_INCOMPLETE_LAYER_TARGETS:
                return "GL_FRAMEBUFFER_INCOMPLETE_LAYER_TARGETS";
            default:
                return "Unknown status: " + status;
        }
    }

    public void cleanup() {
        if (colorTextureId > 0) {
            GL11.glDeleteTextures(colorTextureId);
            colorTextureId = 0;
        }

        if (depthTextureId > 0) {
            GL11.glDeleteTextures(depthTextureId);
            depthTextureId = 0;
        }

        if (motionVectorTextureId > 0) {
            GL11.glDeleteTextures(motionVectorTextureId);
            motionVectorTextureId = 0;
        }

        if (reactiveMaskTextureId > 0) {
            GL11.glDeleteTextures(reactiveMaskTextureId);
            reactiveMaskTextureId = 0;
        }

        if (framebufferId > 0) {
            GL30.glDeleteFramebuffers(framebufferId);
            framebufferId = 0;
        }

        initialized = false;
        FSR3Logger.info("MRT cleanup completed");
    }
}
