package com.framegeneration.gpu;

import java.util.concurrent.atomic.AtomicLong;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Native;

/**
 * @brief FrameGenInterceptor component for framegeneration
 * @details Provides functionality for the FrameGenInterceptor module.
 */
public class FrameGenInterceptor {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/FrameGenInterceptor");

    private static volatile FrameGenInterceptor instance;
    private static final Object LOCK = new Object();

    private volatile boolean intercepting = false;
    private volatile boolean initialized = false;

    private static final String DLSS_VERSION = "3.7.0";
    private static final int DLSS_VERSION_MAJOR = 3;
    private static final int DLSS_VERSION_MINOR = 7;
    private static final int DLSS_VERSION_PATCH = 0;

    private final AtomicLong totalInterceptions = new AtomicLong(0);
    private final AtomicLong successfulRedirects = new AtomicLong(0);

    private Object fsr3Context;
    private boolean fsr3Initialized = false;

    public static FrameGenInterceptor getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FrameGenInterceptor();
                }
            }
        }
        return instance;
    }

    private FrameGenInterceptor() {
    }

    public void initialize() {
        if (initialized) {
            return;
        }

        LOGGER.info("[INIT] Initializing FrameGen ...");
        LOGGER.info("  - Mode:  DLSS  FSR3/FSR4");

        initializeFSR3Backend();

        initialized = true;
        LOGGER.info("[OK] FrameGen initialized");
    }

    private void initializeFSR3Backend() {
        if (FSR3Native.checkNativeLibraryLoaded()) {
            fsr3Initialized = true;
            LOGGER.info("  - FSR3 backend: OK");
        } else {
            LOGGER.warn("  - FSR3 backend: Native library not loaded");
            fsr3Initialized = false;
        }
    }

    public void enableInterception() {
        if (!initialized) {
            initialize();
        }

        intercepting = true;
        LOGGER.info("[OK] FrameGen interception enabled");
        LOGGER.info("  - Mode:  DLSS  FSR3");
    }

    public void disableInterception() {
        intercepting = false;
        LOGGER.info("[STOP] FrameGen interception disabled");
    }

    public int interceptNxInitialize(long appId, int createFlags,
                                      int renderingWidth, int renderingHeight,
                                      int outputWidth, int outputHeight) {
        totalInterceptions.incrementAndGet();

        if (!intercepting) {
            return -1;
        }

        LOGGER.debug(" NxInitialize: {}x{} -> {}x{}",
            renderingWidth, renderingHeight, outputWidth, outputHeight);

        try {
            boolean result = initializeFSR3Context(renderingWidth, renderingHeight,
                                                    outputWidth, outputHeight);

            if (result) {
                successfulRedirects.incrementAndGet();
                return 0;
            } else {
                return -1;
            }

        } catch (Exception e) {
            LOGGER.error("NxInitialize ", e);
            return -1;
        }
    }

    public int interceptNxGetDLSSState() {
        if (!intercepting || !fsr3Initialized) {
            return 0;
        }

        return 1;
    }

    public String interceptNxGetVersion() {
        return DLSS_VERSION;
    }

    public int interceptNxGetFeatureVersion() {
        return (DLSS_VERSION_MAJOR << 20) | (DLSS_VERSION_MINOR << 12) | DLSS_VERSION_PATCH;
    }

    public DLSSSettings interceptNxGetOptimalSettings(int outputWidth, int outputHeight,
                                                       int qualityMode) {
        DLSSSettings settings = new DLSSSettings();

        float renderScale = getRenderScaleForQuality(qualityMode);

        settings.renderingWidth = (int) (outputWidth * renderScale);
        settings.renderingHeight = (int) (outputHeight * renderScale);
        settings.outputWidth = outputWidth;
        settings.outputHeight = outputHeight;

        settings.sharpness = 0.3f;
        settings.enableFrameGeneration = GPUProfileManager.getInstance().getCurrentProfile().enableFrameGen;

        LOGGER.debug("FrameGen: ={} -> {}x{} -> {}x{}",
            qualityMode, settings.renderingWidth, settings.renderingHeight,
            outputWidth, outputHeight);

        return settings;
    }

    public int interceptNxExecute(long commandList,
                                   long colorTexture, long depthTexture,
                                   long motionVectors, long outputTexture,
                                   float jitterX, float jitterY,
                                   float deltaTime, float nearPlane, float farPlane,
                                   int resetHistory) {
        totalInterceptions.incrementAndGet();

        if (!intercepting || !fsr3Initialized) {
            return -1;
        }

        try {
            boolean result = executeFSR3Upscaling(
                colorTexture, depthTexture, motionVectors, outputTexture,
                jitterX, jitterY, deltaTime, nearPlane, farPlane, resetHistory
            );

            if (result) {
                successfulRedirects.incrementAndGet();
                return 0;
            } else {
                return -1;
            }

        } catch (Exception e) {
            LOGGER.error("NxExecute ", e);
            return -1;
        }
    }

    public void interceptNxDestroy() {
        if (fsr3Context != null) {
            destroyFSR3Context();
            fsr3Context = null;
        }

        LOGGER.debug("FrameGen ");
    }

    private boolean initializeFSR3Context(int renderWidth, int renderHeight,
                                           int outputWidth, int outputHeight) {
        if (!fsr3Initialized) {
            LOGGER.error("FSR3 ");
            return false;
        }

        boolean result = FSR3Native.initializeFSR3ZeroCopy(renderWidth, renderHeight,
                                                           outputWidth, outputHeight);

        if (result) {
            fsr3Context = Boolean.TRUE;
            LOGGER.info("FSR3 : {}x{} -> {}x{}", renderWidth, renderHeight, outputWidth, outputHeight);
        } else {
            fsr3Context = null;
            LOGGER.error("FSR3 ");
        }

        return result;
    }

    private boolean executeFSR3Upscaling(long colorTexture, long depthTexture,
                                         long motionVectors, long outputTexture,
                                         float jitterX, float jitterY,
                                         float deltaTime, float nearPlane, float farPlane,
                                         int resetHistory) {
        if (!fsr3Initialized) {
            LOGGER.error("FSR3 ");
            return false;
        }

        var snapshot = com.framegeneration.fsr3.FSR3CameraJitter.getCurrentFrameSnapshot();
        float verticalFov = snapshot != null && snapshot.camera().valid()
            ? snapshot.camera().verticalFovRadians() : 0.0f;
        boolean result = FSR3Native.dispatchFSR3ZeroCopy(
            colorTexture, depthTexture, motionVectors, 0L, 0L, outputTexture, 0, 0,
            jitterX, jitterY, 0.3f, deltaTime, resetHistory != 0,
            nearPlane, farPlane, verticalFov);

        return result;
    }

    private void destroyFSR3Context() {
        FSR3Native.cleanupFSR3ZeroCopy();
        LOGGER.debug("FSR3 ");
    }

    private float getRenderScaleForQuality(int qualityMode) {
        switch (qualityMode) {
            case 0:
                return 0.33f;
            case 1:
                return 0.50f;
            case 2:
                return 0.59f;
            case 3:
                return 0.67f;
            case 4:
                return 0.77f;
            case 5:
                return 1.0f;
            default:
                return 0.67f;
        }
    }

    public long getTotalInterceptions() {
        return totalInterceptions.get();
    }

    public long getSuccessfulRedirects() {
        return successfulRedirects.get();
    }

    public float getSuccessRate() {
        long total = totalInterceptions.get();
        long success = successfulRedirects.get();
        if (total == 0) return 0;
        return (float) success / total * 100;
    }

    public boolean isIntercepting() {
        return intercepting;
    }

    public boolean isInitialized() {
        return initialized;
    }

    public void printStats() {
        LOGGER.info("+============================================+");
        LOGGER.info("|           FrameGen Statistics             |");
        LOGGER.info("+============================================+");
        LOGGER.info("| Interceptions: {}", totalInterceptions.get());
        LOGGER.info("| Successful:    {}", successfulRedirects.get());
        LOGGER.info("| Success Rate:  {}%", String.format("%.1f", getSuccessRate()));
        LOGGER.info("| FSR3 Status:   {}", (fsr3Initialized ? "OK" : "N/A"));
        LOGGER.info("+============================================+");
    }

    public void cleanup() {
        interceptNxDestroy();
        intercepting = false;
        initialized = false;
        totalInterceptions.set(0);
        successfulRedirects.set(0);
    }

    public static class DLSSSettings {
        public int renderingWidth;
        public int renderingHeight;
        public int outputWidth;
        public int outputHeight;
        public float sharpness;
        public boolean enableFrameGeneration;
    }
}
