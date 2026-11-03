package com.framegeneration.fsr3.debug;

import java.util.concurrent.atomic.AtomicBoolean;
import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Native;

/**
 * @brief DebugVisualization component for framegeneration
 * @details Provides functionality for the DebugVisualization module.
 */
public class DebugVisualization {
    private static final AtomicBoolean initialized = new AtomicBoolean(false);
    private static volatile boolean performanceOverlayEnabled = false;
    private static volatile int currentWidth = 0;
    private static volatile int currentHeight = 0;

    public static boolean initialize(int width, int height) {
        if (initialized.get()) {
            FSR3Logger.info("[DebugVisualization] Already initialized");
            return true;
        }

        try {
            boolean result = FSR3Native.initializeDebugVisualization(width, height);
            if (result) {
                initialized.set(true);
                currentWidth = width;
                currentHeight = height;
                FSR3Logger.info("[DebugVisualization] Initialized: {}x{}", width, height);
            }
            return result;
        } catch (Exception e) {
            FSR3Logger.error("[DebugVisualization] Failed to initialize", e);
            return false;
        }
    }

    public static void cleanup() {
        if (!initialized.get()) {
            return;
        }

        try {
            FSR3Native.cleanupDebugVisualization();
            initialized.set(false);
            performanceOverlayEnabled = false;
            currentWidth = 0;
            currentHeight = 0;
            FSR3Logger.info("[DebugVisualization] Cleanup complete");
        } catch (Exception e) {
            FSR3Logger.error("[DebugVisualization] Cleanup failed", e);
        }
    }

    public static void setMotionVectorVisualization(boolean enabled) {
        try {
            FSR3Native.setMotionVectorVisualization(enabled);
            FSR3Logger.debug("[DebugVisualization] Motion vector visualization: {}", enabled);
        } catch (Exception e) {
            FSR3Logger.error("[DebugVisualization] Failed to set MV visualization", e);
        }
    }

    public static void setDepthVisualization(boolean enabled) {
        try {
            FSR3Native.setDepthVisualization(enabled);
            FSR3Logger.debug("[DebugVisualization] Depth visualization: {}", enabled);
        } catch (Exception e) {
            FSR3Logger.error("[DebugVisualization] Failed to set depth visualization", e);
        }
    }

    public static void setReactiveMaskVisualization(boolean enabled) {
        try {
            FSR3Native.setReactiveMaskVisualization(enabled);
            FSR3Logger.debug("[DebugVisualization] Reactive mask visualization: {}", enabled);
        } catch (Exception e) {
            FSR3Logger.error("[DebugVisualization] Failed to set reactive mask visualization", e);
        }
    }

    public static void setPerformanceOverlay(boolean enabled) {
        try {
            FSR3Native.setPerformanceOverlay(enabled);
            performanceOverlayEnabled = enabled;
            FSR3Logger.debug("[DebugVisualization] Performance overlay: {}", enabled);
        } catch (Exception e) {
            FSR3Logger.error("[DebugVisualization] Failed to set performance overlay", e);
        }
    }

    public static boolean isPerformanceOverlayEnabled() {
        return performanceOverlayEnabled;
    }

    public static void setDebugMode(boolean enabled) {
        try {
            FSR3Native.setDebugMode(enabled);
            FSR3Logger.info("[DebugVisualization] Debug mode: {}", enabled);
        } catch (Exception e) {
            FSR3Logger.error("[DebugVisualization] Failed to set debug mode", e);
        }
    }

    public static void setFSR3Debug(boolean enabled) {
        try {
            FSR3Native.setFSR3Debug(enabled);
            FSR3Logger.info("[DebugVisualization] FSR3 debug: {}", enabled);
        } catch (Exception e) {
            FSR3Logger.error("[DebugVisualization] Failed to set FSR3 debug", e);
        }
    }

    public static String getPerformanceStats() {
        try {
            return FSR3Native.getPerformanceStats();
        } catch (Exception e) {
            FSR3Logger.error("[DebugVisualization] Failed to get performance stats", e);
            return "";
        }
    }

    public static boolean isInitialized() {
        return initialized.get();
    }

    public static int getCurrentWidth() {
        return currentWidth;
    }

    public static int getCurrentHeight() {
        return currentHeight;
    }
}
