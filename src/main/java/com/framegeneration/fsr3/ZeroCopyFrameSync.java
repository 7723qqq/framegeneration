package com.framegeneration.fsr3;

import java.util.concurrent.atomic.AtomicLong;
import java.util.concurrent.locks.ReentrantLock;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL30;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import com.framegeneration.config.FSR3Constants;

/**
 * @brief ZeroCopyFrameSync component for framegeneration
 * @details Provides functionality for the ZeroCopyFrameSync module.
 */
public class ZeroCopyFrameSync {
    private static final Logger LOGGER = LoggerFactory.getLogger("ZeroCopyFrameSync");

    private static volatile ZeroCopyFrameSync instance;
    private static final Object LOCK = new Object();

    private final ReentrantLock frameLock = new ReentrantLock();

    private volatile boolean initialized = false;

    private int inputTexture = 0;
    private int outputTexture = 0;
    private int depthTexture = 0;
    private int motionTexture = 0;

    private int inputFbo = 0;

    private int renderWidth = FSR3Constants.RESOLUTION_720P_WIDTH;
    private int renderHeight = FSR3Constants.RESOLUTION_720P_HEIGHT;
    private int displayWidth = FSR3Constants.DEFAULT_DISPLAY_WIDTH;
    private int displayHeight = FSR3Constants.DEFAULT_DISPLAY_HEIGHT;

    private AtomicLong semaphoreValue = new AtomicLong(0);

    private GLVulkanInterop interop;
    private FSR3GLVulkanInterop glVulkanInterop;

    private long vkInputImage = 0;
    private long vkOutputImage = 0;
    private long vkDepthImage = 0;
    private long vkMotionImage = 0;

    private boolean zeroCopyEnabled = false;

    // Cached blit FBO to avoid per-frame GL resource churn
    private int cachedBlitFbo = -1;

    private volatile int frameCount = 0;
    private volatile long lastFrameTime = 0;
    private volatile double averageFrameTime = 0.0;

    private volatile float sharpness = 0.2f;
    private volatile float deltaTime = 16.67f;

    private int savedFbo = 0;
    private int[] savedViewport = new int[4];
    private boolean glStateSaved = false;

    private static final long SEMAPHORE_TIMEOUT_NS = 1_000_000_000L;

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

    private ZeroCopyFrameSync() {
        this.interop = GLVulkanInterop.getInstance();
        this.glVulkanInterop = FSR3GLVulkanInterop.getInstance();
    }

    public boolean initialize(int renderW, int renderH, int displayW, int displayH) {
        if (initialized) {
            LOGGER.info("ZeroCopyFrameSync already initialized, skipping");
            return true;
        }

        if (interop == null) {
            LOGGER.error("GLVulkanInterop instance is null");
            return false;
        }
        if (glVulkanInterop == null) {
            LOGGER.error("FSR3GLVulkanInterop instance is null");
            return false;
        }

        LOGGER.info("Initializing ZeroCopyFrameSync: {}x{} -> {}x{}",
            renderW, renderH, displayW, displayH);

        this.renderWidth = renderW;
        this.renderHeight = renderH;
        this.displayWidth = displayW;
        this.displayHeight = displayH;

        glVulkanInterop.initialize();

        zeroCopyEnabled = glVulkanInterop.isZeroCopySupported();
        LOGGER.info("Zero-copy support: {}", zeroCopyEnabled);

        if (!interop.initialize()) {
            LOGGER.error("GLVulkanInterop initialization failed");
            return false;
        }

        boolean frameSyncInit = interop.initializeFrameSync(renderW, renderH, displayW, displayH);
        if (!frameSyncInit) {
            LOGGER.error("Frame sync initialization failed");
            cleanupTextures();
            return false;
        }

        boolean texturesCreated = createSharedTextures();
        if (!texturesCreated) {
            LOGGER.error("Shared texture creation failed");
            cleanupTextures();
            return false;
        }

        interop.setSharedTextures(inputTexture, outputTexture, vkInputImage, vkOutputImage);

        initialized = true;
        LOGGER.info("ZeroCopyFrameSync initialized successfully");
        return true;
    }

    private boolean createSharedTextures() {
        LOGGER.info("Creating shared textures...");

        if (zeroCopyEnabled) {
            return createZeroCopyTextures();
        } else {
            return createFallbackTextures();
        }
    }

