package com.framegeneration.fsr3.reactive;

import java.nio.ByteBuffer;
import java.nio.FloatBuffer;
import java.util.List;
import java.util.concurrent.CopyOnWriteArrayList;
import org.lwjgl.BufferUtils;
import org.lwjgl.opengl.GL30;
import org.lwjgl.opengl.GL32C;
import com.framegeneration.fsr3.FSR3Logger;
import net.minecraft.client.Minecraft;

/**
 * @brief FSR3ReactiveMaskManager - manager for framegeneration
 * @details Provides functionality for the FSR3ReactiveMaskManager module.
 */
public class FSR3ReactiveMaskManager {

    private static final float MASK_VALUE_TRANSPARENT = 1.0f;
    private static final float MASK_VALUE_PARTICLE = 0.8f;
    private static final float MASK_VALUE_UI = 0.5f;

    private static volatile FSR3ReactiveMaskManager instance;
    private static final Object LOCK = new Object();

    private volatile int reactiveMaskTextureId = -1;
    private volatile int reactiveMaskWidth = 0;
    private volatile int reactiveMaskHeight = 0;

    private volatile int framebufferId = -1;

    private volatile float transparentThreshold = 0.95f;
    private volatile float particleThreshold = 0.9f;

    private volatile boolean debugVisualization = false;

    private volatile boolean isRenderingTransparent = false;
    private volatile boolean isRenderingParticles = false;
    private volatile boolean isRenderingUI = false;

    private volatile int savedFramebuffer = 0;
    private volatile int savedViewportX = 0;
    private volatile int savedViewportY = 0;
    private volatile int savedViewportWidth = 0;
    private volatile int savedViewportHeight = 0;

    private FSR3ReactiveMaskShader shaderManager;

    private volatile int frameCounter = 0;
    private volatile int markedPixelCount = 0;

    private volatile float currentMaskValue = 0.0f;

    private final List<MaskRegion> pendingMaskRegions = new CopyOnWriteArrayList<>();

    private volatile boolean autoDetectTransparency = true;
    private volatile float autoDetectAlphaThreshold = 0.95f;

    private volatile int colorTextureForAutoDetect = -1;

    private static class MaskRegion {
        final int x, y, width, height;
        final float maskValue;
        final MaskType type;

        MaskRegion(int x, int y, int width, int height, float maskValue, MaskType type) {
            this.x = x;
            this.y = y;
            this.width = width;
            this.height = height;
            this.maskValue = maskValue;
            this.type = type;
        }
    }

    private enum MaskType {
        TRANSPARENT,
        PARTICLE,
        UI,
        AUTO_DETECT
    }

