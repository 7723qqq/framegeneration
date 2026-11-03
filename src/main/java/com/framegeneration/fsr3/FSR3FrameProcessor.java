package com.framegeneration.fsr3;

import org.slf4j.Logger;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;
import com.mojang.logging.LogUtils;

/**
 * @brief FSR3FrameProcessor component for framegeneration
 * @details Provides functionality for the FSR3FrameProcessor module.
 */
public class FSR3FrameProcessor {
    private static final Logger LOGGER = LogUtils.getLogger();

    private static volatile FSR3FrameProcessor instance;
    private static final Object LOCK = new Object();

    private static final float DEFAULT_RENDER_SCALE = FSR3Constants.SCALE_ULTRA_QUALITY;
    private static final float DEFAULT_SHARPNESS = 0.2f;
    private static final int DEFAULT_WIDTH = FSR3Constants.DEFAULT_DISPLAY_WIDTH;
    private static final int DEFAULT_HEIGHT = FSR3Constants.DEFAULT_DISPLAY_HEIGHT;

    private FSR3Config.FSR3Quality qualityPreset = FSR3Config.FSR3Quality.QUALITY;
    private volatile float customRenderScale = DEFAULT_RENDER_SCALE;
    private volatile float sharpness = DEFAULT_SHARPNESS;
    private volatile boolean frameGenerationEnabled = false;

    private volatile int renderWidth = DEFAULT_WIDTH;
    private volatile int renderHeight = DEFAULT_HEIGHT;
    private volatile int outputWidth = DEFAULT_WIDTH;
    private volatile int outputHeight = DEFAULT_HEIGHT;

    private volatile long frameCount = 0;
    private volatile float lastFrameTime = 0.0f;
    private volatile float averageFrameTime = 0.0f;
    private volatile float totalTime = 0.0f;

    private FSR3FrameProcessor() {
        loadConfiguration();
    }

    public static FSR3FrameProcessor getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3FrameProcessor();
                }
            }
        }
        return instance;
    }

    private void loadConfiguration() {
        this.qualityPreset = FSR3Config.getQuality();
        this.customRenderScale = (float) FSR3Config.getRenderScale();
        this.sharpness = (float) FSR3Config.getSharpness();
        this.frameGenerationEnabled = FSR3Config.isFrameGenerationEnabled();

        LOGGER.info("FSR3 Frame Processor configuration loaded: quality={}, scale={}, sharpness={}, frameGen={}",
            qualityPreset.toString(), customRenderScale, sharpness, frameGenerationEnabled);
    }

    public void initialize(int outputW, int outputH) {
        this.outputWidth = outputW;
        this.outputHeight = outputH;

        calculateRenderResolution();

        LOGGER.info("FSR3 Frame Processor initialized: {}x{} -> {}x{}",
            renderWidth, renderHeight, outputWidth, outputHeight);
    }

    private void calculateRenderResolution() {
        float scale = qualityPreset.getRenderScale();

        renderWidth = (int) (outputWidth * scale);
        renderHeight = (int) (outputHeight * scale);

        renderWidth = Math.max(1, renderWidth);
        renderHeight = Math.max(1, renderHeight);
    }

    public boolean processFrame(int colorTexture, int depthTexture,
                                 int motionTexture, int reactiveTexture,
                                 int outputTexture) {
        long startTime = System.nanoTime();

        boolean success = false;
        try {
            success = FSR3Native.dispatchUpscale(
                colorTexture, depthTexture, motionTexture, outputTexture,
                0.0f, 0.0f, (int) frameCount
            );
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.error("processFrame: Native dispatch failed: {}", e.getMessage());
        }

        long endTime = System.nanoTime();
        lastFrameTime = (endTime - startTime) / 1_000_000.0f;
        totalTime += lastFrameTime;
        frameCount++;
        averageFrameTime = totalTime / frameCount;

        return success;
    }

    public void setQualityPreset(FSR3Config.FSR3Quality preset) {
        this.qualityPreset = preset;
        calculateRenderResolution();
        LOGGER.info("Quality preset changed to: {}", preset.toString());
    }

    public FSR3Config.FSR3Quality getQualityPreset() {
        return qualityPreset;
    }

    public void setCustomRenderScale(float scale) {
        this.customRenderScale = Math.max(0.33f, Math.min(1.0f, scale));
        calculateRenderResolution();
    }

    public void setSharpness(float sharpness) {
        this.sharpness = Math.max(0.0f, Math.min(1.0f, sharpness));
        try {
            FSR3Native.setSharpnessForContext(0L, this.sharpness);
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("setSharpness: Native call failed: {}", e.getMessage());
        }
    }

    public void setFrameGenerationEnabled(boolean enabled) {
        this.frameGenerationEnabled = enabled;
        try {
            FSR3Native.setFrameGenerationEnabled(enabled);
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("setFrameGenerationEnabled: Native call failed: {}", e.getMessage());
        }
    }

    public int getRenderWidth() {
        return renderWidth;
    }

    public int getRenderHeight() {
        return renderHeight;
    }

    public int getOutputWidth() {
        return outputWidth;
    }

    public int getOutputHeight() {
        return outputHeight;
    }

    public float getRenderScale() {
        return (float) renderWidth / outputWidth;
    }

    public float getSharpness() {
        return sharpness;
    }

    public boolean isFrameGenerationEnabled() {
        return frameGenerationEnabled;
    }

    public long getFrameCount() {
        return frameCount;
    }

    public float getLastFrameTime() {
        return lastFrameTime;
    }

    public float getAverageFrameTime() {
        return averageFrameTime;
    }

    public void resetHistory() {
        try {
            FSR3Native.resetHistory();
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("resetHistory: Native call failed: {}", e.getMessage());
        }
        frameCount = 0;
        totalTime = 0.0f;
        averageFrameTime = 0.0f;
        LOGGER.info("Frame processor history reset");
    }

    public void shutdown() {
        try {
            FSR3Native.cleanup();
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("shutdown: Native cleanup failed: {}", e.getMessage());
        }
        LOGGER.info("FSR3 Frame Processor shutdown");
    }
}
