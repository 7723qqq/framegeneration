package com.framegeneration.fsr3.nativeapi;

import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.upscale.UpscaleManager;

/**
 * Upscale facade - extracted from FSR3Native.UpscaleFacade.
 * Delegates to {@link UpscaleManager} for all operations.
 */
public final class NativeUpscale {

    public boolean upscale(long colorTex, long depthTex, long motionTex, long outputTex,
                           float jitterX, float jitterY, float sharpness) {
        if (colorTex == 0 || depthTex == 0 || outputTex == 0) {
            FSR3Logger.error("[UpscaleFacade] upscale called with null texture handles");
            return false;
        }
        return UpscaleManager.upscale(colorTex, depthTex, motionTex, outputTex,
                                       jitterX, jitterY, sharpness);
    }

    public boolean dispatch(long contextHandle, long colorTexture, long depthTexture,
                            long motionVectorTexture, long outputTexture) {
        if (contextHandle == 0 || colorTexture == 0 || depthTexture == 0 || outputTexture == 0) {
            FSR3Logger.error("[UpscaleFacade] dispatch called with null handles");
            return false;
        }
        return UpscaleManager.dispatch(contextHandle, colorTexture, depthTexture,
                                       motionVectorTexture, outputTexture);
    }

    public boolean dispatchWithReactive(long contextHandle, long colorTexture,
                                        long depthTexture, long motionVectorTexture,
                                        long reactiveMask, long outputTexture) {
        if (contextHandle == 0 || colorTexture == 0 || outputTexture == 0) {
            FSR3Logger.error("[UpscaleFacade] dispatchWithReactive called with null handles");
            return false;
        }
        return UpscaleManager.dispatchWithReactive(contextHandle, colorTexture,
                                                   depthTexture, motionVectorTexture,
                                                   reactiveMask, outputTexture);
    }

    public boolean initializeReactiveMaskSystem(int width, int height) {
        if (width <= 0 || height <= 0) {
            FSR3Logger.error("[UpscaleFacade] Invalid reactive mask dimensions");
            return false;
        }
        return UpscaleManager.initializeReactiveMaskSystem(width, height);
    }

    public void setReactiveMaskThresholds(float high, float low) {
        UpscaleManager.setReactiveMaskThresholds(high, low);
    }

    public void clearReactiveMask() {
        UpscaleManager.clearReactiveMask();
    }

    public void setSharpnessZeroCopy(float sharpness) {
        if (sharpness < 0.0f || sharpness > 1.0f) {
            FSR3Logger.warn("[UpscaleFacade] Sharpness {} out of range", sharpness);
        }
        UpscaleManager.setSharpnessZeroCopy(Math.max(0.0f, Math.min(1.0f, sharpness)));
    }

    public float getSharpness() {
        return UpscaleManager.getSharpness();
    }

    public boolean isSupported() {
        return UpscaleManager.isSupported();
    }

    public void cleanupHistorySystem() {
        UpscaleManager.cleanupHistorySystem();
    }

    public void cleanupReactiveMask() {
        UpscaleManager.cleanupReactiveMask();
    }

    public boolean initializeReactiveMask(int width, int height) {
        return initializeReactiveMaskSystem(width, height);
    }
}
