package com.framegeneration.fsr3.nativeapi;

import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.framegen.FrameGenerator;

import org.jetbrains.annotations.NotNull;

/**
 * Frame generation facade - extracted from FSR3Native.FrameGenFacade.
 * Delegates to {@link FrameGenerator} for all operations.
 */
public final class NativeFrameGen {

    public boolean initialize(int renderWidth, int renderHeight, int displayWidth, int displayHeight) {
        if (renderWidth <= 0 || renderHeight <= 0 || displayWidth <= 0 || displayHeight <= 0) {
            FSR3Logger.error("[FrameGenFacade] Invalid dimensions");
            return false;
        }
        return FrameGenerator.initialize(renderWidth, renderHeight, displayWidth, displayHeight);
    }

    public int initializeSimple(int width, int height) {
        if (width <= 0 || height <= 0) {
            FSR3Logger.error("[FrameGenFacade] Invalid dimensions");
            return 0;
        }
        return FrameGenerator.initializeSimple(width, height);
    }

    public void cleanup() {
        FrameGenerator.cleanup();
    }

    public void setEnabled(boolean enabled) {
        FrameGenerator.setEnabled(enabled);
    }

    public boolean isEnabled() {
        return FrameGenerator.isEnabled();
    }

    public void setInterpolationRatio(int ratio) {
        if (ratio < 1 || ratio > 10) {
            FSR3Logger.warn("[FrameGenFacade] Interpolation ratio {} out of typical range [1, 10]", ratio);
        }
        FrameGenerator.setInterpolationRatio(ratio);
    }

    public int getInterpolationRatio() {
        return FrameGenerator.getInterpolationRatio();
    }

    public boolean isSupported() {
        return FrameGenerator.isSupported();
    }

    public boolean isFallbackActive() {
        return FrameGenerator.isFallbackActive();
    }

    public String getFallbackReason() {
        return FrameGenerator.getFallbackReason();
    }

    public long generateFrame(long currFrame, long prevFrame, long depthFrame) {
        if (currFrame == 0 || prevFrame == 0) {
            FSR3Logger.error("[FrameGenFacade] generateFrame called with null frame handles");
            return 0;
        }
        return FrameGenerator.generateFrame(currFrame, prevFrame, depthFrame);
    }

    public void beginTiming() {
        FrameGenerator.beginTiming();
    }

    public void endTiming() {
        FrameGenerator.endTiming();
    }

    @NotNull
    public float[] getStats() {
        float[] stats = FrameGenerator.getStats();
        return stats != null ? stats : new float[0];
    }
}
