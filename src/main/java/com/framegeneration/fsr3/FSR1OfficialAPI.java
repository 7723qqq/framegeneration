package com.framegeneration.fsr3;

import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import com.framegeneration.fsr.FSRNative;

/**
 * @brief FSR1OfficialAPI - api for framegeneration
 * @details Provides functionality for the FSR1OfficialAPI module.
 */
public class FSR1OfficialAPI {
    private static final Logger LOGGER = LoggerFactory.getLogger("FSR1OfficialAPI");

    private FSRNative fsrNative;
    private volatile boolean initialized = false;

    private int renderWidth;
    private int renderHeight;
    private int displayWidth;
    private int displayHeight;
    private float sharpness = 0.2f;

    public FSR1OfficialAPI() {
        this.fsrNative = new FSRNative();
    }

    public boolean initialize(int renderW, int renderH, int displayW, int displayH) {
        if (initialized) {
            return resize(renderW, renderH, displayW, displayH);
        }

        this.renderWidth = renderW;
        this.renderHeight = renderH;
        this.displayWidth = displayW;
        this.displayHeight = displayH;

        try {
            boolean success = fsrNative.createManager(FSRNative.VERSION_FSR1, FSRNative.QUALITY_QUALITY);

            if (!success) {
                LOGGER.warn("FSR1 createManager failed");
                return false;
            }

            int result = fsrNative.initializeVersion(renderW, renderH, displayW, displayH, sharpness);

            if (result != 0) {
                LOGGER.warn("FSR1 initializeVersion failed: {}", result);
                return false;
            }

            initialized = true;
            LOGGER.info("FSR1 initialized: {}x{} -> {}x{}", renderW, renderH, displayW, displayH);
            return true;

        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("FSR1 UnsatisfiedLinkError: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            LOGGER.warn("FSR1 Exception: {}", e.getMessage());
            return false;
        }
    }

    public boolean resize(int renderW, int renderH, int displayW, int displayH) {
        if (!initialized) {
            return initialize(renderW, renderH, displayW, displayH);
        }

        this.renderWidth = renderW;
        this.renderHeight = renderH;
        this.displayWidth = displayW;
        this.displayHeight = displayH;

        try {
            int result = fsrNative.initializeVersion(renderW, renderH, displayW, displayH, sharpness);
            return result == 0;
        } catch (Exception e) {
            LOGGER.warn("FSR1 resize Exception: {}", e.getMessage());
            return false;
        }
    }

    public boolean dispatch(int inputTexture, int outputTexture) {
        if (!initialized) {
            return false;
        }

        if (fsrNative == null) {
            LOGGER.warn("FSR1 dispatch: fsrNative is null");
            return false;
        }

        try {
            int result = fsrNative.generateFrame(
                inputTexture, 0, 0, outputTexture, 0
            );
            return result == 0;
        } catch (Exception e) {
            LOGGER.warn("FSR1 dispatch Exception: {}", e.getMessage());
            return false;
        }
    }

    public void setSharpness(float sharpness) {
        this.sharpness = Math.max(0.0f, Math.min(2.0f, sharpness));

        if (!initialized) {
            return;
        }

        if (fsrNative == null) {
            LOGGER.warn("FSR1 setSharpness: fsrNative is null");
            return;
        }

        try {
            fsrNative.initializeVersion(renderWidth, renderHeight, displayWidth, displayHeight, this.sharpness);
        } catch (Exception e) {
            LOGGER.warn("FSR1 setSharpness Exception: {}", e.getMessage());
        }
    }

    public void cleanup() {
        if (!initialized) return;

        if (fsrNative == null) {
            LOGGER.warn("FSR1 cleanup: fsrNative is null");
            initialized = false;
            return;
        }

        try {
            fsrNative.destroyManager();
        } catch (Exception e) {
            LOGGER.debug("FSR1 cleanup Exception: {}", e.getMessage());
        }

        initialized = false;
        LOGGER.info("FSR1 cleaned up");
    }

    public boolean isInitialized() {
        return initialized;
    }

    public int getRenderWidth() {
        return renderWidth;
    }

    public int getRenderHeight() {
        return renderHeight;
    }

    public int getDisplayWidth() {
        return displayWidth;
    }

    public int getDisplayHeight() {
        return displayHeight;
    }

    public float getSharpness() {
        return sharpness;
    }
}