    private boolean createZeroCopyTextures() {
        try {
            int colorFormat = GL11.GL_RGBA8;
            int depthFormat = GL30.GL_DEPTH_COMPONENT24;
            int motionFormat = GL30.GL_RG16F;

            inputTexture = glVulkanInterop.createZeroCopyTexture(renderWidth, renderHeight, colorFormat, false);
            if (inputTexture <= 0) {
                LOGGER.error("Failed to create zero-copy input texture");
                return false;
            }
            vkInputImage = glVulkanInterop.getVkImage(inputTexture);
            LOGGER.info("Input texture: GL={}, VK=0x{}", inputTexture, Long.toHexString(vkInputImage));

            outputTexture = glVulkanInterop.createZeroCopyTexture(displayWidth, displayHeight, colorFormat, false);
            if (outputTexture <= 0) {
                LOGGER.error("Failed to create zero-copy output texture");
                cleanupTextures();
                return false;
            }
            vkOutputImage = glVulkanInterop.getVkImage(outputTexture);
            LOGGER.info("Output texture: GL={}, VK=0x{}", outputTexture, Long.toHexString(vkOutputImage));

            depthTexture = glVulkanInterop.createZeroCopyTexture(renderWidth, renderHeight, depthFormat, true);
            if (depthTexture <= 0) {
                LOGGER.error("Failed to create zero-copy depth texture");
                cleanupTextures();
                return false;
            }
            vkDepthImage = glVulkanInterop.getVkImage(depthTexture);
            LOGGER.info("Depth texture: GL={}, VK=0x{}", depthTexture, Long.toHexString(vkDepthImage));

            motionTexture = glVulkanInterop.createZeroCopyTexture(renderWidth, renderHeight, motionFormat, false);
            if (motionTexture <= 0) {
                LOGGER.error("Failed to create zero-copy motion vector texture");
                cleanupTextures();
                return false;
            }
            vkMotionImage = glVulkanInterop.getVkImage(motionTexture);
            LOGGER.info("Motion texture: GL={}, VK=0x{}", motionTexture, Long.toHexString(vkMotionImage));

            inputFbo = GL30.glGenFramebuffers();
            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, inputFbo);
            GL30.glFramebufferTexture2D(GL30.GL_FRAMEBUFFER, GL30.GL_COLOR_ATTACHMENT0,
                GL11.GL_TEXTURE_2D, inputTexture, 0);
            GL30.glFramebufferTexture2D(GL30.GL_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT,
                GL11.GL_TEXTURE_2D, depthTexture, 0);

            int fboStatus = GL30.glCheckFramebufferStatus(GL30.GL_FRAMEBUFFER);
            if (fboStatus != GL30.GL_FRAMEBUFFER_COMPLETE) {
                LOGGER.error("Zero-copy FBO incomplete, status: {}", fboStatus);
                return false;
            }

            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);

