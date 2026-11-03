package com.framegeneration.fsr3.ui;

import java.util.concurrent.atomic.AtomicBoolean;
import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Native;

/**
 * @brief UICompositor component for framegeneration
 * @details Provides functionality for the UICompositor module.
 */
public class UICompositor {
    private static final AtomicBoolean initialized = new AtomicBoolean(false);
    private static volatile float opacity = 1.0f;
    private static volatile boolean useAlphaBlend = false;
    private static volatile int currentWidth = 0;
    private static volatile int currentHeight = 0;

    public static boolean initialize(int width, int height) {
        if (initialized.get()) {
            FSR3Logger.info("[UICompositor] Already initialized");
            return true;
        }

        try {
            boolean result = FSR3Native.initializeUIComposite(width, height);
            if (result) {
                initialized.set(true);
                currentWidth = width;
                currentHeight = height;
                FSR3Logger.info("[UICompositor] Initialized for {}x{}", width, height);
            } else {
                FSR3Logger.error("[UICompositor] Failed to initialize");
            }
            return result;
        } catch (Exception e) {
            FSR3Logger.error("[UICompositor] Exception during initialization", e);
            return false;
        }
    }

    public static void cleanup() {
        if (!initialized.get()) {
            return;
        }

        try {
            FSR3Native.cleanupUIComposite();
            initialized.set(false);
            opacity = 1.0f;
            useAlphaBlend = false;
            currentWidth = 0;
            currentHeight = 0;
            FSR3Logger.info("[UICompositor] Cleanup complete");
        } catch (Exception e) {
            FSR3Logger.error("[UICompositor] Exception during cleanup", e);
        }
    }

    public static boolean composite(long sceneImage, long outputImage, int width, int height) {
        if (!initialized.get()) {
            FSR3Logger.warn("[UICompositor] Not initialized, cannot composite");
            return false;
        }

        try {
            return FSR3Native.compositeUI(sceneImage, outputImage, width, height);
        } catch (Exception e) {
            FSR3Logger.error("[UICompositor] Composite failed", e);
            return false;
        }
    }

    public static void setOpacity(float opacity) {
        if (opacity < 0.0f || opacity > 1.0f) {
            FSR3Logger.warn("[UICompositor] Invalid opacity: {}, clamping to [0, 1]", opacity);
            opacity = Math.max(0.0f, Math.min(1.0f, opacity));
        }

        try {
            FSR3Native.setUIOpacity(opacity);
            UICompositor.opacity = opacity;
            FSR3Logger.debug("[UICompositor] Opacity set to: {}", opacity);
        } catch (Exception e) {
            FSR3Logger.error("[UICompositor] Failed to set opacity", e);
        }
    }

    public static float getOpacity() {
        return opacity;
    }

    public static void setUseAlphaBlend(boolean enabled) {
        try {
            FSR3Native.setUseAlphaBlend(enabled);
            useAlphaBlend = enabled;
            FSR3Logger.debug("[UICompositor] Alpha blend: {}", enabled);
        } catch (Exception e) {
            FSR3Logger.error("[UICompositor] Failed to set alpha blend", e);
        }
    }

    public static boolean isUsingAlphaBlend() {
        return useAlphaBlend;
    }

    public static void clearBuffer() {
        if (!initialized.get()) {
            return;
        }

        try {
            FSR3Native.clearUIBuffer();
            FSR3Logger.debug("[UICompositor] UI buffer cleared");
        } catch (Exception e) {
            FSR3Logger.error("[UICompositor] Failed to clear buffer", e);
        }
    }

    public static void beginTiming() {
        if (!initialized.get()) {
            return;
        }

        try {
            FSR3Native.beginUITiming();
        } catch (Exception e) {
            FSR3Logger.error("[UICompositor] Failed to begin timing", e);
        }
    }

    public static void endTiming() {
        if (!initialized.get()) {
            return;
        }

        try {
            FSR3Native.endUITiming();
        } catch (Exception e) {
            FSR3Logger.error("[UICompositor] Failed to end timing", e);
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

    public static void updateSize(int width, int height) {
        if (width == currentWidth && height == currentHeight) {
            return;
        }

        try {
            FSR3Native.initializeUIComposite(width, height);
            currentWidth = width;
            currentHeight = height;
            FSR3Logger.info("[UICompositor] Size updated to {}x{}", width, height);
        } catch (Exception e) {
            FSR3Logger.error("[UICompositor] Failed to update size", e);
        }
    }
}
