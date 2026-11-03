package com.framegeneration.fsr;

import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr.FSRNative;
import com.framegeneration.fsr3.FSR1Native;
import com.framegeneration.fsr3.FSR3Native;
import com.framegeneration.fsr3.FSR3Manager;

/**
 * @brief FSRUnifiedManager - manager for framegeneration
 * @details Provides functionality for the FSRUnifiedManager module.
 */
public class FSRUnifiedManager {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/FSRUnifiedManager");

    private static volatile FSRUnifiedManager instance;
    private static final Object LOCK = new Object();

    private volatile boolean initialized = false;
    private volatile int currentVersion = FSRNative.VERSION_AUTO;
    private volatile int renderWidth = 0;
    private volatile int renderHeight = 0;
    private volatile int displayWidth = 0;
    private volatile int displayHeight = 0;
    private volatile float sharpness = 0.3f;
    private volatile int qualityMode = FSRNative.QUALITY_QUALITY;

    private FSRNative fsrNative;
    private volatile boolean useUnifiedNative = true;

    public static FSRUnifiedManager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSRUnifiedManager();
                }
            }
        }
        return instance;
    }

    private FSRUnifiedManager() {
        LOGGER.debug("FSRUnifiedManager created");
        fsrNative = new FSRNative();
    }

    public boolean initialize(int version, int renderW, int renderH, int displayW, int displayH) {
        if (initialized) {
            LOGGER.warn("FSR already initialized");
            return true;
        }

        if (renderW <= 0 || renderH <= 0 || displayW <= 0 || displayH <= 0) {
            LOGGER.error("Invalid dimensions: {}x{} -> {}x{}", renderW, renderH, displayW, displayH);
            return false;
        }

        this.currentVersion = version;
        this.renderWidth = renderW;
        this.renderHeight = renderH;
        this.displayWidth = displayW;
        this.displayHeight = displayH;

        LOGGER.info("Initializing FSR version={}, {}x{} -> {}x{}",
                getVersionName(version), renderW, renderH, displayW, displayH);

        if (useUnifiedNative) {
            return initializeWithUnifiedNative();
        } else {
            return initializeWithSeparateNatives();
        }
    }

    private boolean initializeWithUnifiedNative() {
        try {
            if (!fsrNative.initialize(null)) {
                LOGGER.error("FSRNative.initialize failed");
                return false;
            }

            if (!fsrNative.createManager(currentVersion, qualityMode)) {
                LOGGER.error("FSRNative.createManager failed");
                fsrNative.destroy();
                return false;
            }

            int result = fsrNative.initializeVersion(
                    renderWidth, renderHeight,
                    displayWidth, displayHeight,
                    sharpness);

            if (result != 0) {
                LOGGER.error("FSRNative.initializeVersion failed: {}", result);
                fsrNative.destroyManager();
                fsrNative.destroy();
                return false;
            }

            initialized = true;
            LOGGER.info("FSR initialized");
            return true;
        } catch (Exception e) {
            LOGGER.error("Exception: {}", e.getMessage(), e);
            return false;
        }
    }

    private boolean initializeWithSeparateNatives() {
        try {
            switch (currentVersion) {
                case FSRNative.VERSION_FSR1:
                    return FSR1Native.initialize(renderWidth, renderHeight, displayWidth, displayHeight, sharpness);
                case FSRNative.VERSION_FSR2:
                case FSRNative.VERSION_FSR3:
                    long initResult = FSR3Native.initialize(
                            renderWidth, renderHeight, displayWidth, displayHeight,
                            true, true);
                    return initResult != 0;
                default:
                    LOGGER.error("Unsupported FSR version: {}", currentVersion);
                    return false;
            }
        } catch (Exception e) {
            LOGGER.error("Exception: {}", e.getMessage(), e);
            return false;
        }
    }

    public boolean processFrame(long colorTexture, long depthTexture, long motionVectors, long outputTexture, int frameId) {
        if (!initialized) {
            LOGGER.error("[processFrame] FSR not initialized");
            return false;
        }

        if (colorTexture <= 0 || outputTexture <= 0) {
            LOGGER.error("[processFrame] Invalid textures: color={}, output={}", colorTexture, outputTexture);
            return false;
        }

        LOGGER.debug("[processFrame] Processing FSR version={}, color={}, depth={}, motion={}, output={}",
                getVersionName(currentVersion), colorTexture, depthTexture, motionVectors, outputTexture);

        try {
            if (useUnifiedNative) {
                return fsrNative.processFrame(colorTexture, depthTexture, motionVectors, outputTexture, frameId);
            } else {
                return processFrameWithSeparateNatives(colorTexture, depthTexture, motionVectors, outputTexture);
            }
        } catch (Exception e) {
            LOGGER.error("[processFrame] Exception: {}", e.getMessage(), e);
            return false;
        }
    }

    private boolean processFrameWithSeparateNatives(long colorTexture, long depthTexture, long motionVectors, long outputTexture) {
        switch (currentVersion) {
            case FSRNative.VERSION_FSR1:
                return FSR1Native.upscaleFSR1(
                        colorTexture, outputTexture,
                        renderWidth, renderHeight,
                        displayWidth, displayHeight,
                        sharpness);
            case FSRNative.VERSION_FSR2:
            case FSRNative.VERSION_FSR3:
                return FSR3Native.dispatchUpscale(
                        (int) colorTexture, (int) depthTexture, (int) motionVectors, (int) outputTexture,
                        0.0f, 0.0f, 0);
            default:
                LOGGER.error("Unsupported FSR version: {}", currentVersion);
                return false;
        }
    }

    public boolean setSharpness(float newSharpness) {
        if (!initialized) {
            LOGGER.error("[setSharpness] FSR not initialized");
            return false;
        }

        if (newSharpness < 0.0f || newSharpness > 2.0f) {
            LOGGER.error("[setSharpness] Invalid sharpness: {}, expected [0.0, 2.0]", newSharpness);
            return false;
        }

        this.sharpness = newSharpness;
        LOGGER.debug("[setSharpness] Sharpness set to: {}", newSharpness);

        try {
            if (useUnifiedNative) {
                int result = fsrNative.setSharpness(newSharpness);
                return result == 0;
            } else {
                if (currentVersion == FSRNative.VERSION_FSR3 || currentVersion == FSRNative.VERSION_FSR2) {
                    long ctx = FSR3Manager.getInstance().getFSR3Context();
                    if (ctx != 0) {
                        FSR3Native.setSharpnessForContext(ctx, newSharpness);
                    } else {
                        LOGGER.warn("[setSharpness] FSR3 context is 0, skipping native call");
                    }
                }
                return true;
            }
        } catch (Exception e) {
            LOGGER.error("[setSharpness] Exception: {}", e.getMessage());
            return false;
        }
    }

    public boolean setQualityMode(int newQualityMode) {
        if (!initialized) {
            LOGGER.error("[setQualityMode] FSR not initialized");
            return false;
        }

        if (newQualityMode < FSRNative.QUALITY_NATIVE || newQualityMode > FSRNative.QUALITY_ULTRA_PERFORMANCE) {
            LOGGER.error("[setQualityMode] Invalid quality mode: {}", newQualityMode);
            return false;
        }

        this.qualityMode = newQualityMode;
        LOGGER.debug("[setQualityMode] Quality mode set to: {}", newQualityMode);

        try {
            if (useUnifiedNative) {
                int result = fsrNative.setQualityMode(newQualityMode);
                return result == 0;
            } else {
                float scale = getRenderScale(newQualityMode);
                int newRenderWidth = (int)(displayWidth * scale);
                int newRenderHeight = (int)(displayHeight * scale);
                if (newRenderWidth > 0 && newRenderHeight > 0) {
                    this.renderWidth = newRenderWidth;
                    this.renderHeight = newRenderHeight;
                }
                return true;
            }
        } catch (Exception e) {
            LOGGER.error("[setQualityMode] Exception: {}", e.getMessage());
            return false;
        }
    }

    public boolean switchVersion(int newVersion) {
        if (!initialized) {
            LOGGER.error("[switchVersion] FSR not initialized");
            return false;
        }

        if (newVersion < FSRNative.VERSION_FSR1 || newVersion > FSRNative.VERSION_FSR4) {
            LOGGER.error("[switchVersion] Invalid FSR version: {}", newVersion);
            return false;
        }

        LOGGER.info("[switchVersion] Switching FSR version: {} -> {}",
                getVersionName(currentVersion), getVersionName(newVersion));

        try {
            if (useUnifiedNative) {
                int result = fsrNative.switchVersion(newVersion);
                if (result == 0) {
                    this.currentVersion = newVersion;
                    return true;
                }
                return false;
            } else {
                int savedRenderWidth = this.renderWidth;
                int savedRenderHeight = this.renderHeight;
                int savedDisplayWidth = this.displayWidth;
                int savedDisplayHeight = this.displayHeight;
                cleanup();
                this.currentVersion = newVersion;
                return initialize(newVersion, savedRenderWidth, savedRenderHeight, savedDisplayWidth, savedDisplayHeight);
            }
        } catch (Exception e) {
            LOGGER.error("[switchVersion] Exception: {}", e.getMessage(), e);
            return false;
        }
    }

    public int[] getSupportedVersions() {
        try {
            if (useUnifiedNative && fsrNative != null) {
                int[] result = fsrNative.getSupportedVersions();
                if (result != null && result.length > 0) {
                    for (int v : result) {
                        if (v < FSRNative.VERSION_FSR1 || v > FSRNative.VERSION_FSR4) {
                            LOGGER.warn("Invalid version in supported versions: {}, using defaults", v);
                            return new int[]{FSRNative.VERSION_FSR1, FSRNative.VERSION_FSR2, FSRNative.VERSION_FSR3};
                        }
                    }
                    return result;
                }
            }
        } catch (Exception e) {
            LOGGER.warn("Exception: {}", e.getMessage());
        }
        return new int[]{FSRNative.VERSION_FSR1, FSRNative.VERSION_FSR2, FSRNative.VERSION_FSR3};
    }

    public String getVersionInfo(int version) {
        try {
            if (useUnifiedNative && fsrNative != null) {
                return fsrNative.getVersionInfo(version);
            }
        } catch (Exception e) {
            LOGGER.warn("Exception: {}", e.getMessage());
        }
        return getVersionName(version);
    }

    public String getVersionName(int version) {
        switch (version) {
            case FSRNative.VERSION_AUTO: return "Auto";
            case FSRNative.VERSION_FSR1: return "FSR 1.0";
            case FSRNative.VERSION_FSR2: return "FSR 2.0";
            case FSRNative.VERSION_FSR3: return "FSR 3.0";
            case FSRNative.VERSION_FSR4: return "FSR 4.0";
            default: return "Unknown";
        }
    }

    public String getQualityModeName(int mode) {
        switch (mode) {
            case FSRNative.QUALITY_NATIVE: return "Native";
            case FSRNative.QUALITY_QUALITY: return "Quality";
            case FSRNative.QUALITY_BALANCED: return "Balanced";
            case FSRNative.QUALITY_PERFORMANCE: return "Performance";
            case FSRNative.QUALITY_ULTRA_PERFORMANCE: return "Ultra Performance";
            default: return "Unknown";
        }
    }

    private float getRenderScale(int mode) {
        switch (mode) {
            case FSRNative.QUALITY_NATIVE: return 1.0f;
            case FSRNative.QUALITY_QUALITY: return 0.66666667f;
            case FSRNative.QUALITY_BALANCED: return 0.58823529f;
            case FSRNative.QUALITY_PERFORMANCE: return 0.5f;
            case FSRNative.QUALITY_ULTRA_PERFORMANCE: return 0.33333333f;
            default: return 0.58823529f;
        }
    }

    public void cleanup() {
        if (!initialized) {
            LOGGER.warn("[cleanup] FSR not initialized");
            return;
        }

        LOGGER.info("[cleanup] Cleaning up FSR");

        try {
            if (useUnifiedNative) {
                fsrNative.cleanup();
            } else {
                cleanupSeparateNatives();
            }
            initialized = false;
            LOGGER.info("[cleanup] FSR cleaned up");
        } catch (Exception e) {
            LOGGER.error("[cleanup] Exception: {}", e.getMessage(), e);
            initialized = false;
        }
    }

    private void cleanupSeparateNatives() {
        switch (currentVersion) {
            case FSRNative.VERSION_FSR1:
                FSR1Native.cleanup();
                break;
            case FSRNative.VERSION_FSR2:
            case FSRNative.VERSION_FSR3:
                FSR3Native.cleanup();
                break;
        }
    }

    public boolean isInitialized() {
        return initialized;
    }

    public int getCurrentVersion() {
        return currentVersion;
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

    public int getQualityMode() {
        return qualityMode;
    }

    public void setUseUnifiedNative(boolean use) {
        this.useUnifiedNative = use;
        LOGGER.info("[FSRUnified] useUnifiedNative set to: {}", use);
    }

    public boolean isUsingUnifiedNative() {
        return useUnifiedNative;
    }
}
