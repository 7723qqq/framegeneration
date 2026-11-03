package com.framegeneration.fsr3;

import com.framegeneration.config.FSR3Constants;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;

import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicLong;

public class FSR3FrameGeneration {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/FrameGeneration");

    private static volatile FSR3FrameGeneration instance;
    private static final Object LOCK = new Object();

    private volatile boolean enabled = false;
    private volatile boolean initialized = false;
    private final Object initLock = new Object();

    public enum FrameGenMode {
        OFF,
        AUTO,
        ALWAYS_ON
    }

    private volatile FrameGenMode mode = FrameGenMode.OFF;

    private volatile int targetFPS = 120;
    private volatile float minFrameTime = 1.0f / 60.0f;

    private final AtomicLong totalGeneratedFrames = new AtomicLong(0);
    private final AtomicInteger currentFrameIndex = new AtomicInteger(0);
    private volatile int previousColorTexture = 0;
    private volatile int previousDepthTexture = 0;
    private volatile int previousMotionTexture = 0;

    private volatile int interpolatedFrameTexture = 0;

    private volatile float lastGenerationTime = 0.0f;
    private volatile float averageGenerationTime = 0.0f;
    private final AtomicInteger generationCount = new AtomicInteger(0);

    private volatile float baseFPS = 0.0f;
    private volatile float effectiveFPS = 0.0f;

    private volatile int frameWidth = 0;
    private volatile int frameHeight = 0;

