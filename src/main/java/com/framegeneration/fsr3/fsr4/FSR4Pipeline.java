package com.framegeneration.fsr3.fsr4;

import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicLong;
import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Native;

/**
 * @brief FSR4Pipeline component for framegeneration
 * @details Provides functionality for the FSR4Pipeline module.
 */
public class FSR4Pipeline {
    private static final AtomicBoolean systemInitialized = new AtomicBoolean(false);
    private static final AtomicLong currentPipeline = new AtomicLong(0);
    private static volatile int initializedWidth = 0;
    private static volatile int initializedHeight = 0;

    public static boolean initializeSystem() {
        if (systemInitialized.get()) {
            FSR3Logger.info("[FSR4Pipeline] System already initialized");
            return true;
        }

        try {
            boolean result = FSR3Native.initializeFSR4System();
            if (result) {
                systemInitialized.set(true);
                FSR3Logger.info("[FSR4Pipeline] FSR4 system initialized");
            } else {
                FSR3Logger.error("[FSR4Pipeline] Failed to initialize FSR4 system");
            }
            return result;
        } catch (Exception e) {
            FSR3Logger.error("[FSR4Pipeline] Exception initializing FSR4 system", e);
            return false;
        }
    }

    public static void cleanupSystem() {
        if (!systemInitialized.get()) {
            return;
        }

        try {
            FSR3Native.cleanupFSR4System();
            systemInitialized.set(false);
            initializedWidth = 0;
            initializedHeight = 0;
            FSR3Logger.info("[FSR4Pipeline] FSR4 system cleanup complete");
        } catch (Exception e) {
            FSR3Logger.error("[FSR4Pipeline] Exception cleaning up FSR4 system", e);
        }
    }

    public static boolean isSupported() {
        try {
            return FSR3Native.isFSR4Supported();
        } catch (Exception e) {
            FSR3Logger.error("[FSR4Pipeline] Failed to check FSR4 support", e);
            return false;
        }
    }

    public static boolean isAvailable() {
        try {
            return FSR3Native.isFSR4Available();
        } catch (Exception e) {
            FSR3Logger.error("[FSR4Pipeline] Failed to check FSR4 availability", e);
            return false;
        }
    }

    public static long initialize(int width, int height, boolean useVulkan) {
        try {
            boolean initResult = FSR3Native.initializeFSR4(width, height, useVulkan);
            if (!initResult) {
                FSR3Logger.error("[FSR4Pipeline] Failed to initialize FSR4");
                return 0;
            }
            long handle = ((long) width << 32) | (long) height;
            currentPipeline.set(handle);
            initializedWidth = width;
            initializedHeight = height;
            FSR3Logger.info("[FSR4Pipeline] Initialized with handle: 0x{}", Long.toHexString(handle));
            return handle;
        } catch (Exception e) {
            FSR3Logger.error("[FSR4Pipeline] Exception initializing FSR4", e);
            return 0;
        }
    }

    public static void cleanup() {
        try {
            FSR3Native.cleanupFSR4();
            currentPipeline.set(0);
            initializedWidth = 0;
            initializedHeight = 0;
            FSR3Logger.info("[FSR4Pipeline] Cleanup complete");
        } catch (Exception e) {
            FSR3Logger.error("[FSR4Pipeline] Exception cleaning up", e);
        }
    }

    public static boolean executeAIUpscale(long colorTexture, long outputTexture,
                                           int srcWidth, int srcHeight,
                                           int dstWidth, int dstHeight) {
        // NOTE: delegate to the 8-arg overload. Routing through
        // FSR3Native.executeFSR4AIUpscale -> FSR3NativeCompat -> FSR4Facade
        // -> NativeFSR4 loops back into this method (infinite recursion).
        return executeAIUpscale(colorTexture, outputTexture,
                                srcWidth, srcHeight, dstWidth, dstHeight,
                                false, false);
    }

