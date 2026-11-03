package com.framegeneration.fsr3.reactive;

import java.nio.ByteBuffer;
import org.joml.Matrix4f;
import org.lwjgl.opengl.GL32C;
import com.framegeneration.fsr3.FSR3Logger;

/**
 * @brief FSR3ReactiveMaskRenderer component for framegeneration
 * @details Provides functionality for the FSR3ReactiveMaskRenderer module.
 */
public class FSR3ReactiveMaskRenderer {

    private static volatile FSR3ReactiveMaskRenderer instance;
    private static final Object LOCK = new Object();

    private FSR3ReactiveMaskManager maskManager;
    private FSR3ReactiveMaskScanner scanner;
    private FSR3ReactiveMaskShader shader;

    private volatile boolean initialized = false;
    private int frameWidth = 0;
    private int frameHeight = 0;

    private int frameCounter = 0;
    private long lastFrameTime = 0;
    private float averageFrameTime = 0.0f;

    private boolean autoDetectEnabled = true;
    private float autoDetectThreshold = 0.95f;

    private int colorTextureId = 0;
    private int depthTextureId = 0;

    private boolean debugMode = false;

    public static FSR3ReactiveMaskRenderer getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3ReactiveMaskRenderer();
                }
            }
        }
        return instance;
    }

    protected FSR3ReactiveMaskRenderer() {
        maskManager = FSR3ReactiveMaskManager.getInstance();
        scanner = FSR3ReactiveMaskScanner.getInstance();
        shader = FSR3ReactiveMaskShader.getInstance();
    }

    public void initialize(int width, int height) {
        if (initialized && frameWidth == width && frameHeight == height) {
            return;
        }

        FSR3Logger.info("Initialized: {}x{}", width, height);

        this.frameWidth = width;
        this.frameHeight = height;

        maskManager.resize(width, height);
        scanner.initialize(width, height);
        shader.initialize();

        initialized = true;
        FSR3Logger.info("Initialized successfully");
    }

    public void beginFrame() {
        if (!initialized) return;

        frameCounter++;
        lastFrameTime = System.nanoTime();

        maskManager.beginFrame();
        scanner.clearFrame();

        if (debugMode && frameCounter % 60 == 0) {
            FSR3Logger.debug("Frame {}", frameCounter);
        }
    }

    public void endFrame() {
        if (!initialized) return;

        if (autoDetectEnabled && colorTextureId > 0) {
            performAutoDetection();
        }

        maskManager.endFrame();

        long frameTime = System.nanoTime() - lastFrameTime;
        averageFrameTime = averageFrameTime * 0.9f + (frameTime / 1_000_000.0f) * 0.1f;

        if (debugMode && frameCounter % 60 == 0) {
            FSR3Logger.debug("Frame {}, {}ms", frameCounter, String.format("%.2f", frameTime / 1_000_000.0f));
        }
    }

    public void setViewProjectionMatrix(Matrix4f viewProj) {
        if (!initialized) return;
        scanner.setViewProjectionMatrix(viewProj);
    }

    public void setColorTexture(int textureId) {
        this.colorTextureId = textureId;
    }

    public void setDepthTexture(int textureId) {
        this.depthTextureId = textureId;
    }

    public void markTransparentRegion(int x, int y, int width, int height) {
        if (!initialized) return;
        maskManager.markRegion(x, y, width, height, 1.0f);
    }

    public void markParticleRegion(int x, int y, int width, int height) {
        if (!initialized) return;
        maskManager.markRegion(x, y, width, height, 1.0f);
    }

    public void markUIRegion(int x, int y, int width, int height) {
        if (!initialized) return;
        maskManager.markRegion(x, y, width, height, 1.0f);
        scanner.registerUIElement("ui_element", x, y, width, height);
    }

    public void beginTransparentRendering() {
        if (!initialized) return;
        maskManager.beginRenderingTransparent();
        scanner.beginTransparentFrame();
    }

    public void endTransparentRendering() {
        if (!initialized) return;
        maskManager.endRenderingTransparent();
        scanner.endTransparentFrame();
    }

    public void beginParticleRendering() {
        if (!initialized) return;
        maskManager.beginRenderingParticles();
        scanner.beginParticleFrame();
    }

    public void endParticleRendering() {
        if (!initialized) return;
        maskManager.endRenderingParticles();
        scanner.endParticleFrame();
    }

    public void beginUIRendering() {
        if (!initialized) return;
        maskManager.beginRenderingUI();
    }

    public void endUIRendering() {
        if (!initialized) return;
        maskManager.endRenderingUI();
    }

    private void performAutoDetection() {
        if (colorTextureId <= 0) return;

        maskManager.markWithAlphaDetection(colorTextureId, autoDetectThreshold);
    }

    public void generateMaskFromTextures(int colorTexture, int depthTexture, int motionVectorTexture) {
        if (!initialized) return;

        FSR3ReactiveMask reactiveMask = FSR3ReactiveMask.getInstance();
        if (reactiveMask != null && reactiveMask.isInitialized()) {
            reactiveMask.generateFromDepthAndColor(colorTexture, depthTexture, motionVectorTexture);
        }
    }

    public int getReactiveMaskTexture() {
        if (!initialized) return 0;
        return maskManager.getReactiveMaskTextureId();
    }

    public ByteBuffer getMaskData() {
        if (!initialized) return null;
        return maskManager.readMaskData();
    }

    public float getMaskCoverage() {
        if (!initialized) return 0.0f;
        return maskManager.calculateMaskCoverage();
    }

    public void setAutoDetectionEnabled(boolean enabled) {
        this.autoDetectEnabled = enabled;
        FSR3Logger.info("Auto detection: {}", enabled ? "enabled" : "disabled");
    }

    public void setAutoDetectionThreshold(float threshold) {
        this.autoDetectThreshold = Math.max(0.0f, Math.min(1.0f, threshold));
        FSR3Logger.info("Auto detection threshold: {}", autoDetectThreshold);
    }

    public void setDebugMode(boolean enabled) {
        this.debugMode = enabled;
        maskManager.setDebugVisualization(enabled);
        FSR3Logger.info("Debug mode: {}", enabled ? "enabled" : "disabled");
    }

    public boolean isInitialized() {
        return initialized;
    }

    public int getFrameWidth() {
        return frameWidth;
    }

    public int getFrameHeight() {
        return frameHeight;
    }

    public int getFrameCounter() {
        return frameCounter;
    }

    public float getAverageFrameTime() {
        return averageFrameTime;
    }

    public void resize(int width, int height) {
        if (width == frameWidth && height == frameHeight) {
            return;
        }

        FSR3Logger.info("Resized to: {}x{}", width, height);

        this.frameWidth = width;
        this.frameHeight = height;

        maskManager.resize(width, height);
        scanner.initialize(width, height);
    }

    public void printStatistics() {
        FSR3Logger.info("=== Reactive Mask Statistics ===");
        FSR3Logger.info("Resolution: {}x{}", frameWidth, frameHeight);
        FSR3Logger.info("Frame count: {}", frameCounter);
        FSR3Logger.info("Avg frame time: {}ms", String.format("%.2f", averageFrameTime));
        FSR3Logger.info("Auto detect: {}", autoDetectEnabled ? "enabled" : "disabled");
        FSR3Logger.info("Auto detect threshold: {}", autoDetectThreshold);

        maskManager.printStatistics();
        scanner.printStatistics();
    }

    public void cleanup() {
        FSR3Logger.info("Cleaning up...");

        if (maskManager != null) {
            maskManager.cleanup();
        }
        if (scanner != null) {
            scanner.cleanup();
        }
        if (shader != null) {
            shader.cleanup();
        }

        initialized = false;
        frameWidth = 0;
        frameHeight = 0;
        frameCounter = 0;
        colorTextureId = 0;
        depthTextureId = 0;

        if (instance != null) {
            instance = null;
        }
    }

    public void validateMask() {
        if (!initialized) return;

        int maskTexture = maskManager.getReactiveMaskTextureId();
        if (maskTexture <= 0) {
            FSR3Logger.warn("Mask texture is invalid or not created");
            return;
        }

        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, maskTexture);
        java.nio.IntBuffer params = java.nio.ByteBuffer.allocateDirect(4).order(java.nio.ByteOrder.nativeOrder()).asIntBuffer();
        GL32C.glGetTexLevelParameteriv(GL32C.GL_TEXTURE_2D, 0, GL32C.GL_TEXTURE_WIDTH, params);
        int width = params.get(0);
        params.clear();
        GL32C.glGetTexLevelParameteriv(GL32C.GL_TEXTURE_2D, 0, GL32C.GL_TEXTURE_HEIGHT, params);
        int height = params.get(0);
        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, 0);

        if (width != frameWidth || height != frameHeight) {
            FSR3Logger.warn("Mask size mismatch: {}x{} vs {}x{}", width, height, frameWidth, frameHeight);
        }
    }
}