    public static FSR3FrameGeneration getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3FrameGeneration();
                }
            }
        }
        return instance;
    }

    private FSR3FrameGeneration() {
    }

    public boolean initialize(int width, int height) {
        synchronized (initLock) {
            if (initialized) {
                LOGGER.warn("Frame generation already initialized, skipping");
                return true;
            }

            LOGGER.info("Initializing FSR3 frame generation...");

            if (width <= 0 || height <= 0) {
                LOGGER.error("Invalid dimensions: {}x{}", width, height);
                return false;
            }

            this.frameWidth = width;
            this.frameHeight = height;

            if (!FSR3Native.isInitialized()) {
                LOGGER.error("FSR3Native not initialized, cannot initialize frame generation");
                return false;
            }

            try {
                boolean result = FSR3Native.initializeFrameGenerationSimple(width, height);
                if (!result) {
                    LOGGER.error("FSR3 frame generation initialization failed");
                    return false;
                }
            } catch (Throwable t) {
                LOGGER.error("FSR3 frame generation initialization exception: {}", t.getMessage());
                return false;
            }

            initialized = true;
            LOGGER.info("FSR3 frame generation initialized successfully ({}x{})", width, height);
            return true;
        }
    }

    public void enable() {
        if (!initialized) {
            LOGGER.warn("Frame generation not initialized, attempting auto-initialization");
            if (!initialize(frameWidth > 0 ? frameWidth : FSR3Manager.getDisplayWidthStatic(),
                           frameHeight > 0 ? frameHeight : FSR3Manager.getDisplayHeightStatic())) {
                LOGGER.error("Frame generation auto-initialization failed");
                return;
            }
        }

        this.enabled = true;
        this.mode = FrameGenMode.AUTO;
        LOGGER.info("Frame generation enabled, mode: {}", mode);
    }

    public void disable() {
        this.enabled = false;
        this.mode = FrameGenMode.OFF;
        LOGGER.info("Frame generation disabled");
    }

    public void setMode(FrameGenMode newMode) {
        this.mode = newMode;
        this.enabled = (newMode != FrameGenMode.OFF);
        LOGGER.info("Frame generation mode set: {}", mode);
    }

    public void setTargetFPS(int fps) {
        this.targetFPS = Math.max(30, Math.min(240, fps));
        this.minFrameTime = 1.0f / this.targetFPS;
    }

    public boolean shouldGenerateFrame(float deltaTime) {
        if (!enabled || !initialized) {
            return false;
        }

        if (mode == FrameGenMode.OFF) {
            return false;
        }

        if (mode == FrameGenMode.ALWAYS_ON) {
            return true;
        }

        if (mode == FrameGenMode.AUTO) {
            return deltaTime > minFrameTime * 0.5f;
        }

        return false;
    }

    public int generateInterpolatedFrame(
        int currentColor, int currentDepth, int currentMotion,
        int previousColor, int previousDepth, int previousMotion,
        float blendFactor
    ) {
        if (!enabled || !initialized) {
            return currentColor;
        }

        if (currentColor == 0) {
            LOGGER.warn("Invalid color texture, skipping frame generation");
            return 0;
        }

        long startTime = System.nanoTime();

        this.previousColorTexture = currentColor;
        this.previousDepthTexture = currentDepth;
        this.previousMotionTexture = currentMotion;

        if (FSR3Native.isInitialized()) {
            try {
                int displayWidth = FSR3Manager.getDisplayWidthStatic();
                int displayHeight = FSR3Manager.getDisplayHeightStatic();

                if (displayWidth <= 0 || displayHeight <= 0) {
                    LOGGER.warn("Invalid display dimensions: {}x{}", displayWidth, displayHeight);
                    return currentColor;
                }

                interpolatedFrameTexture = FSR3Native.generateInterpolatedFrame(
                    currentColor, previousColor,
                    interpolatedFrameTexture,
                    displayWidth,
                    displayHeight,
                    currentFrameIndex.get(),
                    blendFactor
                );

                if (interpolatedFrameTexture != 0) {
                    totalGeneratedFrames.incrementAndGet();
                    generationCount.incrementAndGet();
                }

            } catch (Exception e) {
                LOGGER.error("Frame generation dispatch error: {}", e.getMessage());
                return currentColor;
            }
        } else {
            LOGGER.warn("FSR3Native not initialized, returning current frame");
            return currentColor;
        }

        lastGenerationTime = (System.nanoTime() - startTime) / 1_000_000.0f;

        synchronized (initLock) {
            int count = generationCount.get();
            if (count > 0) {
                averageGenerationTime = (averageGenerationTime * (count - 1) + lastGenerationTime) 
                    / count;
            }
        }

        currentFrameIndex.incrementAndGet();

        return interpolatedFrameTexture != 0 ? interpolatedFrameTexture : currentColor;
    }

    public void updateFPSStats(float baseFps, float effectiveFps) {
        this.baseFPS = baseFps;
        this.effectiveFPS = effectiveFps;
    }

    public float getFrameRateMultiplier() {
        if (!enabled) {
            return 1.0f;
        }

        if (baseFPS <= 0) {
            return 1.0f;
        }

        return effectiveFPS / baseFPS;
    }

    public int getInterpolatedFrameTexture() {
        return interpolatedFrameTexture;
    }

    public boolean hasHistoryFrame() {
        return previousColorTexture != 0;
    }

    public boolean isEnabled() {
        return enabled;
    }

    public boolean isInitialized() {
        return initialized;
    }

    public FrameGenMode getMode() {
        return mode;
    }

    public int getTargetFPS() {
        return targetFPS;
    }

    public long getTotalGeneratedFrames() {
        return totalGeneratedFrames.get();
    }

    public float getLastGenerationTime() {
        return lastGenerationTime;
    }

    public float getAverageGenerationTime() {
        return averageGenerationTime;
    }

    public float getBaseFPS() {
        return baseFPS;
    }

    public float getEffectiveFPS() {
        return effectiveFPS;
    }

    public void cleanup() {
        synchronized (initLock) {
            previousColorTexture = 0;
            previousDepthTexture = 0;
            previousMotionTexture = 0;
            interpolatedFrameTexture = 0;

            if (initialized && FSR3Native.isInitialized()) {
                try {
                    FSR3Native.cleanupFrameGeneration();
                } catch (Exception e) {
                    LOGGER.warn("Frame generation cleanup error: {}", e.getMessage());
                }
            }

            initialized = false;
            enabled = false;
            totalGeneratedFrames.set(0);
            generationCount.set(0);
            currentFrameIndex.set(0);
            LOGGER.info("Frame generation cleanup complete");
        }
    }

    public void printDebugInfo() {
        LOGGER.info("Frame Generation Debug Info:");
        LOGGER.info("  - Initialized: {}", initialized);
        LOGGER.info("  - Enabled: {}", enabled);
        LOGGER.info("  - Mode: {}", mode);
        LOGGER.info("  - Target FPS: {} FPS", targetFPS);
        LOGGER.info("  - Total Generated Frames: {}", totalGeneratedFrames.get());
        LOGGER.info("  - Average Generation Time: {}ms", String.format("%.2f", averageGenerationTime));
        LOGGER.info("  - Frame Rate Multiplier: {}x", String.format("%.2f", getFrameRateMultiplier()));
    }
}
