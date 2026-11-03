package com.framegeneration.fsr;

import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Native;

/**
 * @brief FSR2Context - context for framegeneration
 * @details Provides functionality for the FSR2Context module.
 */
public class FSR2Context {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/FSR2Context");

    private static volatile FSR2Context instance;
    private static final Object LOCK = new Object();

    private volatile boolean initialized = false;
    private int renderWidth = 0;
    private int renderHeight = 0;
    private int displayWidth = 0;
    private int displayHeight = 0;

    public static FSR2Context getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR2Context();
                }
            }
        }
        return instance;
    }

    private FSR2Context() {
        LOGGER.debug("FSR2Context created");
    }

    public boolean initialize(int renderW, int renderH, int displayW, int displayH) {
        if (initialized) {
            LOGGER.warn("FSR2 already initialized");
            return true;
        }

        if (renderW <= 0 || renderH <= 0 || displayW <= 0 || displayH <= 0) {
            LOGGER.error("Invalid dimensions: {}x{} -> {}x{}", renderW, renderH, displayW, displayH);
            return false;
        }

        this.renderWidth = renderW;
        this.renderHeight = renderH;
        this.displayWidth = displayW;
        this.displayHeight = displayH;

        LOGGER.info("Initializing FSR 2.0: {}x{} -> {}x{}", renderW, renderH, displayW, displayH);

        long initResult = FSR3Native.initialize(
            renderW, renderH, displayW, displayH,
            true, true
        );

        if (initResult == 0) {
            LOGGER.error("FSR3Native.initialize failed");
            return false;
        }

        initialized = true;
        LOGGER.info("FSR 2.0 initialized");
        return true;
    }

    public int processFrame(int colorTexture, int depthTexture,
                            int motionVectorTexture, int outputTexture) {
        if (!initialized) {
            LOGGER.error("[processFrame] FSR2 not initialized");
            return -1;
        }

        if (colorTexture <= 0 || outputTexture <= 0) {
            LOGGER.error("[processFrame] Invalid textures: color={}, output={}", colorTexture, outputTexture);
            return -2;
        }

        if (depthTexture <= 0) {
            LOGGER.warn("[processFrame] Missing depth texture, using FSR2 without depth");
        }

        if (motionVectorTexture <= 0) {
            LOGGER.warn("[processFrame] Missing motion vector texture, using FSR2 without motion vectors");
        }

        LOGGER.debug("[processFrame] Processing FSR 2.0: color={}, depth={}, motion={}, output={}",
                     colorTexture, depthTexture, motionVectorTexture, outputTexture);

        try {
            boolean result = FSR3Native.dispatchUpscale(
                colorTexture,
                depthTexture,
                motionVectorTexture,
                outputTexture,
                0.0f,
                0.0f,
                0
            );

            if (!result) {
                LOGGER.error("[processFrame] FSR3Native.dispatchUpscale failed");
                return -3;
            }

            return 0;
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("[processFrame] UnsatisfiedLinkError: {}", e.getMessage());
            return -4;
        } catch (Exception e) {
            LOGGER.error("[processFrame] Exception: {}", e.getMessage());
            return -5;
        }
    }

    public void setResolution(int renderW, int renderH, int displayW, int displayH) {
        if (renderW <= 0 || renderH <= 0 || displayW <= 0 || displayH <= 0) {
            LOGGER.error("Invalid dimensions");
            return;
        }

        this.renderWidth = renderW;
        this.renderHeight = renderH;
        this.displayWidth = displayW;
        this.displayHeight = displayH;

        LOGGER.info("FSR2 resolution set: {}x{} -> {}x{}",
                    renderW, renderH, displayW, displayH);
    }

    public int cleanup() {
        if (!initialized) {
            LOGGER.warn("[cleanup] FSR2 not initialized");
            return 0;
        }

        LOGGER.info("[cleanup] Cleaning up FSR 2.0");

        try {
            FSR3Native.cleanup();
            initialized = false;
            LOGGER.info("[cleanup] FSR 2.0 cleaned up");
            return 0;
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("[cleanup] UnsatisfiedLinkError: {}", e.getMessage());
            initialized = false;
            return -1;
        } catch (Exception e) {
            LOGGER.error("[cleanup] : {}", e.getMessage());
            initialized = false;
            return -2;
        }
    }

    public int resetHistory() {
        if (!initialized) {
            LOGGER.error("[resetHistory] FSR2 ");
            return -1;
        }

        LOGGER.debug("[resetHistory]  FSR2 ");

        try {
            FSR3Native.resetHistory();
            return 0;
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("[resetHistory] : {}", e.getMessage());
            return -2;
        } catch (Exception e) {
            LOGGER.error("[resetHistory] : {}", e.getMessage());
            return -3;
        }
    }

    public int setSharpness(float sharpness) {
        if (!initialized) {
            LOGGER.error("[setSharpness] FSR2 ");
            return -1;
        }

        if (sharpness < 0.0f || sharpness > 2.0f) {
            LOGGER.error("[setSharpness] : {},  [0.0, 2.0]", sharpness);
            return -2;
        }

        LOGGER.debug("[setSharpness]  FSR2 : {}", sharpness);

        try {
            FSR3Native.setSharpnessForContext(0L, sharpness);
            return 0;
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("[setSharpness] : {}", e.getMessage());
            return -3;
        } catch (Exception e) {
            LOGGER.error("[setSharpness] : {}", e.getMessage());
            return -4;
        }
    }

    public int setQualityMode(int mode) {
        if (!initialized) {
            LOGGER.error("[setQualityMode] FSR2 ");
            return -1;
        }

        if (mode < 0 || mode > 4) {
            LOGGER.error("[setQualityMode] : {},  [0, 4]", mode);
            return -2;
        }

        if (displayWidth <= 0 || displayHeight <= 0) {
            LOGGER.error("[setQualityMode] : {}x{}", displayWidth, displayHeight);
            return -3;
        }

        LOGGER.debug("[setQualityMode]  FSR2 : {}", mode);

        float[] scales = {1.0f, 0.67f, 0.59f, 0.5f, 0.33f};
        float scale = scales[mode];

        int newRenderWidth = (int)(displayWidth * scale);
        int newRenderHeight = (int)(displayHeight * scale);

        if (newRenderWidth <= 0 || newRenderHeight <= 0) {
            LOGGER.error("[setQualityMode] : {}x{}", newRenderWidth, newRenderHeight);
            return -4;
        }

        this.renderWidth = newRenderWidth;
        this.renderHeight = newRenderHeight;

        try {
            FSR3Native.setRenderScale(scale);
            return 0;
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("[setQualityMode] : {}", e.getMessage());
            return -5;
        } catch (Exception e) {
            LOGGER.error("[setQualityMode] : {}", e.getMessage());
            return -6;
        }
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

    public String getVersion() {
        return "FSR 2.0 (Temporal Upscaling)";
    }

    public boolean isSupported() {
        return FSR3Native.isUpscaleSupported();
    }
}
