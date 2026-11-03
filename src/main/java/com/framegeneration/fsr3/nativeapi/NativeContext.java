package com.framegeneration.fsr3.nativeapi;

import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.context.FSR3ContextManager;

import org.jetbrains.annotations.NotNull;

/**
 * FSR3 context management facade - extracted from FSR3Native.ContextFacade.
 * Delegates to {@link FSR3ContextManager} for all operations.
 */
public final class NativeContext {

    public long createContext(long vkInstance, long physicalDevice, long device,
                              int renderWidth, int renderHeight,
                              int displayWidth, int displayHeight,
                              boolean frameGenEnabled) {
        if (device == 0 || physicalDevice == 0) {
            FSR3Logger.error("[ContextFacade] Invalid Vulkan handles");
            return 0;
        }
        if (renderWidth <= 0 || renderHeight <= 0 || displayWidth <= 0 || displayHeight <= 0) {
            FSR3Logger.error("[ContextFacade] Invalid dimensions: {}x{} -> {}x{}",
                renderWidth, renderHeight, displayWidth, displayHeight);
            return 0;
        }
        return FSR3ContextManager.createContext(vkInstance, physicalDevice, device,
                                                 renderWidth, renderHeight,
                                                 displayWidth, displayHeight,
                                                 frameGenEnabled);
    }

    public void destroyContext() {
        FSR3ContextManager.destroyContext();
    }

    public void destroyContext(long handle) {
        if (handle == 0) {
            return;
        }
        FSR3ContextManager.destroyContext(handle);
    }

    public long getCurrentContext() {
        return FSR3ContextManager.getCurrentContext();
    }

    public boolean isContextInitialized() {
        return FSR3ContextManager.isContextInitialized();
    }

    public void updateContext(int frameIndex, float jitterX, float jitterY) {
        if (!isContextInitialized()) {
            FSR3Logger.warn("[ContextFacade] updateContext called but not initialized");
            return;
        }
        FSR3ContextManager.updateContext(frameIndex, jitterX, jitterY);
    }

    public void updateContext(long handle, int frameIndex, float jitterX, float jitterY) {
        if (handle == 0) {
            updateContext(frameIndex, jitterX, jitterY);
            return;
        }
        FSR3ContextManager.updateContext(frameIndex, jitterX, jitterY);
    }

    public float[] getJitterOffset(long handle, int frameIndex) {
        if (handle == 0) {
            return new float[]{0.0f, 0.0f};
        }
        float[] outXY = new float[2];
        boolean success = FSR3ContextManager.getJitterOffset(frameIndex, outXY);
        if (!success) {
            return new float[]{0.0f, 0.0f};
        }
        return outXY;
    }

    public void updateResolution(int renderWidth, int renderHeight, int displayWidth, int displayHeight) {
        if (renderWidth <= 0 || renderHeight <= 0 || displayWidth <= 0 || displayHeight <= 0) {
            FSR3Logger.error("[ContextFacade] Invalid resolution dimensions");
            return;
        }
        FSR3ContextManager.updateResolution(renderWidth, renderHeight, displayWidth, displayHeight);
    }

    public void setSharpness(float sharpness) {
        if (sharpness < 0.0f || sharpness > 1.0f) {
            FSR3Logger.warn("[ContextFacade] Sharpness {} out of range [0, 1]", sharpness);
        }
        FSR3ContextManager.setSharpness(Math.max(0.0f, Math.min(1.0f, sharpness)));
    }

    public float getSharpness() {
        return FSR3ContextManager.getSharpness();
    }

    public void resetHistory() {
        FSR3ContextManager.resetHistory();
    }

    public void shutdown() {
        FSR3ContextManager.shutdown();
    }

    public String getVersion() {
        return FSR3ContextManager.getVersion();
    }

    @NotNull
    public float[] getStats() {
        float[] stats = FSR3ContextManager.getStats();
        return stats != null ? stats : new float[0];
    }

    @NotNull
    public float[] getStats(long contextHandle) {
        float[] stats = FSR3ContextManager.getStats(contextHandle);
        return stats != null ? stats : new float[0];
    }
}