    public static FSR3ReactiveMaskManager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3ReactiveMaskManager();
                }
            }
        }
        return instance;
    }

    protected FSR3ReactiveMaskManager() {
        shaderManager = FSR3ReactiveMaskShader.getInstance();
    }

    public void initialize() {
        FSR3Logger.info("Initializing Reactive Mask Manager...");

        Minecraft minecraft = Minecraft.getInstance();
        if (minecraft == null) {
            FSR3Logger.error("Minecraft instance is null");
            return;
        }

        reactiveMaskWidth = Minecraft.getInstance().getWindow().getWidth();
        reactiveMaskHeight = Minecraft.getInstance().getWindow().getHeight();

        createReactiveMaskTexture();
        createFramebuffer();

        shaderManager.initialize();

        FSR3Logger.info("Resolution: {}x{}", reactiveMaskWidth, reactiveMaskHeight);
        FSR3Logger.info("Format: R8_UNORM");
        FSR3Logger.info("TransparentThreshold: {}", transparentThreshold);
        FSR3Logger.info("ParticleThreshold: {}", particleThreshold);
        FSR3Logger.info("AutoDetect: {}", autoDetectTransparency);
    }

    private void createReactiveMaskTexture() {
        if (reactiveMaskTextureId >= 0) {
            int[] textures = new int[]{reactiveMaskTextureId};
            GL32C.glDeleteTextures(textures);
            reactiveMaskTextureId = -1;
        }

        int[] textures = new int[1];
        GL32C.glGenTextures(textures);
        reactiveMaskTextureId = textures[0];

        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, reactiveMaskTextureId);

        GL32C.glTexParameteri(GL32C.GL_TEXTURE_2D, GL32C.GL_TEXTURE_MIN_FILTER, GL32C.GL_LINEAR);
        GL32C.glTexParameteri(GL32C.GL_TEXTURE_2D, GL32C.GL_TEXTURE_MAG_FILTER, GL32C.GL_LINEAR);
        GL32C.glTexParameteri(GL32C.GL_TEXTURE_2D, GL32C.GL_TEXTURE_WRAP_S, GL32C.GL_CLAMP_TO_EDGE);
        GL32C.glTexParameteri(GL32C.GL_TEXTURE_2D, GL32C.GL_TEXTURE_WRAP_T, GL32C.GL_CLAMP_TO_EDGE);

        GL32C.glTexImage2D(
            GL32C.GL_TEXTURE_2D,
            0,
            GL32C.GL_R8,
            reactiveMaskWidth,
            reactiveMaskHeight,
            0,
            GL32C.GL_RED,
            GL32C.GL_UNSIGNED_BYTE,
            (java.nio.ByteBuffer) null
        );

        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, 0);

        FSR3Logger.info("Created texture, ID: {}", reactiveMaskTextureId);
    }

    private void createFramebuffer() {
        if (framebufferId >= 0) {
            int[] framebuffers = new int[]{framebufferId};
            GL32C.glDeleteFramebuffers(framebuffers);
            framebufferId = -1;
        }

        int[] framebuffers = new int[1];
        GL32C.glGenFramebuffers(framebuffers);
        framebufferId = framebuffers[0];

        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, framebufferId);

        GL32C.glFramebufferTexture2D(
            GL32C.GL_FRAMEBUFFER,
            GL32C.GL_COLOR_ATTACHMENT0,
            GL32C.GL_TEXTURE_2D,
            reactiveMaskTextureId,
            0
        );

        int status = GL32C.glCheckFramebufferStatus(GL32C.GL_FRAMEBUFFER);
        if (status != GL32C.GL_FRAMEBUFFER_COMPLETE) {
            FSR3Logger.error("Framebuffer incomplete, status: {}", status);
        } else {
            FSR3Logger.info("Framebuffer created, ID: {}", framebufferId);
        }

        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, 0);
    }

    public void clearMask() {
        if (framebufferId < 0) {
            markedPixelCount = 0;
            pendingMaskRegions.clear();
            return;
        }

        int[] currentFb = new int[1];
        GL32C.glGetIntegerv(GL32C.GL_FRAMEBUFFER_BINDING, currentFb);

        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, framebufferId);

        GL32C.glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        GL32C.glClear(GL32C.GL_COLOR_BUFFER_BIT);

        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, currentFb[0]);

        markedPixelCount = 0;
        pendingMaskRegions.clear();
    }

    public void beginFrame() {
        frameCounter++;
        clearMask();

        if (frameCounter % 60 == 0) {
            FSR3Logger.debug("Frame {} processed", frameCounter);
        }
    }

    public void endFrame() {
        if (autoDetectTransparency && colorTextureForAutoDetect > 0) {
            performAutoDetection();
        }

        if (debugVisualization && frameCounter % 30 == 0) {
            FSR3Logger.debug("Frame {} debug, marked pixels: {}", frameCounter, markedPixelCount);
        }
    }

    public void beginRenderingTransparent() {
        isRenderingTransparent = true;
        currentMaskValue = 1.0f;

        saveGLState();

        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, framebufferId);
        GL32C.glViewport(0, 0, reactiveMaskWidth, reactiveMaskHeight);

        GL32C.glEnable(GL32C.GL_BLEND);
        GL32C.glBlendFunc(GL32C.GL_ONE, GL32C.GL_ONE);

        shaderManager.bind();
        shaderManager.setUniforms(1.0f, true, false, false, reactiveMaskWidth, reactiveMaskHeight);

        FSR3Logger.debug("Begin transparent rendering, mask value = 1.0");
    }

    public void endRenderingTransparent() {
        isRenderingTransparent = false;
        currentMaskValue = 0.0f;

        shaderManager.unbind();

        restoreGLState();

        FSR3Logger.debug("End transparent rendering");
    }

    public void beginRenderingParticles() {
        isRenderingParticles = true;
        currentMaskValue = 1.0f;

        saveGLState();

        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, framebufferId);
        GL32C.glViewport(0, 0, reactiveMaskWidth, reactiveMaskHeight);

        GL32C.glEnable(GL32C.GL_BLEND);
        GL32C.glBlendFunc(GL32C.GL_ONE, GL32C.GL_ONE);

        shaderManager.bind();
        shaderManager.setUniforms(1.0f, false, true, false, reactiveMaskWidth, reactiveMaskHeight);

        FSR3Logger.debug("Begin particle rendering, mask value = 1.0");
    }

    public void endRenderingParticles() {
        isRenderingParticles = false;
        currentMaskValue = 0.0f;

        shaderManager.unbind();

        restoreGLState();

        FSR3Logger.debug("End particle rendering");
    }

    public void beginRenderingUI() {
        isRenderingUI = true;
        currentMaskValue = 1.0f;

        saveGLState();

        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, framebufferId);
        GL32C.glViewport(0, 0, reactiveMaskWidth, reactiveMaskHeight);

        GL32C.glEnable(GL32C.GL_BLEND);
        GL32C.glBlendFunc(GL32C.GL_ONE, GL32C.GL_ONE);

        shaderManager.bind();
        shaderManager.setUniforms(1.0f, false, false, true, reactiveMaskWidth, reactiveMaskHeight);

        FSR3Logger.debug("Begin UI rendering, mask value = 1.0");
    }

    public void endRenderingUI() {
        isRenderingUI = false;
        currentMaskValue = 0.0f;

        shaderManager.unbind();

        restoreGLState();

        FSR3Logger.debug("End UI rendering");
    }

    public void markRegion(int x, int y, int width, int height, float maskValue) {
        if (reactiveMaskTextureId < 0 || framebufferId < 0) {
            return;
        }

        saveGLState();

        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, framebufferId);
        GL32C.glViewport(0, 0, reactiveMaskWidth, reactiveMaskHeight);

        GL32C.glEnable(GL32C.GL_SCISSOR_TEST);
        GL32C.glScissor(x, reactiveMaskHeight - y - height, width, height);

        GL32C.glClearColor(maskValue, 0.0f, 0.0f, 1.0f);
        GL32C.glClear(GL32C.GL_COLOR_BUFFER_BIT);

        GL32C.glDisable(GL32C.GL_SCISSOR_TEST);

        restoreGLState();

        markedPixelCount += width * height;
    }

    public void markScreenSpaceQuad(float x0, float y0, float x1, float y1, float maskValue) {
        if (!shaderManager.isInitialized()) {
            return;
        }

        saveGLState();

        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, framebufferId);
        GL32C.glViewport(0, 0, reactiveMaskWidth, reactiveMaskHeight);

        GL32C.glEnable(GL32C.GL_BLEND);
        GL32C.glBlendFunc(GL32C.GL_ONE, GL32C.GL_ONE);

        shaderManager.bind();
        shaderManager.setUniforms(maskValue, false, false, false, reactiveMaskWidth, reactiveMaskHeight);

        shaderManager.drawFullscreenQuad();

        shaderManager.unbind();

        restoreGLState();
    }

    public void markWithAlphaDetection(int colorTextureId, float alphaThreshold) {
        if (colorTextureId <= 0 || !shaderManager.isInitialized()) {
            return;
        }

        saveGLState();

        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, framebufferId);
        GL32C.glViewport(0, 0, reactiveMaskWidth, reactiveMaskHeight);

        GL32C.glActiveTexture(GL32C.GL_TEXTURE0);
        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, colorTextureId);

        shaderManager.bind();
        shaderManager.setAlphaDetectionUniforms(colorTextureId, alphaThreshold, reactiveMaskWidth, reactiveMaskHeight);
        shaderManager.drawFullscreenQuad();
        shaderManager.unbind();

        restoreGLState();

        FSR3Logger.debug("Alpha detection completed, texture ID: {}, threshold: {}", colorTextureId, alphaThreshold);
    }

    public void setColorTextureForAutoDetect(int textureId) {
        if (textureId <= 0) {
            FSR3Logger.warn("setColorTextureForAutoDetect: invalid texture ID {}", textureId);
            return;
        }
        this.colorTextureForAutoDetect = textureId;
    }

    private void performAutoDetection() {
        if (colorTextureForAutoDetect <= 0) {
            return;
        }

        markWithAlphaDetection(colorTextureForAutoDetect, autoDetectAlphaThreshold);
    }

    public void detectAndMarkTransparentBlocks(int blockX, int blockY, int blockZ, float alpha) {
        if (alpha < transparentThreshold) {
            FSR3ReactiveMaskScanner scanner = FSR3ReactiveMaskScanner.getInstance();
            if (scanner != null) {
                scanner.registerTransparentBlock(blockX, blockY, blockZ, "transparent_block", alpha);
            }

            pendingMaskRegions.add(new MaskRegion(blockX, blockY, 16, 16, 1.0f - alpha, MaskType.TRANSPARENT));

            FSR3Logger.debug("Detected transparent block: ({}, {}, {}) alpha={}", blockX, blockY, blockZ, alpha);
        }
    }

    public void detectAndMarkParticle(double x, double y, double z, String particleType, float alpha, int age) {
        if (alpha < particleThreshold) {
            FSR3ReactiveMaskScanner scanner = FSR3ReactiveMaskScanner.getInstance();
            if (scanner != null) {
                scanner.registerParticle(x, y, z, particleType, alpha, age);
            }

            int screenX = (int) x;
            int screenY = (int) y;
            pendingMaskRegions.add(new MaskRegion(screenX, screenY, 4, 4, 1.0f, MaskType.PARTICLE));

            FSR3Logger.debug("Detected particle: {} at ({}, {}, {}) alpha={}", particleType, x, y, z, alpha);
        }
    }

    public void detectAndMarkEntity(int entityId, String entityType, float alpha, double x, double y, double z) {
        if (alpha < 0.95f) {
            FSR3ReactiveMaskScanner scanner = FSR3ReactiveMaskScanner.getInstance();
            if (scanner != null) {
                scanner.registerEntity(entityId, entityType, alpha, x, y, z);
            }

            int screenX = (int) x;
            int screenY = (int) y;
            pendingMaskRegions.add(new MaskRegion(screenX, screenY, 32, 32, 0.8f, MaskType.TRANSPARENT));

            FSR3Logger.debug("Detected entity: {} #{} at ({}, {}, {}) alpha={}", entityType, entityId, x, y, z, alpha);
        }
    }

    public void flushPendingMaskRegions() {
        for (MaskRegion region : pendingMaskRegions) {
            markRegion(region.x, region.y, region.width, region.height, region.maskValue);
        }
        pendingMaskRegions.clear();
    }

    private void saveGLState() {
        int[] fb = new int[1];
        GL32C.glGetIntegerv(GL32C.GL_FRAMEBUFFER_BINDING, fb);
        savedFramebuffer = fb[0];

        int[] viewport = new int[4];
        GL32C.glGetIntegerv(GL32C.GL_VIEWPORT, viewport);
        savedViewportX = viewport[0];
        savedViewportY = viewport[1];
        savedViewportWidth = viewport[2];
        savedViewportHeight = viewport[3];
    }

    private void restoreGLState() {
        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, savedFramebuffer);
        GL32C.glViewport(savedViewportX, savedViewportY, savedViewportWidth, savedViewportHeight);

        GL32C.glDisable(GL32C.GL_BLEND);
    }

    public void resize(int width, int height) {
        if (width == reactiveMaskWidth && height == reactiveMaskHeight) {
            return;
        }

        reactiveMaskWidth = width;
        reactiveMaskHeight = height;

        createReactiveMaskTexture();
        createFramebuffer();

        FSR3Logger.info("Resized reactive mask to: {}x{}", width, height);
    }

    public int getReactiveMaskTextureId() {
        return reactiveMaskTextureId;
    }

    public int getReactiveMaskWidth() {
        return reactiveMaskWidth;
    }

    public int getReactiveMaskHeight() {
        return reactiveMaskHeight;
    }

    public int getFramebufferId() {
        return framebufferId;
    }

    public void setDebugVisualization(boolean enabled) {
        this.debugVisualization = enabled;
        FSR3Logger.info("Debug visualization: {}", enabled ? "enabled" : "disabled");
    }

    public boolean isDebugVisualization() {
        return debugVisualization;
    }

    public void setTransparentThreshold(float threshold) {
        this.transparentThreshold = Math.max(0.0f, Math.min(1.0f, threshold));
        FSR3Logger.info("Transparent threshold: {}", this.transparentThreshold);
    }

    public float getTransparentThreshold() {
        return transparentThreshold;
    }

    public void setParticleThreshold(float threshold) {
        this.particleThreshold = Math.max(0.0f, Math.min(1.0f, threshold));
        FSR3Logger.info("Particle threshold: {}", this.particleThreshold);
    }

    public float getParticleThreshold() {
        return particleThreshold;
    }

    public void setAutoDetectTransparency(boolean enabled) {
        this.autoDetectTransparency = enabled;
        FSR3Logger.info("Auto-detect transparency: {}", enabled ? "enabled" : "disabled");
    }

    public boolean isAutoDetectTransparency() {
        return autoDetectTransparency;
    }

    public void setAutoDetectAlphaThreshold(float threshold) {
        this.autoDetectAlphaThreshold = Math.max(0.0f, Math.min(1.0f, threshold));
        FSR3Logger.info("Alpha detection threshold: {}", autoDetectAlphaThreshold);
    }

    public float getAutoDetectAlphaThreshold() {
        return autoDetectAlphaThreshold;
    }

    public boolean isRenderingTransparent() {
        return isRenderingTransparent;
    }

    public boolean isRenderingParticles() {
        return isRenderingParticles;
    }

    public boolean isRenderingUI() {
        return isRenderingUI;
    }

    public float getCurrentMaskValue() {
        return currentMaskValue;
    }

    public boolean isInitialized() {
        return reactiveMaskTextureId >= 0 && framebufferId >= 0;
    }

    public void cleanup() {
        FSR3Logger.info("Cleanup Reactive Mask Manager...");

        if (reactiveMaskTextureId >= 0) {
            int[] textures = new int[]{reactiveMaskTextureId};
            GL32C.glDeleteTextures(textures);
            reactiveMaskTextureId = -1;
        }

        if (framebufferId >= 0) {
            int[] framebuffers = new int[]{framebufferId};
            GL32C.glDeleteFramebuffers(framebuffers);
            framebufferId = -1;
        }

        reactiveMaskWidth = 0;
        reactiveMaskHeight = 0;
        debugVisualization = false;
        isRenderingTransparent = false;
        isRenderingParticles = false;
        isRenderingUI = false;
        frameCounter = 0;
        markedPixelCount = 0;
        pendingMaskRegions.clear();

        if (shaderManager != null) {
            shaderManager.cleanup();
        }

        if (instance != null) {
            instance = null;
        }
    }

    public void printStatistics() {
        FSR3Logger.info("Reactive mask statistics:");
        FSR3Logger.info("  Resolution: {}x{}", reactiveMaskWidth, reactiveMaskHeight);
        FSR3Logger.info("  Transparent threshold: {}", transparentThreshold);
        FSR3Logger.info("  Particle threshold: {}", particleThreshold);
        FSR3Logger.info("  Auto-detect: {}", autoDetectTransparency ? "enabled" : "disabled");
        FSR3Logger.info("  Debug visualization: {}", debugVisualization ? "enabled" : "disabled");
        FSR3Logger.info("  Frame counter: {}", frameCounter);
        FSR3Logger.info("  Marked pixels: {}", markedPixelCount);
        FSR3Logger.info("  Pending regions: {}", pendingMaskRegions.size());
    }

    public ByteBuffer readMaskData() {
        if (reactiveMaskTextureId < 0 || framebufferId < 0) {
            return null;
        }

        ByteBuffer buffer = BufferUtils.createByteBuffer(reactiveMaskWidth * reactiveMaskHeight);

        saveGLState();

        GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, framebufferId);
        GL32C.glReadPixels(0, 0, reactiveMaskWidth, reactiveMaskHeight,
                          GL32C.GL_RED, GL32C.GL_UNSIGNED_BYTE, buffer);

        restoreGLState();

        return buffer;
    }

    public float calculateMaskCoverage() {
        ByteBuffer maskData = readMaskData();
        if (maskData == null) {
            return 0.0f;
        }

        int markedCount = 0;
        int totalPixels = reactiveMaskWidth * reactiveMaskHeight;

        for (int i = 0; i < totalPixels; i++) {
            if ((maskData.get(i) & 0xFF) > 0) {
                markedCount++;
            }
        }

        return (float) markedCount / totalPixels;
    }

    public void notifyEntityRenderStart() {
        if (!isInitialized() || !autoDetectTransparency) {
            return;
        }
        isRenderingTransparent = true;
        currentMaskValue = MASK_VALUE_TRANSPARENT;
    }

    public void notifyEntityRenderEnd() {
        if (!isInitialized() || !autoDetectTransparency) {
            return;
        }
        isRenderingTransparent = false;
        currentMaskValue = 0.0f;
    }
}
