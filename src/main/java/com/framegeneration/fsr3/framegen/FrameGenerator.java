package com.framegeneration.fsr3.framegen;

import java.util.concurrent.atomic.AtomicBoolean;
import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Native;

/**
 * @brief FrameGenerator component for framegeneration
 * @details Provides functionality for the FrameGenerator module.
 */
public class FrameGenerator {
    private static final AtomicBoolean frameGenEnabled = new AtomicBoolean(false);
    private static final AtomicBoolean initialized = new AtomicBoolean(false);
    private static volatile int interpolationRatio = 1;

    public static boolean initialize(int renderWidth, int renderHeight, int displayWidth, int displayHeight) {
        if (initialized.get()) {
            FSR3Logger.info("[FrameGenerator] Already initialized");
            return true;
        }

        try {
            boolean result = FSR3Native.initializeFrameGeneration(renderWidth, renderHeight,
                                                                    displayWidth, displayHeight);
            if (result) {
                initialized.set(true);
                FSR3Logger.info("[FrameGenerator] Initialized for {}x{} -> {}x{}",
                    renderWidth, renderHeight, displayWidth, displayHeight);
            } else {
                FSR3Logger.error("[FrameGenerator] Failed to initialize");
            }
            return result;
        } catch (Exception e) {
            FSR3Logger.error("[FrameGenerator] Exception during initialization", e);
            return false;
        }
    }

    public static int initializeSimple(int width, int height) {
        try {
            boolean result = FSR3Native.initializeFrameGenerationSimple(width, height);
            if (result) {
                initialized.set(true);
                FSR3Logger.info("[FrameGenerator] Simple initialization successful");
                return 1;
            }
            return 0;
        } catch (Exception e) {
            FSR3Logger.error("[FrameGenerator] Simple initialization failed", e);
            return 0;
        }
    }

    public static void cleanup() {
        if (!initialized.get()) {
            return;
        }

        try {
            FSR3Native.cleanupFrameGeneration();
            initialized.set(false);
            frameGenEnabled.set(false);
            interpolationRatio = 1;
            FSR3Logger.info("[FrameGenerator] Cleanup complete");
        } catch (Exception e) {
            FSR3Logger.error("[FrameGenerator] Exception during cleanup", e);
        }
    }

    public static void setEnabled(boolean enabled) {
        try {
            FSR3Native.setFrameGenerationEnabled(enabled);
            frameGenEnabled.set(enabled);
            FSR3Logger.info("[FrameGenerator] Frame generation {}", enabled ? "enabled" : "disabled");
        } catch (Exception e) {
            FSR3Logger.error("[FrameGenerator] Failed to set enabled state", e);
        }
    }

    public static boolean isEnabled() {
        return frameGenEnabled.get();
    }

    public static void setFrameGeneration(boolean enabled) {
        try {
            FSR3Native.setFrameGenerationEnabled(enabled);
            frameGenEnabled.set(enabled);
        } catch (Exception e) {
            FSR3Logger.error("[FrameGenerator] Failed to set frame generation", e);
        }
    }

    public static void setInterpolationRatio(int ratio) {
        if (ratio < 1 || ratio > 10) {
            FSR3Logger.warn("[FrameGenerator] Invalid interpolation ratio: {}, using 1", ratio);
            ratio = 1;
        }

        try {
            FSR3Native.setInterpolationRatio(ratio);
            interpolationRatio = ratio;
            FSR3Logger.info("[FrameGenerator] Interpolation ratio set to: {}", ratio);
        } catch (Exception e) {
            FSR3Logger.error("[FrameGenerator] Failed to set interpolation ratio", e);
        }
    }

    public static int getInterpolationRatio() {
        return interpolationRatio;
    }

    public static boolean isSupported() {
        try {
            return FSR3Native.isFrameGenerationSupported();
        } catch (Exception e) {
            FSR3Logger.error("[FrameGenerator] Failed to check support", e);
            return false;
        }
    }

    public static boolean isUpscaleSupported() {
        try {
            return FSR3Native.isUpscaleSupported();
        } catch (Exception e) {
            FSR3Logger.error("[FrameGenerator] Failed to check upscale support", e);
            return false;
        }
    }

    public static boolean isFallbackActive() {
        try {
            return FSR3Native.isFallbackActive();
        } catch (Exception e) {
            return false;
        }
    }

    public static String getFallbackReason() {
        try {
            return FSR3Native.getFallbackReason();
        } catch (Exception e) {
            return "Unknown";
        }
    }

    public static long generateFrame(long currFrame, long prevFrame, long depthFrame) {
        try {
            return FSR3Native.generateFrame(currFrame, prevFrame, depthFrame);
        } catch (Exception e) {
            FSR3Logger.error("[FrameGenerator] Frame generation failed", e);
            return 0;
        }
    }

    public static long generateInterpolatedFrame(int colorTex1, int colorTex2,
                                                  int depthTex1, int depthTex2,
                                                  int motionTex, float deltaTime) {
        try {
            float blendFactor = Math.max(0.0f, Math.min(1.0f, deltaTime / 16.667f));
            return FSR3Native.generateInterpolatedFrame(colorTex1, colorTex2, 0, 0, 0, 0, blendFactor);
        } catch (Exception e) {
            FSR3Logger.error("[FrameGenerator] Interpolated frame generation failed", e);
            return 0;
        }
    }

    public static int generateInterpolatedFrame(int colorTex1, int colorTex2, int outputTex,
                                               int width, int height, int frameIndex, float blendFactor) {
        try {
            return FSR3Native.generateInterpolatedFrame(colorTex1, colorTex2, outputTex,
                                                         width, height, frameIndex, blendFactor);
        } catch (Exception e) {
            FSR3Logger.error("[FrameGenerator] Interpolated frame generation with output failed", e);
            return 0;
        }
    }

    public static long generateInterpolatedFrameWithSize(int colorTex1, int colorTex2,
                                                          int depthTex1, int depthTex2,
                                                          int motionTex, int width, int height,
                                                          float deltaTime) {
        try {
            float blendFactor = Math.max(0.0f, Math.min(1.0f, deltaTime / 16.667f));
            return FSR3Native.generateInterpolatedFrameWithSize(colorTex1, colorTex2, 0,
                                                                  width, height, 0);
        } catch (Exception e) {
            FSR3Logger.error("[FrameGenerator] Sized interpolated frame generation failed", e);
            return 0;
        }
    }

    public static void beginTiming() {
        try {
            FSR3Native.beginFrameGenTiming();
        } catch (Exception e) {
            FSR3Logger.error("[FrameGenerator] Failed to begin timing", e);
        }
    }

    public static void endTiming() {
        try {
            FSR3Native.endFrameGenTiming();
        } catch (Exception e) {
            FSR3Logger.error("[FrameGenerator] Failed to end timing", e);
        }
    }

    public static float[] getStats() {
        try {
            return FSR3Native.getFrameGenStats();
        } catch (Exception e) {
            FSR3Logger.error("[FrameGenerator] Failed to get stats", e);
            return new float[0];
        }
    }

    public static void setMotionVectorVisualization(boolean enabled) {
        try {
            FSR3Native.setMotionVectorVisualization(enabled);
        } catch (Exception e) {
            FSR3Logger.error("[FrameGenerator] Failed to set MV visualization", e);
        }
    }

    public static boolean isInitialized() {
        return initialized.get();
    }
}
