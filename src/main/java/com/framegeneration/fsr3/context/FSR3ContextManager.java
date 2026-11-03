package com.framegeneration.fsr3.context;

import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicLong;
import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Native;

/**
 * @brief FSR3ContextManager - manager for framegeneration
 * @details Provides functionality for the FSR3ContextManager module.
 */
public class FSR3ContextManager {
    private static final AtomicLong currentContextHandle = new AtomicLong(0);
    private static final AtomicBoolean contextInitialized = new AtomicBoolean(false);
    private static volatile int currentRenderWidth = 0;
    private static volatile int currentRenderHeight = 0;
    private static volatile int currentDisplayWidth = 0;
    private static volatile int currentDisplayHeight = 0;

    public static long createContext(long vkInstance, long physicalDevice, long device,
                                     int renderWidth, int renderHeight,
                                     int displayWidth, int displayHeight,
                                     boolean frameGenEnabled) {
        if (currentContextHandle.get() != 0) {
            FSR3Logger.warn("[FSR3ContextManager] Context already exists, destroying old context");
            destroyContext();
        }

        try {
            long handle = FSR3Native.createFSR3Context(
                vkInstance, physicalDevice, device,
                renderWidth, renderHeight,
                displayWidth, displayHeight,
                frameGenEnabled
            );

            if (handle != 0) {
                currentContextHandle.set(handle);
                contextInitialized.set(true);
                currentRenderWidth = renderWidth;
                currentRenderHeight = renderHeight;
                currentDisplayWidth = displayWidth;
                currentDisplayHeight = displayHeight;
                FSR3Logger.info("[FSR3ContextManager] Context created: {}", handle);
            } else {
                FSR3Logger.error("[FSR3ContextManager] Failed to create context");
            }

            return handle;
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Exception creating context", e);
            return 0;
        }
    }

    public static void destroyContext() {
        long handle = currentContextHandle.get();
        if (handle == 0) {
            FSR3Logger.info("[FSR3ContextManager] No context to destroy");
            return;
        }

        try {
            FSR3Native.destroyFSR3Context(handle);
            currentContextHandle.set(0);
            contextInitialized.set(false);
            FSR3Logger.info("[FSR3ContextManager] Context destroyed");
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Exception destroying context", e);
        }
    }

    public static void destroyContext(long handle) {
        try {
            FSR3Native.destroyFSR3Context(handle);
            if (currentContextHandle.get() == handle) {
                currentContextHandle.set(0);
                contextInitialized.set(false);
            }
            FSR3Logger.info("[FSR3ContextManager] Context destroyed: {}", handle);
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Exception destroying context", e);
        }
    }

    public static long getCurrentContext() {
        return currentContextHandle.get();
    }

    public static boolean isContextInitialized() {
        return contextInitialized.get() && FSR3Native.isInitialized();
    }

    public static void updateContext(int frameIndex, float jitterX, float jitterY) {
        long handle = currentContextHandle.get();
        if (handle == 0) {
            FSR3Logger.warn("[FSR3ContextManager] No context to update");
            return;
        }

        try {
            FSR3Native.updateFSR3Context(handle, frameIndex, jitterX, jitterY);
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Failed to update context", e);
        }
    }

    public static void updateResolution(int renderWidth, int renderHeight, int displayWidth, int displayHeight) {
        long handle = currentContextHandle.get();
        if (handle == 0) {
            FSR3Logger.warn("[FSR3ContextManager] No context to update resolution");
            return;
        }

        try {
            FSR3Native.updateFSR3ContextDimensions(handle, renderWidth, renderHeight, displayWidth, displayHeight);
            currentRenderWidth = renderWidth;
            currentRenderHeight = renderHeight;
            currentDisplayWidth = displayWidth;
            currentDisplayHeight = displayHeight;
            FSR3Logger.info("[FSR3ContextManager] Resolution updated: {}x{} -> {}x{}",
                renderWidth, renderHeight, displayWidth, displayHeight);
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Failed to update resolution", e);
        }
    }

    public static void updateContextDimensions(int renderWidth, int renderHeight, int displayWidth, int displayHeight) {
        long handle = currentContextHandle.get();
        if (handle == 0) {
            return;
        }

        try {
            FSR3Native.updateFSR3ContextDimensions(handle, renderWidth, renderHeight, displayWidth, displayHeight);
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Failed to update context dimensions", e);
        }
    }

    public static void setSharpness(float sharpness) {
        long handle = currentContextHandle.get();
        if (handle == 0) {
            FSR3Logger.warn("[FSR3ContextManager] No context to set sharpness");
            return;
        }

        try {
            FSR3Native.setSharpnessForContext(handle, sharpness);
            FSR3Logger.debug("[FSR3ContextManager] Sharpness set to: {}", sharpness);
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Failed to set sharpness", e);
        }
    }

    public static float getSharpness() {
        long handle = currentContextHandle.get();
        if (handle == 0) {
            return 0.0f;
        }

        try {
            return FSR3Native.getSharpness(handle);
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Failed to get sharpness", e);
            return 0.0f;
        }
    }

    public static boolean getJitterOffset(int frameIndex, float[] outXY) {
        long handle = currentContextHandle.get();
        if (handle == 0 || outXY == null || outXY.length < 2) {
            return false;
        }

        try {
            return FSR3Native.getJitterOffset(handle, frameIndex, outXY);
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Failed to get jitter offset", e);
            return false;
        }
    }

    public static void resetHistory() {
        try {
            FSR3Native.resetHistory();
            FSR3Logger.info("[FSR3ContextManager] History reset");
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Failed to reset history", e);
        }
    }

    public static void shutdown() {
        long handle = currentContextHandle.get();
        if (handle == 0) {
            return;
        }

        try {
            FSR3Native.destroyFSR3Context(handle);
            currentContextHandle.set(0);
            contextInitialized.set(false);
            FSR3Logger.info("[FSR3ContextManager] Shutdown complete");
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Shutdown failed", e);
        }
    }

    public static String getVersion() {
        try {
            return FSR3Native.getVersion();
        } catch (Exception e) {
            return "Unknown";
        }
    }

    public static String getFSR3Version() {
        try {
            return FSR3Native.getFSR3Version();
        } catch (Exception e) {
            return "Unknown";
        }
    }

    public static float[] getStats() {
        try {
            return FSR3Native.getStats();
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Failed to get stats", e);
            return new float[0];
        }
    }

    public static float[] getStats(long contextHandle) {
        try {
            return FSR3Native.getStats(contextHandle);
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Failed to get stats for context", e);
            return new float[0];
        }
    }

    public static int getCurrentRenderWidth() {
        return currentRenderWidth;
    }

    public static int getCurrentRenderHeight() {
        return currentRenderHeight;
    }

    public static int getCurrentDisplayWidth() {
        return currentDisplayWidth;
    }

    public static int getCurrentDisplayHeight() {
        return currentDisplayHeight;
    }

    public static void initialize(int renderWidth, int renderHeight, int displayWidth, int displayHeight,
                                   boolean enableFrameGen, boolean enableDebug) {
        try {
            long handle = FSR3Native.initialize(renderWidth, renderHeight, displayWidth, displayHeight,
                                                  enableFrameGen, enableDebug);
            if (handle != 0) {
                currentContextHandle.set(handle);
                contextInitialized.set(true);
                FSR3Logger.info("[FSR3ContextManager] Initialized with handle: {}", handle);
            }
        } catch (Exception e) {
            FSR3Logger.error("[FSR3ContextManager] Initialization failed", e);
        }
    }
}
