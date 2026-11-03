package com.framegeneration.fsr3.nativeapi;

import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.ui.UICompositor;

/**
 * UI compositor facade - extracted from FSR3Native.UIFacade.
 * Delegates to {@link UICompositor} for all operations.
 */
public final class NativeUI {

    public boolean initialize(int width, int height) {
        if (width <= 0 || height <= 0) {
            FSR3Logger.error("[UIFacade] Invalid UI dimensions");
            return false;
        }
        return UICompositor.initialize(width, height);
    }

    public void cleanup() {
        UICompositor.cleanup();
    }

    public boolean composite(long sceneImage, long outputImage, int width, int height) {
        if (sceneImage == 0 || outputImage == 0) {
            FSR3Logger.error("[UIFacade] composite called with null image handles");
            return false;
        }
        if (width <= 0 || height <= 0) {
            FSR3Logger.error("[UIFacade] Invalid composite dimensions");
            return false;
        }
        return UICompositor.composite(sceneImage, outputImage, width, height);
    }

    public void setOpacity(float opacity) {
        if (opacity < 0.0f || opacity > 1.0f) {
            FSR3Logger.warn("[UIFacade] Opacity {} out of range [0, 1]", opacity);
        }
        UICompositor.setOpacity(Math.max(0.0f, Math.min(1.0f, opacity)));
    }

    public float getOpacity() {
        return UICompositor.getOpacity();
    }

    public void setUseAlphaBlend(boolean enabled) {
        UICompositor.setUseAlphaBlend(enabled);
    }

    public boolean isUsingAlphaBlend() {
        return UICompositor.isUsingAlphaBlend();
    }

    public void clearBuffer() {
        UICompositor.clearBuffer();
    }

    public void beginTiming() {
        UICompositor.beginTiming();
    }

    public void endTiming() {
        UICompositor.endTiming();
    }
}
