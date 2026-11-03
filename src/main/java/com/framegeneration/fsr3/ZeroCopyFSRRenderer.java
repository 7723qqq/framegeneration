package com.framegeneration.fsr3;

import java.util.concurrent.atomic.AtomicInteger;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.backend.VulkanBackend;
import com.framegeneration.fsr3.fallback.SmartFallbackManager;
import com.framegeneration.fsr3.glstate.GLStateValidator;
import com.framegeneration.fsr3.performance.PerformanceMonitor;
import com.framegeneration.fsr3.resource.ResourceManager;

/**
 * FSR3 zero-copy renderer (refactored version).
 * Coordinates ResourceManager, PerformanceMonitor, GLStateManager, SmartFallbackManager.
 *
 * @author FrameGeneration Team
 * @version 2.0 (Refactored)
 */
public class ZeroCopyFSRRenderer {

    private static final Logger LOGGER = LogManager.getLogger("ZeroCopyFSRRenderer");

    private static volatile ZeroCopyFSRRenderer instance;
    private static final Object LOCK = new Object();

    private static final float DEFAULT_SHARPNESS = 0.2f;
    private static final float DEFAULT_DELTA_TIME = 16.67f;
    private static final int DEFAULT_RENDER_WIDTH = FSR3Constants.RESOLUTION_720P_WIDTH;
    private static final int DEFAULT_RENDER_HEIGHT = FSR3Constants.RESOLUTION_720P_HEIGHT;
    private static final int DEFAULT_SCREEN_WIDTH = FSR3Constants.DEFAULT_DISPLAY_WIDTH;
    private static final int DEFAULT_SCREEN_HEIGHT = FSR3Constants.DEFAULT_DISPLAY_HEIGHT;

    private final FSR3GLVulkanInterop interop;
    private final ResourceManager resourceManager;
    private final PerformanceMonitor performanceMonitor;
    private final GLStateValidator glStateManager;
    private final SmartFallbackManager fallbackManager;

    private FSR3OfficialBackend officialBackend = null;

    private volatile boolean initialized = false;
    private volatile boolean zeroCopyEnabled = true;
    private volatile boolean fsr3Initialized = false;

    private final AtomicInteger frameId = new AtomicInteger(0);
    private volatile boolean resetHistory = false;

    private float sharpness = DEFAULT_SHARPNESS;
    private float deltaTime = DEFAULT_DELTA_TIME;

    private boolean validationEnabled = false;
    private int validationInterval = 60;

    private boolean performanceMonitoringEnabled = true;

    // Performance level rendering adjustments
    private int lastAppliedPerformanceLevel = 0;
    private float originalRenderScale = -1.0f;
    private boolean originalFrameGenerationEnabled = true;

    private ZeroCopyFSRRenderer() {
        this.interop = FSR3GLVulkanInterop.getInstance();
        if (this.interop == null) {
            LOGGER.error("[ZeroCopyFSRRenderer] Failed to get FSR3GLVulkanInterop instance");
        }

        this.resourceManager = new ResourceManager(this.interop);
        this.performanceMonitor = new PerformanceMonitor(this.performanceMonitoringEnabled);
        this.glStateManager = new GLStateValidator(this.validationEnabled, this.validationInterval);
        this.fallbackManager = new SmartFallbackManager(true);

        LOGGER.info("[ZeroCopyFSRRenderer] Initialized with refactored architecture");
    }

