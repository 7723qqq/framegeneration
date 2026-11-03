package com.framegeneration.fsr3;

import java.util.concurrent.atomic.AtomicInteger;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL30;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.fsr.FSR2Context;
import com.framegeneration.fsr3.FSR1OfficialAPI;

/**
 * @brief FSRInitializationManager - manager for framegeneration
 * @details Provides functionality for the FSRInitializationManager module.
 */
public class FSRInitializationManager {
    private static final Logger LOGGER = LogManager.getLogger("FSRInitializationManager");

    private static final int FALLBACK_MODE_DISABLED = 0;
    private static final int FALLBACK_MODE_FSR1 = 1;
    private static final int FALLBACK_MODE_FSR2 = 2;
    private static final int FALLBACK_MODE_FSR3 = 3;
    private static final int FALLBACK_MODE_FSR4 = 4;

    private static volatile FSRInitializationManager instance;
    private static final Object LOCK = new Object();

    private volatile int currentMode = FALLBACK_MODE_DISABLED;
    private volatile boolean initialized = false;

    private FSR1OfficialAPI fsr1API;
    private FSR2Context fsr2Context;
    private FSR3Native fsr3Native;
    private FSR3Native fsr4Native;

    private int fallbackOutputTexture = 0;
    private int fallbackFBO = 0;
    private int fallbackWidth = 0;
    private int fallbackHeight = 0;

    private long failedAttempts = 0;
    private static volatile int currentLevelIndex = 0;
    private static volatile String fallbackReasonStr = "";
    private static final AtomicInteger consecutiveErrors = new AtomicInteger(0);

    public enum ErrorType {
        NATIVE_LIBRARY_ERROR,
        VULKAN_DEVICE_LOST,
        VULKAN_OUT_OF_MEMORY,
        VULKAN_SURFACE_LOST,
        VULKAN_OUT_OF_DATE,
        VULKAN_UNKNOWN_ERROR,
        FSR_CONTEXT_ERROR,
        FSR_DISPATCH_ERROR,
        MEMORY_ERROR,
        OPENGL_EXTENSION_ERROR,
        UNKNOWN_ERROR
    }

    public enum FallbackLevel {
        DISABLED(""),
        FSR1("FSR1"),
        FSR2("FSR2"),
        FSR3("FSR3"),
        FSR4("FSR4 AI");

        final String name;
        FallbackLevel(String name) { this.name = name; }
        public String getName() { return name; }
    }

