package com.framegeneration.fsr3.nativeapi;

import com.framegeneration.fsr3.FSR3Native;
import com.framegeneration.fsr3.fsr4.FSR4Manager;
import com.framegeneration.fsr3.fsr4.FSR4Pipeline;

/**
 * FSR4 pipeline facade - extracted from FSR3Native.FSR4Facade.
 * Legacy operations delegate to {@link FSR4Pipeline}; complete-frame operations
 * use the matching FSR3Native facade directly.
 */
public final class NativeFSR4 {

    public boolean initializeSystem() {
        return FSR4Pipeline.initializeSystem();
    }

    public void cleanupSystem() {
        FSR4Pipeline.cleanupSystem();
    }

    public boolean isSupported() {
        return FSR4Pipeline.isSupported();
    }

    public boolean isAvailable() {
        return FSR4Pipeline.isAvailable();
    }

    public long initialize(int width, int height, boolean useVulkan) {
        return FSR4Pipeline.initialize(width, height, useVulkan);
    }

    public void cleanup() {
        FSR4Pipeline.cleanup();
    }

    public boolean executeAIUpscale(long colorTexture, long outputTexture,
                                    int srcWidth, int srcHeight,
                                    int dstWidth, int dstHeight) {
        return FSR4Pipeline.executeAIUpscale(colorTexture, outputTexture,
                                             srcWidth, srcHeight,
                                             dstWidth, dstHeight);
    }

    public boolean initializeZeroCopy(int renderWidth, int renderHeight, int displayWidth, int displayHeight) {
        return FSR3Native.FSR4Facade.initializeZeroCopy(renderWidth, renderHeight, displayWidth, displayHeight);
    }

    public boolean cleanupZeroCopy() {
        return FSR3Native.FSR4Facade.cleanupZeroCopy();
    }

    public boolean dispatchZeroCopy(FSR4Manager.FrameDescription description) {
        return FSR3Native.FSR4Facade.dispatchZeroCopy(description);
    }

    public boolean executeAIUpscale(FSR4Manager.FrameDescription description) {
        return FSR3Native.FSR4Facade.executeAIUpscale(description);
    }

    public long dispatchPipeline(long pipeline, long colorTexture, long outputTexture) {
        return FSR4Pipeline.dispatchPipeline(pipeline, colorTexture, outputTexture);
    }

    public long createLightweightNNPipeline(int srcWidth, int srcHeight, int dstWidth, int dstHeight) {
        return FSR4Pipeline.createLightweightNNPipeline(srcWidth, srcHeight, dstWidth, dstHeight);
    }

    public boolean dispatchLightweightNN(long pipeline, long colorTexture, long outputTexture) {
        return FSR4Pipeline.dispatchLightweightNN(pipeline, colorTexture, outputTexture);
    }

    public void destroyLightweightNNPipeline(long pipeline) {
        FSR4Pipeline.destroyLightweightNNPipeline(pipeline);
    }

    public long blendOutputs(long colorTexture, long outputTexture, float blendFactor) {
        return FSR4Pipeline.blendOutputs(colorTexture, outputTexture, blendFactor);
    }
}