    public static boolean executeAIUpscale(long colorTexture, long outputTexture,
                                           int srcWidth, int srcHeight,
                                           int dstWidth, int dstHeight,
                                           boolean enableEdgeEnhancement,
                                           boolean enableColorCorrection) {
        try {
            FSR3Logger.debug("[FSR4Pipeline] AI upscale with edgeEnhancement={}, colorCorrection={}",
                             enableEdgeEnhancement, enableColorCorrection);
            return FSR3Native.nativeExecuteFSR4AIUpscale(colorTexture, outputTexture,
                                                         srcWidth, srcHeight,
                                                         dstWidth, dstHeight,
                                                         enableEdgeEnhancement,
                                                         enableColorCorrection);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[FSR4Pipeline] native FSR4 library not loaded", e);
            return false;
        } catch (Exception e) {
            FSR3Logger.error("[FSR4Pipeline] AI upscale failed", e);
            return false;
        }
    }

    public static boolean executeWithPipeline(long pipeline, long colorTexture,
                                               int width, int height, int format, int mode) {
        try {
            return FSR3Native.executeFSR4AIUpscaleWithPipeline(pipeline, colorTexture,
                                                                 width, height, format, mode);
        } catch (Exception e) {
            FSR3Logger.error("[FSR4Pipeline] Pipeline execution failed", e);
            return false;
        }
    }

    public static long dispatchPipeline(long pipeline, long colorTexture, long outputTexture) {
        try {
            return FSR3Native.dispatchFSR4Pipeline(pipeline, colorTexture, outputTexture);
        } catch (Exception e) {
            FSR3Logger.error("[FSR4Pipeline] Pipeline dispatch failed", e);
            return 0;
        }
    }

    public static long createLightweightNNPipeline(int srcWidth, int srcHeight,
                                                    int dstWidth, int dstHeight) {
        try {
            return FSR3Native.createLightweightNNPipeline(srcWidth, srcHeight, dstWidth, dstHeight);
        } catch (Exception e) {
            FSR3Logger.error("[FSR4Pipeline] Failed to create lightweight NN pipeline", e);
            return 0;
        }
    }

    public static boolean dispatchLightweightNN(long pipeline, long colorTexture, long outputTexture) {
        try {
            return FSR3Native.dispatchLightweightNN(pipeline, colorTexture, outputTexture);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[FSR4Pipeline] native FSR4 library not loaded", e);
            return false;
        } catch (Exception e) {
            FSR3Logger.error("[FSR4Pipeline] Lightweight NN dispatch failed", e);
            return false;
        }
    }

    public static boolean dispatchLightweightNN(long pipeline, long colorTexture, long outputTexture,
                                                boolean enableEdgeEnhancement,
                                                boolean enableColorCorrection) {
        try {
            FSR3Logger.debug("[FSR4Pipeline] Lightweight NN dispatch with edgeEnhancement={}, colorCorrection={}",
                             enableEdgeEnhancement, enableColorCorrection);
            return FSR3Native.dispatchLightweightNN(pipeline, colorTexture, outputTexture,
                                                    enableEdgeEnhancement, enableColorCorrection);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[FSR4Pipeline] native FSR4 library not loaded", e);
            return false;
        } catch (Exception e) {
            FSR3Logger.error("[FSR4Pipeline] Lightweight NN dispatch failed", e);
            return false;
        }
    }

    public static void destroyLightweightNNPipeline(long pipeline) {
        try {
            FSR3Native.destroyLightweightNNPipeline(pipeline);
            FSR3Logger.info("[FSR4Pipeline] Lightweight NN pipeline destroyed: {}", pipeline);
        } catch (Exception e) {
            FSR3Logger.error("[FSR4Pipeline] Failed to destroy pipeline", e);
        }
    }

    public static long blendOutputs(long colorTexture, long outputTexture, float blendFactor) {
        try {
            return FSR3Native.blendFSR4Outputs(colorTexture, outputTexture, blendFactor);
        } catch (Exception e) {
            FSR3Logger.error("[FSR4Pipeline] Blend outputs failed", e);
            return 0;
        }
    }

    public static boolean blendOutputsBoolean(long colorTexture, long outputTexture, float blendFactor) {
        try {
            return FSR3Native.blendFSR4OutputsBoolean(colorTexture, outputTexture, blendFactor);
        } catch (Exception e) {
            FSR3Logger.error("[FSR4Pipeline] Blend outputs boolean failed", e);
            return false;
        }
    }

    public static long getCurrentPipeline() {
        return currentPipeline.get();
    }

    public static boolean isSystemInitialized() {
        return systemInitialized.get();
    }

    public static int getInitializedWidth() {
        return initializedWidth;
    }

    public static int getInitializedHeight() {
        return initializedHeight;
    }
}