    public static FSRInitializationManager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSRInitializationManager();
                }
            }
        }
        return instance;
    }

    private FSRInitializationManager() {
        LOGGER.debug("FSRInitializationManager created");
    }

    public boolean initialize(int renderWidth, int renderHeight, int displayWidth, int displayHeight) {
        if (initialized) {
            return true;
        }

        LOGGER.info("========================================");
        LOGGER.info("FSR Initialization");
        LOGGER.info("  Render: {}x{}", renderWidth, renderHeight);
        LOGGER.info("  Display: {}x{}", displayWidth, displayHeight);
        LOGGER.info("========================================");

        if (renderWidth <= 0 || renderHeight <= 0 || displayWidth <= 0 || displayHeight <= 0) {
            LOGGER.error("Invalid dimensions");
            return false;
        }

        this.fallbackWidth = displayWidth;
        this.fallbackHeight = displayHeight;

        try {
            LOGGER.info("[1/4] Trying FSR4 (AI Mode)...");
            if (tryInitializeFSR4(renderWidth, renderHeight, displayWidth, displayHeight)) {
                currentMode = FALLBACK_MODE_FSR4;
                LOGGER.info("========================================");
                LOGGER.info("FSR4 initialized successfully!");
                LOGGER.info("========================================");
                initialized = true;
                return true;
            }
            failedAttempts++;
            LOGGER.warn("FSR4 failed, trying FSR3...");

            LOGGER.info("[2/4] Trying FSR3 (Standard)...");
            if (tryInitializeFSR3(renderWidth, renderHeight, displayWidth, displayHeight)) {
                currentMode = FALLBACK_MODE_FSR3;
                LOGGER.info("========================================");
                LOGGER.info("FSR3 initialized successfully!");
                LOGGER.info("========================================");
                initialized = true;
                return true;
            }
            failedAttempts++;
            LOGGER.warn("FSR3 failed, trying FSR2...");

            LOGGER.info("[3/4] Trying FSR2 (Temporal)...");
            if (tryInitializeFSR2(renderWidth, renderHeight, displayWidth, displayHeight)) {
                currentMode = FALLBACK_MODE_FSR2;
                LOGGER.info("========================================");
                LOGGER.info("FSR2 initialized successfully!");
                LOGGER.info("========================================");
                initialized = true;
                return true;
            }
            failedAttempts++;
            LOGGER.warn("FSR2 failed, trying FSR1...");

            LOGGER.info("[4/4] Trying FSR1 (Spatial)...");
            if (tryInitializeFSR1(renderWidth, renderHeight, displayWidth, displayHeight)) {
                currentMode = FALLBACK_MODE_FSR1;
                LOGGER.info("========================================");
                LOGGER.info("FSR1 initialized successfully!");
                LOGGER.info("========================================");
                initialized = true;
                return true;
            }

            LOGGER.error("========================================");
            LOGGER.error("All FSR versions failed");
            LOGGER.error("FSR unavailable");
            LOGGER.error("========================================");
            currentMode = FALLBACK_MODE_DISABLED;
            return false;

        } catch (Exception e) {
            LOGGER.error("FSR initialization error", e);
            currentMode = FALLBACK_MODE_DISABLED;
            return false;
        }
    }

    private boolean tryInitializeFSR4(int renderWidth, int renderHeight, int displayWidth, int displayHeight) {
        try {
            if (!SelfContainedNativeLoader.isNativeLoaded()) {
                LOGGER.warn("  FSR4: Native library not loaded");
                return false;
            }

            LOGGER.info("  FSR4: Checking support...");

            boolean nativeFSR4Supported = FSR3Native.isFSR4Supported();
            boolean nativeFSR4Available = FSR3Native.isFSR4Available();

            if (!nativeFSR4Supported) {
                LOGGER.warn("  FSR4: Not supported (requires AMD FSR4 SDK)");
                return false;
            }

            if (!nativeFSR4Available) {
                LOGGER.warn("  FSR4: Not available");
                LOGGER.warn("  FSR4: Requires RDNA4 GPU hardware");
                return false;
            }

            LOGGER.info("  FSR4: Supported");

            boolean[] supportedVersions = FSR3Native.getSupportedFSRVersions();
            if (supportedVersions != null && supportedVersions.length > 3) {
                LOGGER.info("  FSR4: Versions: FSR1={}, FSR2={}, FSR3={}, FSR4={}",
                    supportedVersions[0], supportedVersions[1], supportedVersions[2], supportedVersions[3]);

                if (!supportedVersions[3]) {
                    LOGGER.warn("  FSR4: Not enabled (RDNA4 required)");
                    return false;
                }
            }

            long context = FSR3Native.initialize(
                renderWidth, renderHeight, displayWidth, displayHeight,
                true, false
            );

            if (context == 0) {
                LOGGER.warn("  FSR4: Context creation failed");
                return false;
            }

            LOGGER.info("  FSR4: AI acceleration enabled");
            LOGGER.info("  FSR4: Using RDNA4 AI inference");
            return true;

        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("  FSR4: JNI error: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            LOGGER.warn("  FSR4: Error: {}", e.getMessage());
            return false;
        }
    }

    private boolean tryInitializeFSR3(int renderWidth, int renderHeight, int displayWidth, int displayHeight) {
        try {
            if (!SelfContainedNativeLoader.isNativeLoaded()) {
                LOGGER.warn("  FSR3: Native library not loaded");
                return false;
            }

            LOGGER.info("  FSR3: Checking support...");

            boolean frameGenSupported = FSR3Native.isFrameGenerationSupported();
            LOGGER.info("  FSR3: FrameGen={}", frameGenSupported);

            if (!frameGenSupported) {
                LOGGER.warn("  FSR3: Frame generation not supported");
                return false;
            }

            boolean[] supportedVersions = FSR3Native.getSupportedFSRVersions();
            if (supportedVersions != null && supportedVersions.length > 2) {
                LOGGER.info("  FSR3: Versions: FSR1={}, FSR2={}, FSR3={}",
                    supportedVersions[0], supportedVersions[1], supportedVersions[2]);

                if (!supportedVersions[2]) {
                    LOGGER.warn("  FSR3: Not supported");
                    return false;
                }
            }

            long context = FSR3Native.initialize(
                renderWidth, renderHeight, displayWidth, displayHeight,
                true, true
            );

            if (context == 0) {
                LOGGER.warn("  FSR3: Context creation failed");
                return false;
            }

            LOGGER.info("  FSR3: Initialized");
            return true;

        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("  FSR3: JNI error: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            LOGGER.warn("  FSR3: Error: {}", e.getMessage());
            return false;
        }
    }

    private boolean tryInitializeFSR2(int renderWidth, int renderHeight, int displayWidth, int displayHeight) {
        try {
            fsr2Context = FSR2Context.getInstance();

            if (fsr2Context == null) {
                LOGGER.warn("  FSR2: Context unavailable");
                return false;
            }

            boolean result = fsr2Context.initialize(renderWidth, renderHeight, displayWidth, displayHeight);

            if (!result) {
                LOGGER.warn("  FSR2: Initialization failed");
                return false;
            }

            LOGGER.info("  FSR2: Initialized");
            return true;

        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("  FSR2: JNI error: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            LOGGER.warn("  FSR2: Error: {}", e.getMessage());
            return false;
        }
    }

    private boolean tryInitializeFSR1(int renderWidth, int renderHeight, int displayWidth, int displayHeight) {
        try {
            fsr1API = new FSR1OfficialAPI();

            boolean result = fsr1API.initialize(renderWidth, renderHeight, displayWidth, displayHeight);

            if (!result) {
                LOGGER.warn("  FSR1: Initialization failed");
                return false;
            }

            LOGGER.info("  FSR1: Initialized");
            return true;

        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("  FSR1: JNI error: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            LOGGER.warn("  FSR1: Error: {}", e.getMessage());
            return false;
        }
    }

    public boolean processFrame(int inputTexture, int outputTexture,
                               int width, int height, float sharpness) {
        if (!initialized) {
            return false;
        }

        switch (currentMode) {
            case FALLBACK_MODE_FSR1:
                return processFSR1(inputTexture, outputTexture);
            case FALLBACK_MODE_FSR2:
                return processFSR2(inputTexture, outputTexture);
            case FALLBACK_MODE_FSR3:
                return processFSR3(inputTexture, outputTexture);
            case FALLBACK_MODE_FSR4:
                return processFSR4(inputTexture, outputTexture);
            default:
                return false;
        }
    }

    private boolean processFSR1(int inputTexture, int outputTexture) {
        if (fsr1API == null || !fsr1API.isInitialized()) {
            return false;
        }

        try {
            return fsr1API.dispatch(inputTexture, outputTexture);
        } catch (Exception e) {
            LOGGER.error("FSR1 processing error", e);
            return false;
        }
    }

    private boolean processFSR2(int inputTexture, int outputTexture) {
        if (fsr2Context == null || !fsr2Context.isInitialized()) {
            return false;
        }

        try {
            int result = fsr2Context.processFrame(inputTexture, 0, 0, outputTexture);
            return result == 0;
        } catch (Exception e) {
            LOGGER.error("FSR2 processing error", e);
            return false;
        }
    }

    private boolean processFSR3(int inputTexture, int outputTexture) {
        try {
            return FSR3Native.upscale(inputTexture, 0, 0, outputTexture, 0.0f, 0.0f, 0.8f);
        } catch (Exception e) {
            LOGGER.error("FSR3 processing error", e);
            return false;
        }
    }

    private boolean processFSR4(int inputTexture, int outputTexture) {
        try {
            return FSR3Native.upscale(inputTexture, 0, 0, outputTexture, 0.0f, 0.0f, 0.9f);
        } catch (Exception e) {
            LOGGER.error("FSR4 processing error", e);
            return false;
        }
    }

    public void blitToScreen(int texture, int width, int height) {
        try {
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);

            GL11.glEnable(GL11.GL_TEXTURE_2D);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, texture);

            GL11.glDisable(GL11.GL_BLEND);
            GL11.glDisable(GL11.GL_DEPTH_TEST);

            GL11.glMatrixMode(GL11.GL_PROJECTION);
            GL11.glLoadIdentity();
            GL11.glMatrixMode(GL11.GL_MODELVIEW);
            GL11.glLoadIdentity();

            GL11.glBegin(GL11.GL_QUADS);
            GL11.glTexCoord2f(0.0f, 0.0f); GL11.glVertex2f(-1.0f, -1.0f);
            GL11.glTexCoord2f(1.0f, 0.0f); GL11.glVertex2f(1.0f, -1.0f);
            GL11.glTexCoord2f(1.0f, 1.0f); GL11.glVertex2f(1.0f, 1.0f);
            GL11.glTexCoord2f(0.0f, 1.0f); GL11.glVertex2f(-1.0f, 1.0f);
            GL11.glEnd();

            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

        } catch (Exception e) {
            LOGGER.error("Blit error", e);
        }
    }

    public void cleanup() {
        LOGGER.info("========================================");
        LOGGER.info("Cleaning up FSR...");
        LOGGER.info("Mode: {}", getCurrentModeName());
        LOGGER.info("========================================");

        try {
            LOGGER.info("1: Waiting for GPU idle...");
            try {
                FSR3Native.waitForGPUIdle();
                LOGGER.info("GPU idle");
            } catch (UnsatisfiedLinkError e) {
                LOGGER.warn("waitForGPUIdle JNI error: {}, using glFinish", e.getMessage());
                org.lwjgl.opengl.GL11.glFinish();
            }

            LOGGER.info("2: Cleaning up FSR contexts...");
            if (fsr1API != null) {
                fsr1API.cleanup();
                fsr1API = null;
                LOGGER.info("  FSR1 cleaned");
            }

            if (fsr2Context != null && fsr2Context.isInitialized()) {
                fsr2Context.cleanup();
                fsr2Context = null;
                LOGGER.info("  FSR2 cleaned");
            }

            LOGGER.info("3: Final GPU sync...");
            try {
                FSR3Native.waitForGPUIdle();
            } catch (UnsatisfiedLinkError e) {
                org.lwjgl.opengl.GL11.glFinish();
            }

            initialized = false;
            currentMode = FALLBACK_MODE_DISABLED;
            LOGGER.info("========================================");
            LOGGER.info("FSR cleanup complete");
            LOGGER.info("========================================");

        } catch (Exception e) {
            LOGGER.error("FSR cleanup error", e);
        }
    }

    public int getCurrentMode() {
        return currentMode;
    }

    public String getCurrentModeName() {
        switch (currentMode) {
            case FALLBACK_MODE_FSR1: return "FSR1";
            case FALLBACK_MODE_FSR2: return "FSR2";
            case FALLBACK_MODE_FSR3: return "FSR3";
            case FALLBACK_MODE_FSR4: return "FSR4";
            default: return "Disabled";
        }
    }

    public boolean isInitialized() {
        return initialized;
    }

    public boolean shouldShowWarning() {
        return failedAttempts > 0 && currentMode < FALLBACK_MODE_FSR3;
    }

    public static FallbackLevel getCurrentLevel() {
        switch (getInstance().currentMode) {
            case FALLBACK_MODE_FSR4: return FallbackLevel.FSR4;
            case FALLBACK_MODE_FSR3: return FallbackLevel.FSR3;
            case FALLBACK_MODE_FSR2: return FallbackLevel.FSR2;
            case FALLBACK_MODE_FSR1: return FallbackLevel.FSR1;
            default: return FallbackLevel.DISABLED;
        }
    }

    public static String getFallbackReason() {
        return fallbackReasonStr;
    }

    public static int getConsecutiveErrorCount() {
        return consecutiveErrors.get();
    }

    public static void smartFallback(Throwable e, String context, ErrorType errorType) {
        if (e == null) return;

        int errors = consecutiveErrors.incrementAndGet();
        String reason = "Error: " + e.getClass().getSimpleName();
        if (e.getMessage() != null) reason += " - " + e.getMessage();
        fallbackReasonStr = reason;

        LOGGER.warn("[smartFallback] Error: context={}, type={}, consecutive={}",
            context, errorType.name(), errors);

        if (errors >= 5) {
            try {
                FSR3Config.setFSR3Enabled(false);
                LOGGER.error("[smartFallback] {} consecutive errors, disabling FSR3", errors);
            } catch (Exception ex) {
                LOGGER.error("[smartFallback] Failed to disable FSR3", ex);
            }
        }
    }

    public static void handleVulkanError(int vkResult, String context) {
        int errors = consecutiveErrors.incrementAndGet();
        fallbackReasonStr = "Vulkan(" + vkResult + "): " + context;

        LOGGER.warn("[handleVulkanError] Vulkan error={} in context={}, consecutive={}",
            vkResult, context, errors);

        if (vkResult == -4 || vkResult == -2) {
            try {
                FSR3ErrorRecovery.handleVulkanErrorWithRecovery(vkResult, context);
            } catch (Exception e) {
                LOGGER.error("[handleVulkanError] Recovery failed", e);
            }
        }
    }
}
