package com.framegeneration.fsr3.nativeapi;

import com.framegeneration.fsr3.debug.DebugVisualization;

/**
 * Debug visualization facade - extracted from FSR3Native.DebugFacade.
 * Delegates to {@link DebugVisualization} for all operations.
 */
public final class NativeDebug {

    public boolean initialize(int width, int height) {
        return DebugVisualization.initialize(width, height);
    }

    public void cleanup() {
        DebugVisualization.cleanup();
    }

    public void setMotionVectorVisualization(boolean enabled) {
        DebugVisualization.setMotionVectorVisualization(enabled);
    }

    public void setDepthVisualization(boolean enabled) {
        DebugVisualization.setDepthVisualization(enabled);
    }

    public void setReactiveMaskVisualization(boolean enabled) {
        DebugVisualization.setReactiveMaskVisualization(enabled);
    }

    public void setPerformanceOverlay(boolean enabled) {
        DebugVisualization.setPerformanceOverlay(enabled);
    }

    public void setDebugMode(boolean enabled) {
        DebugVisualization.setDebugMode(enabled);
    }

    public void setFSR3Debug(boolean enabled) {
        DebugVisualization.setFSR3Debug(enabled);
    }

    public String getPerformanceStats() {
        return DebugVisualization.getPerformanceStats();
    }
}
