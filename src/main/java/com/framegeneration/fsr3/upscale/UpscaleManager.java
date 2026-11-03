package com.framegeneration.fsr3.upscale;

import java.nio.FloatBuffer;
import java.util.concurrent.atomic.AtomicBoolean;
import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Native;

/**
 * @brief UpscaleManager - manager for framegeneration
 * @details Provides functionality for the UpscaleManager module.
 */
public class UpscaleManager {
    private static final AtomicBoolean initialized = new AtomicBoolean(false);
    private static volatile float sharpness = 0.2f;

    public static boolean upscale(long colorTex, long depthTex, long motionTex, long outputTex,
                                  float jitterX, float jitterY, float sharpness) {
        try {
            return FSR3Native.nativeUpscale(colorTex, depthTex, motionTex, outputTex,
                                            jitterX, jitterY, sharpness);
        } catch (Exception e) {
            FSR3Logger.error("[UpscaleManager] Upscale failed", e);
            return false;
        }
    }

    public static boolean dispatch(long contextHandle, long colorTexture, long depthTexture,
                                   long motionVectorTexture, long outputTexture) {
        try {
            return FSR3Native.dispatchFSR3(contextHandle, colorTexture, depthTexture,
                                            motionVectorTexture, outputTexture);
        } catch (Exception e) {
            FSR3Logger.error("[UpscaleManager] Dispatch failed", e);
            return false;
        }
    }

    public static boolean dispatchWithReactive(long contextHandle, long colorTexture,
                                               long depthTexture, long motionVectorTexture,
                                               long reactiveMask, long outputTexture) {
        try {
            return FSR3Native.dispatchFSR3WithReactive(contextHandle, colorTexture,
                                                        depthTexture, motionVectorTexture,
                                                        reactiveMask, outputTexture);
        } catch (Exception e) {
            FSR3Logger.error("[UpscaleManager] Dispatch with reactive failed", e);
            return false;
        }
    }

    public static boolean dispatchUpscale(long colorTexture, long depthTexture, long motionTexture,
                                         long outputTexture, float jitterX, float jitterY, int frameId) {
        try {
            return FSR3Native.dispatchUpscale(colorTexture, depthTexture, motionTexture,
                                               outputTexture, jitterX, jitterY, frameId);
        } catch (Exception e) {
            FSR3Logger.error("[UpscaleManager] Dispatch upscale failed", e);
            return false;
        }
    }

    public static boolean dispatchUpscaleWithParams(long colorTexture, long outputTexture,
                                                    int srcWidth, int srcHeight,
                                                    int dstWidth, int dstHeight) {
        try {
            return FSR3Native.dispatchFSR3UpscaleWithParams(colorTexture, outputTexture,
                                                            srcWidth, srcHeight,
                                                            dstWidth, dstHeight);
        } catch (Exception e) {
            FSR3Logger.error("[UpscaleManager] Dispatch upscale with params failed", e);
            return false;
        }
    }

    public static boolean dispatchUpscaleComplete(long colorTexture, long depthTexture,
                                                   long motionTexture, long outputTexture,
                                                   int srcWidth, int srcHeight,
                                                   int dstWidth, int dstHeight,
                                                   float jitterX, float jitterY,
                                                   FloatBuffer currentView, FloatBuffer currentProj,
                                                   FloatBuffer previousView, FloatBuffer previousProj) {
        try {
            return FSR3Native.dispatchFSR3UpscaleCompleteWithMatrices(colorTexture, depthTexture,
                                                                      motionTexture, outputTexture,
                                                                      srcWidth, srcHeight,
                                                                      dstWidth, dstHeight,
                                                                      jitterX, jitterY,
                                                                      currentView, currentProj,
                                                                      previousView, previousProj);
        } catch (Exception e) {
            FSR3Logger.error("[UpscaleManager] Dispatch upscale complete with matrices failed", e);
            return false;
        }
    }

    public static boolean dispatchUpscaleComplete() {
        try {
            return FSR3Native.dispatchFSR3UpscaleComplete();
        } catch (Exception e) {
            FSR3Logger.error("[UpscaleManager] Dispatch upscale complete failed", e);
            return false;
        }
    }

    public static boolean dispatchFSR3Upscale(long colorTex, long depthTex, long motionTex, long outputTex) {
        try {
            return FSR3Native.dispatchFSR3Upscale(colorTex, depthTex, motionTex, outputTex);
        } catch (Exception e) {
            FSR3Logger.error("[UpscaleManager] FSR3 upscale dispatch failed", e);
            return false;
        }
    }

    public static boolean initializeReactiveMaskSystem(int width, int height) {
        try {
            boolean result = FSR3Native.initializeReactiveMaskSystem(width, height);
            if (result) {
                initialized.set(true);
                FSR3Logger.info("[UpscaleManager] Reactive mask system initialized: {}x{}", width, height);
            }
            return result;
        } catch (Exception e) {
            FSR3Logger.error("[UpscaleManager] Failed to initialize reactive mask system", e);
            return false;
        }
    }

    public static void setReactiveMaskThresholds(float high, float low) {
        try {
            FSR3Native.setReactiveMaskThresholds(high, low);
            FSR3Logger.debug("[UpscaleManager] Reactive mask thresholds set: high={}, low={}", high, low);
        } catch (Exception e) {
            FSR3Logger.error("[UpscaleManager] Failed to set reactive mask thresholds", e);
        }
    }

    public static void clearReactiveMask() {
        try {
            FSR3Native.clearReactiveMask();
        } catch (Exception e) {
            FSR3Logger.error("[UpscaleManager] Failed to clear reactive mask", e);
        }
    }

    public static void setReactiveMaskVisualization(boolean enabled) {
        try {
            FSR3Native.setReactiveMaskVisualization(enabled);
        } catch (Exception e) {
            FSR3Logger.error("[UpscaleManager] Failed to set reactive mask visualization", e);
        }
    }

    public static void setSharpnessZeroCopy(float sharpness) {
        try {
            FSR3Native.setFSR3SharpnessZeroCopy(sharpness);
            UpscaleManager.sharpness = sharpness;
        } catch (Exception e) {
            FSR3Logger.error("[UpscaleManager] Failed to set sharpness (zero copy)", e);
        }
    }

    public static float getSharpness() {
        return sharpness;
    }

    public static boolean isInitialized() {
        return initialized.get();
    }

    public static boolean isSupported() {
        try {
            return FSR3Native.isUpscaleSupported();
        } catch (Exception e) {
            FSR3Logger.error("[UpscaleManager] Failed to check upscale support", e);
            return false;
        }
    }

    public static void cleanupHistorySystem() {
        try {
            FSR3Native.cleanupFSR3HistorySystem();
            FSR3Logger.info("[UpscaleManager] History system cleaned up");
        } catch (Exception e) {
            FSR3Logger.error("[UpscaleManager] Failed to cleanup history system", e);
        }
    }

    public static void cleanupReactiveMask() {
        try {
            FSR3Native.cleanupReactiveMaskSystem();
            FSR3Logger.info("[UpscaleManager] Reactive mask cleaned up");
        } catch (Exception e) {
            FSR3Logger.error("[UpscaleManager] Failed to cleanup reactive mask", e);
        }
    }
}