    public static ZeroCopyFSRRenderer getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new ZeroCopyFSRRenderer();
                }
            }
        }
        return instance;
    }

    public boolean initialize(int renderWidth, int renderHeight, int screenWidth, int screenHeight) {
        if (initialized) {
            LOGGER.warn("[ZeroCopyFSRRenderer] Already initialized, skipping initialization");
            return true;
        }

        LOGGER.info("[ZeroCopyFSRRenderer] Initializing...");
        LOGGER.info("  Render resolution: {}x{}", renderWidth, renderHeight);
        LOGGER.info("  Display resolution: {}x{}", screenWidth, screenHeight);
        LOGGER.info("  Zero-copy mode: {}", zeroCopyEnabled ? "enabled" : "disabled");
        LOGGER.info("  Performance monitoring: {}", performanceMonitoringEnabled ? "enabled" : "disabled");
        LOGGER.info("  Validation: {} (interval: {})", validationEnabled ? "enabled" : "disabled", validationInterval);

        if (!resourceManager.createResources(renderWidth, renderHeight, screenWidth, screenHeight, zeroCopyEnabled)) {
            LOGGER.error("[ZeroCopyFSRRenderer] Failed to create resources");
            return false;
        }

        long devicePtr = VulkanBackend.getDevice();
        if (devicePtr == 0) {
            LOGGER.error("[ZeroCopyFSRRenderer] Vulkan device not available");
            resourceManager.cleanup();
            return false;
        }

        if (!initializeOfficialBackend(devicePtr)) {
            LOGGER.error("[ZeroCopyFSRRenderer] Failed to initialize official backend");
            resourceManager.cleanup();
            return false;
        }

        initialized = true;
        fsr3Initialized = true;
        LOGGER.info("[ZeroCopyFSRRenderer] Initialization completed successfully");

        return true;
    }

    private boolean initializeOfficialBackend(long devicePtr) {
        try {
            officialBackend = new FSR3OfficialBackend(
                DEFAULT_RENDER_WIDTH, DEFAULT_RENDER_HEIGHT,
                DEFAULT_SCREEN_WIDTH, DEFAULT_SCREEN_HEIGHT,
                3, sharpness, true
            );

            boolean success = officialBackend.initialize(devicePtr);
            if (success) {
                LOGGER.info("[OK] FSR3 Official SDK initialized");
                LOGGER.info("  SDK Version: {}", officialBackend.getSDKVersion());
                return true;
            } else {
                LOGGER.error("[ERROR] FSR3 Official SDK init failed");
                return false;
            }
        } catch (Exception e) {
            LOGGER.error("FSR3 SDK initialization failed: {}", e.getMessage(), e);
            return false;
        }
    }

    /**
     * Applies rendering adjustments based on performance level changes.
     * Level 0: No changes (normal operation)
     * Level 1: Log only
     * Level 2: Reduce render scale by 10%
     * Level 3: Disable frame generation
     */
    private void applyPerformanceLevelAdjustments(int newLevel, int oldLevel) {
        LOGGER.info("[ZeroCopyFSRRenderer] Performance level changed: {} -> {}", oldLevel, newLevel);

        if (newLevel == 0) {
            // Restoring to normal: apply original settings
            if (originalRenderScale > 0) {
                FSR3Config.setRenderScale(originalRenderScale);
                LOGGER.info("[ZeroCopyFSRRenderer] Restored render scale to {}", originalRenderScale);
                originalRenderScale = -1.0f;
            }
            if (!originalFrameGenerationEnabled) {
                FSR3Config.setFrameGenerationEnabled(originalFrameGenerationEnabled);
                LOGGER.info("[ZeroCopyFSRRenderer] Restored frame generation to {}", originalFrameGenerationEnabled);
                originalFrameGenerationEnabled = true;
            }
            LOGGER.info("[ZeroCopyFSRRenderer] Performance restored to normal");
        } else if (newLevel == 1) {
            LOGGER.warn("[ZeroCopyFSRRenderer] Performance degraded to level 1: {}",
                       fallbackManager.getDowngradeReason());
        } else if (newLevel == 2) {
            // Save original settings before first adjustment
            if (originalRenderScale < 0) {
                originalRenderScale = FSR3Config.getRenderScale();
            }
            // Reduce render scale by 10%
            float currentScale = FSR3Config.getRenderScale();
            float reducedScale = Math.max(0.3f, currentScale * 0.9f);
            FSR3Config.setRenderScale(reducedScale);
            LOGGER.warn("[ZeroCopyFSRRenderer] Level 2: Reduced render scale {} -> {}",
                       currentScale, reducedScale);
        } else if (newLevel == 3) {
            // Save original settings before first adjustment
            if (originalRenderScale < 0) {
                originalRenderScale = FSR3Config.getRenderScale();
            }
            if (originalFrameGenerationEnabled) {
                originalFrameGenerationEnabled = FSR3Config.isFrameGenerationEnabled();
            }
            // Disable frame generation
            if (FSR3Config.isFrameGenerationEnabled()) {
                FSR3Config.setFrameGenerationEnabled(false);
                LOGGER.warn("[ZeroCopyFSRRenderer] Level 3: Disabled frame generation");
            }
        }
    }

    public void renderFrame(long colorTexture, long depthTexture, long motionVectorTexture, long outputTexture) {
        if (!initialized) {
            LOGGER.warn("[ZeroCopyFSRRenderer] Not initialized, skipping render");
            return;
        }

        performanceMonitor.beginFrame();
        glStateManager.saveState();

        try {
            performanceMonitor.beginFSRTiming();

            boolean success = officialBackend.dispatch(
                colorTexture, depthTexture, motionVectorTexture, outputTexture,
                sharpness, deltaTime, frameId.get()
            );

            performanceMonitor.endFSRTiming();

            if (!success) {
                LOGGER.error("[ZeroCopyFSRRenderer] FSR dispatch failed");
                return;
            }

            double frameTime = performanceMonitor.endFrame();
            fallbackManager.updatePerformance(frameTime);

            int currentLevel = fallbackManager.getPerformanceLevel();
            if (currentLevel != lastAppliedPerformanceLevel) {
                applyPerformanceLevelAdjustments(currentLevel, lastAppliedPerformanceLevel);
                lastAppliedPerformanceLevel = currentLevel;
            }

            frameId.incrementAndGet();

        } finally {
            glStateManager.restoreState();
        }
    }

    public void shutdown() {
        if (!initialized) {
            return;
        }

        LOGGER.info("[ZeroCopyFSRRenderer] Shutting down...");

        if (officialBackend != null) {
            officialBackend.shutdown();
            officialBackend = null;
        }

        resourceManager.cleanup();
        performanceMonitor.cleanup();

        initialized = false;
        fsr3Initialized = false;
        frameId.set(0);

        LOGGER.info("[ZeroCopyFSRRenderer] Shutdown completed");
    }

    public void setSharpness(float sharpness) {
        this.sharpness = Math.max(0.0f, Math.min(1.0f, sharpness));
    }

    public float getSharpness() {
        return sharpness;
    }

    public void setDeltaTime(float deltaTime) {
        this.deltaTime = deltaTime;
    }

    public float getDeltaTime() {
        return deltaTime;
    }

    public void setValidationEnabled(boolean enabled) {
        this.validationEnabled = enabled;
    }

    public void setValidationInterval(int frames) {
        this.validationInterval = Math.max(1, frames);
    }

    public void setPerformanceMonitoring(boolean enabled) {
        this.performanceMonitoringEnabled = enabled;
    }

    public boolean isInitialized() {
        return initialized;
    }

    public float getCurrentFPS() {
        return performanceMonitor.getCurrentFPS();
    }

    public double getAverageFrameTime() {
        return performanceMonitor.getAverageFrameTime();
    }

    public int getPerformanceLevel() {
        return fallbackManager.getPerformanceLevel();
    }

    public int getFrameCount() {
        return performanceMonitor.getTotalFrameCount();
    }

    public int getInputTexture() {
        return resourceManager.getInputTexId();
    }

    public int getOutputTexture() {
        return resourceManager.getOutputTexId();
    }

    public int getDepthTexture() {
        return resourceManager.getDepthTexId();
    }

    public int getMotionVectorTexture() {
        return resourceManager.getMotionVectorTexId();
    }

    public void resetFSRHistory() {
        resetHistory = true;
        if (officialBackend != null) {
            officialBackend.resetHistory();
        }
    }

    public void printPerformanceStats() {
        LOGGER.info("=== Performance Statistics ===");
        LOGGER.info("  FPS: {}", String.format("%.2f", performanceMonitor.getCurrentFPS()));
        LOGGER.info("  Average Frame Time: {} ms", String.format("%.2f", performanceMonitor.getAverageFrameTime()));
        LOGGER.info("  Average FSR Time: {} ms", String.format("%.2f", performanceMonitor.getAverageFSRTime()));
        LOGGER.info("  Total Frames: {}", performanceMonitor.getTotalFrameCount());
        LOGGER.info("  Performance Level: {}", fallbackManager.getPerformanceLevel());
        LOGGER.info("============================");
    }

    public void resetPerformanceStats() {
        performanceMonitor.reset();
        fallbackManager.reset();

        // Restore original rendering settings when resetting
        if (originalRenderScale > 0) {
            FSR3Config.setRenderScale(originalRenderScale);
            originalRenderScale = -1.0f;
        }
        if (!originalFrameGenerationEnabled) {
            FSR3Config.setFrameGenerationEnabled(originalFrameGenerationEnabled);
            originalFrameGenerationEnabled = true;
        }
        lastAppliedPerformanceLevel = 0;
        LOGGER.info("[ZeroCopyFSRRenderer] Performance stats reset, rendering settings restored");
    }
}