            LOGGER.info("Zero-copy textures created successfully");
            return true;

        } catch (Exception e) {
            LOGGER.error("Error creating zero-copy textures: {}", e.getMessage(), e);
            return false;
        }
    }

    private boolean createFallbackTextures() {
        try {
            inputTexture = GL11.glGenTextures();
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, inputTexture);
            GL11.glTexImage2D(GL11.GL_TEXTURE_2D, 0, GL11.GL_RGBA8, renderWidth, renderHeight,
                0, GL11.GL_RGBA, GL11.GL_UNSIGNED_BYTE, (java.nio.ByteBuffer) null);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_LINEAR);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_LINEAR);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

            outputTexture = GL11.glGenTextures();
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, outputTexture);
            GL11.glTexImage2D(GL11.GL_TEXTURE_2D, 0, GL11.GL_RGBA8, displayWidth, displayHeight,
                0, GL11.GL_RGBA, GL11.GL_UNSIGNED_BYTE, (java.nio.ByteBuffer) null);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_LINEAR);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_LINEAR);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

            depthTexture = GL11.glGenTextures();
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, depthTexture);
            GL11.glTexImage2D(GL11.GL_TEXTURE_2D, 0, GL30.GL_DEPTH_COMPONENT24, renderWidth, renderHeight,
                0, GL30.GL_DEPTH_COMPONENT, GL11.GL_UNSIGNED_INT, (java.nio.ByteBuffer) null);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_NEAREST);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_NEAREST);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

            motionTexture = GL11.glGenTextures();
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, motionTexture);
            GL11.glTexImage2D(GL11.GL_TEXTURE_2D, 0, GL30.GL_RG16F, renderWidth, renderHeight,
                0, GL30.GL_RG, GL30.GL_HALF_FLOAT, (java.nio.ByteBuffer) null);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_LINEAR);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_LINEAR);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

            inputFbo = GL30.glGenFramebuffers();
            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, inputFbo);
            GL30.glFramebufferTexture2D(GL30.GL_FRAMEBUFFER, GL30.GL_COLOR_ATTACHMENT0,
                GL11.GL_TEXTURE_2D, inputTexture, 0);
            GL30.glFramebufferTexture2D(GL30.GL_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT,
                GL11.GL_TEXTURE_2D, depthTexture, 0);

            int fboStatus = GL30.glCheckFramebufferStatus(GL30.GL_FRAMEBUFFER);
            if (fboStatus != GL30.GL_FRAMEBUFFER_COMPLETE) {
                LOGGER.error("Fallback FBO incomplete, status: {}", fboStatus);
                return false;
            }

            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);

            LOGGER.info("Fallback textures created successfully");
            return true;

        } catch (Exception e) {
            LOGGER.error("Error creating fallback textures: {}", e.getMessage(), e);
            return false;
        }
    }

    public void beginFrame() {
        if (!initialized) return;

        frameLock.lock();
        try {
            frameCount++;
            lastFrameTime = System.nanoTime();

            saveGLState();

            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, inputFbo);
            GL11.glViewport(0, 0, renderWidth, renderHeight);

            GL11.glClear(GL11.GL_COLOR_BUFFER_BIT | GL11.GL_DEPTH_BUFFER_BIT);

            interop.beginFrame();

            LOGGER.debug("Frame {} started", frameCount);
        } catch (Throwable t) {
            LOGGER.error("beginFrame() error: {}", t.getMessage(), t);
            restoreGLState();
            throw t;
        } finally {
            frameLock.unlock();
        }
    }

    public void endFrame() {
        if (!initialized) return;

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
                    LOGGER.debug("FSR dispatch succeeded: signalValue={}", signalValue);
                } else {
                    LOGGER.error("FSR dispatch failed, using fallback blit");
                    processFallback();
                    semaphoreValue.incrementAndGet();
                }
            } else {
                processFallback();
                semaphoreValue.incrementAndGet();
            }

            double frameTime = (System.nanoTime() - lastFrameTime) / 1_000_000.0;
            if (frameCount > 0) {
                averageFrameTime = (averageFrameTime * (frameCount - 1) + frameTime) / frameCount;
            } else {
                averageFrameTime = frameTime;
            }

            LOGGER.debug("Frame {} ended (elapsed: {}ms)", frameCount, String.format("%.2f", frameTime));
        } finally {
            frameLock.unlock();
        }
    }

    private void processFallback() {
        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, inputFbo);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);
        GL30.glBlitFramebuffer(
            0, 0, renderWidth, renderHeight,
            0, 0, displayWidth, displayHeight,
            GL11.GL_COLOR_BUFFER_BIT,
            GL11.GL_LINEAR
        );
        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);
    }

    public void present() {
        if (!initialized) return;

        frameLock.lock();
        try {
            if (zeroCopyEnabled) {
                long waitValue = semaphoreValue.get();
                boolean success = interop.waitSemaphore(waitValue, outputTexture, SEMAPHORE_TIMEOUT_NS);

                if (!success) {
                    LOGGER.warn("Semaphore wait timed out, using direct blit");
                }

                blitOutputToScreen();
            }

            LOGGER.debug("Frame {} presented", frameCount);
        } finally {
            frameLock.unlock();
        }
    }

    private void blitOutputToScreen() {
        if (outputTexture <= 0) {
            LOGGER.warn("Output texture not available, skipping blit to screen");
            return;
        }

        // Lazily create cached blit FBO
        if (cachedBlitFbo < 0) {
            cachedBlitFbo = GL30.glGenFramebuffers();
        }

        int savedReadFbo = GL11.glGetInteger(GL30.GL_READ_FRAMEBUFFER_BINDING);
        int savedDrawFbo = GL11.glGetInteger(GL30.GL_DRAW_FRAMEBUFFER_BINDING);

        try {
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, cachedBlitFbo);
            GL30.glFramebufferTexture2D(GL30.GL_READ_FRAMEBUFFER, GL30.GL_COLOR_ATTACHMENT0,
                GL11.GL_TEXTURE_2D, outputTexture, 0);

            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);

            GL30.glBlitFramebuffer(
                0, 0, displayWidth, displayHeight,
                0, 0, displayWidth, displayHeight,
                GL11.GL_COLOR_BUFFER_BIT,
                GL11.GL_LINEAR
            );
        } finally {
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, savedReadFbo);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, savedDrawFbo);
        }
    }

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

    public boolean updateResolution(int newRenderW, int newRenderH, int newDisplayW, int newDisplayH) {
        if (newRenderW == renderWidth && newRenderH == renderHeight &&
            newDisplayW == displayWidth && newDisplayH == displayHeight) {
            return true;
        }

        LOGGER.info("Updating resolution: {}x{} -> {}x{}", newRenderW, newRenderH, newDisplayW, newDisplayH);

        frameLock.lock();
        try {
            cleanupTextures();

            renderWidth = newRenderW;
            renderHeight = newRenderH;
            displayWidth = newDisplayW;
            displayHeight = newDisplayH;

            if (!createSharedTextures()) {
                LOGGER.error("Failed to recreate shared textures after resolution update");
                return false;
            }

            interop.setSharedTextures(inputTexture, outputTexture, vkInputImage, vkOutputImage);

            LOGGER.info("Resolution updated successfully");
            return true;
        } finally {
            frameLock.unlock();
        }
    }

    public void setSharpness(float sharpness) {
        if (!initialized) {
            LOGGER.warn("setSharpness called before initialization");
            return;
        }
        this.sharpness = Math.max(0.0f, Math.min(1.0f, sharpness));
        FSR3Native.setSharpnessForContext(0L, this.sharpness);
    }

    public void setDeltaTime(float deltaTime) {
        this.deltaTime = Math.max(1.0f, Math.min(100.0f, deltaTime));
    }

    private void cleanupTextures() {
        if (inputFbo > 0) {
            GL30.glDeleteFramebuffers(inputFbo);
            inputFbo = 0;
        }

        if (inputTexture > 0) {
            GL11.glDeleteTextures(inputTexture);
            inputTexture = 0;
        }

        if (outputTexture > 0) {
            GL11.glDeleteTextures(outputTexture);
            outputTexture = 0;
        }

        if (depthTexture > 0) {
            GL11.glDeleteTextures(depthTexture);
            depthTexture = 0;
        }

        if (motionTexture > 0) {
            GL11.glDeleteTextures(motionTexture);
            motionTexture = 0;
        }

        vkInputImage = 0;
        vkOutputImage = 0;
        vkDepthImage = 0;
        vkMotionImage = 0;
    }

    public void cleanup() {
        LOGGER.info("Cleaning up ZeroCopyFrameSync...");

        frameLock.lock();
        try {
            cleanupTextures();

            // Clean up cached blit FBO
            if (cachedBlitFbo >= 0) {
                GL30.glDeleteFramebuffers(cachedBlitFbo);
                cachedBlitFbo = -1;
            }

            interop.cleanup();

            initialized = false;
            zeroCopyEnabled = false;
            frameCount = 0;
            semaphoreValue.set(0);

            LOGGER.info("ZeroCopyFrameSync cleaned up successfully");
        } finally {
            frameLock.unlock();
        }
    }

    public boolean isInitialized() {
        return initialized;
    }

    public boolean isZeroCopyEnabled() {
        return zeroCopyEnabled;
    }

    public int getInputTexture() {
        return inputTexture;
    }

    public int getOutputTexture() {
        return outputTexture;
    }

    public int getDepthTexture() {
        return depthTexture;
    }

    public int getMotionTexture() {
        return motionTexture;
    }

    public int getInputFbo() {
        return inputFbo;
    }

    public int getRenderWidth() {
        return renderWidth;
    }

    public int getRenderHeight() {
        return renderHeight;
    }

    public int getDisplayWidth() {
        return displayWidth;
    }

    public int getDisplayHeight() {
        return displayHeight;
    }

    public long getSemaphoreValue() {
        return semaphoreValue.get();
    }

    public int getFrameCount() {
        return frameCount;
    }

    public double getAverageFrameTime() {
        return averageFrameTime;
    }

    public float getSharpness() {
        return sharpness;
    }

    public float getDeltaTime() {
        return deltaTime;
    }

    public long getVkInputImage() {
        return vkInputImage;
    }

    public long getVkOutputImage() {
        return vkOutputImage;
    }

    public long getVkDepthImage() {
        return vkDepthImage;
    }

    public long getVkMotionImage() {
        return vkMotionImage;
    }
}
