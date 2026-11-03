package com.framegeneration.fsr3.coordinator;

import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicLong;
import java.util.concurrent.atomic.AtomicReference;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Manager;
import com.framegeneration.fsr3.FSR3Native;
import com.framegeneration.fsr3.OptimizedGLVulkanFSR;
import com.framegeneration.fsr3.SelfContainedNativeLoader;
import com.framegeneration.gpu.GPUProfileManager;
import com.mojang.blaze3d.platform.Window;
import net.minecraft.client.Minecraft;

/**
 * FSR3 Render Coordinator - resolves initialization conflicts and error recovery across multiple Mixins
 *
 * Strategy:
 * 1. Unified initialization entry point to avoid duplicate initialization
 * 2. Use atomic state machine to manage initialization stages
 * 3. Coordinate execution order across all Mixins
 * 4. Complete error recovery and degradation mechanism
 */
public class FSR3RenderCoordinator {

    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/Coordinator");
    private static volatile FSR3RenderCoordinator instance;

    public enum InitStage {
        NOT_STARTED,
        NATIVE_CHECKED,
        GPU_INIT,
        WINDOW_INIT,
        PIPELINE_INIT,
        RENDERER_INIT,
        READY,
        FAILED
    }

    /**
     * Degradation level enum
     */
    public enum DegradationLevel {
        NONE(0),           // Fully normal
        GRACEful(1),       // Graceful degradation (disable frame gen)
        MINIMAL(2),        // Minimal functionality (upscale only)
        FALLBACK(3),       // Fallback to basic implementation
        DISABLED(4);       // Fully disabled

        private final int level;

        DegradationLevel(int level) {
            this.level = level;
        }

        public int getLevel() {
            return level;
        }

        public boolean isWorseThan(DegradationLevel other) {
            return this.level > other.level;
        }
    }

    /**
     * Error type enum
     */
    public enum ErrorType {
        NATIVE_LOAD_FAILURE("Native library failed to load"),
        GPU_INIT_FAILURE("GPU initialization failed"),
        WINDOW_INIT_FAILURE("Window initialization failed"),
        PIPELINE_INIT_FAILURE("Render pipeline initialization failed"),
        RENDERER_INIT_FAILURE("Renderer initialization failed"),
        RESOLUTION_FAILURE("Resolution change handling failed"),
        FRAME_FAILURE("Frame processing failed"),
        MEMORY_FAILURE("Memory allocation failed"),
        DEVICE_LOST("Vulkan device lost"),
        UNKNOWN("Unknown error");

        private final String description;

        ErrorType(String description) {
            this.description = description;
        }

        public String getDescription() {
            return description;
        }
    }

    private final AtomicReference<InitStage> currentStage = new AtomicReference<>(InitStage.NOT_STARTED);
    private final AtomicInteger initAttempts = new AtomicInteger(0);
    private final AtomicLong lastInitAttemptTime = new AtomicLong(0);
    private final AtomicLong lastFailureTime = new AtomicLong(0);

    private static final int MAX_INIT_ATTEMPTS = 3;
    private static final long INIT_BACKOFF_MS = 5000;
    private static final long INIT_TIMEOUT_MS = 10000;
    private static final long RECOVERY_COOLDOWN_MS = 30000;

    // Error recovery related
    private final AtomicReference<DegradationLevel> degradationLevel = new AtomicReference<>(DegradationLevel.NONE);
    private final AtomicReference<ErrorType> lastErrorType = new AtomicReference<>(null);
    private final AtomicReference<String> lastErrorMessage = new AtomicReference<>(null);
    private final AtomicLong lastRecoveryAttemptTime = new AtomicLong(0);
    private final AtomicBoolean recoveryInProgress = new AtomicBoolean(false);
    private final AtomicInteger consecutiveFailures = new AtomicInteger(0);

    // Diagnostic information
    private final AtomicLong totalFrames = new AtomicLong(0);
    private final AtomicLong successfulFrames = new AtomicLong(0);
    private final AtomicLong failedFrames = new AtomicLong(0);
    private volatile long firstInitTime = 0;
    private volatile long lastSuccessfulFrameTime = 0;
    private volatile int renderWidth = 0;
    private volatile int renderHeight = 0;
    private volatile int displayWidth = 0;
    private volatile int displayHeight = 0;
    private volatile boolean frameGenerationEnabled = false;
    private volatile boolean zeroCopyEnabled = false;

    private FSR3RenderCoordinator() {}

    public static FSR3RenderCoordinator getInstance() {
        if (instance == null) {
            synchronized (FSR3RenderCoordinator.class) {
                if (instance == null) {
                    instance = new FSR3RenderCoordinator();
                }
            }
        }
        return instance;
    }

    /**
     * Check if initialization can be retried
     */
    public boolean canRetryInit() {
        int attempts = initAttempts.get();
        long currentTime = System.currentTimeMillis();
        long timeSinceLastFailure = currentTime - lastFailureTime.get();

        if (attempts >= MAX_INIT_ATTEMPTS && timeSinceLastFailure < INIT_BACKOFF_MS) {
            LOGGER.debug("Init backoff active: attempts={}, backoff_remaining={}ms",
                attempts, INIT_BACKOFF_MS - timeSinceLastFailure);
            return false;
        }
        return true;
    }

    /**
     * Get the current initialization stage
     */
    public InitStage getCurrentStage() {
        return currentStage.get();
    }

    /**
     * Check whether initialization is ready
     */
    public boolean isReady() {
        return currentStage.get() == InitStage.READY;
    }

    /**
     * Check whether the system is fully healthy
     */
    public boolean isHealthy() {
        DegradationLevel level = degradationLevel.get();
        return level == DegradationLevel.NONE || level == DegradationLevel.GRACEful;
    }

    /**
     * Check whether the Native library is available
     */
    public boolean isNativeAvailable() {
        return SelfContainedNativeLoader.isNativeLoaded() && FSR3Config.isEnabled();
    }

    /**
     * Pre-check stage - returns whether to continue
     */
    public boolean preCheck() {
        if (!isNativeAvailable()) {
            LOGGER.debug("Native not available or disabled");
            return false;
        }

        InitStage stage = currentStage.get();
        if (stage == InitStage.READY) {
            return true;
        }

        if (stage == InitStage.FAILED && !canRetryInit()) {
            return false;
        }

        // Attempt auto recovery
        if (stage == InitStage.FAILED && canRetryInit()) {
            LOGGER.info("Attempting automatic recovery from previous failure");
            return attemptRecovery();
        }

        return true;
    }

    /**
     * Attempt automatic recovery
     */
    private boolean attemptRecovery() {
        if (recoveryInProgress.get()) {
            return false;
        }

        long currentTime = System.currentTimeMillis();
        long timeSinceLastAttempt = currentTime - lastRecoveryAttemptTime.get();

        if (timeSinceLastAttempt < RECOVERY_COOLDOWN_MS) {
            return false;
        }

        if (!recoveryInProgress.compareAndSet(false, true)) {
            return false;
        }

        try {
            LOGGER.info("Starting automatic recovery (consecutive_failures={})",
                consecutiveFailures.get());

            // Reset failure count
            consecutiveFailures.set(0);

            // Reset state
            reset();

            // Attempt re-initialization
            return true;
        } finally {
            recoveryInProgress.set(false);
            lastRecoveryAttemptTime.set(System.currentTimeMillis());
        }
    }

    /**
     * Execute GPU initialization
     */
    public boolean initGPU() {
        if (currentStage.get().ordinal() >= InitStage.GPU_INIT.ordinal()) {
            return true;
        }

        if (!isNativeAvailable()) {
            recordError(ErrorType.NATIVE_LOAD_FAILURE, "Native not available");
            return false;
        }

        try {
            GPUProfileManager.getInstance().initializeOnRenderThread();
            if (currentStage.compareAndSet(InitStage.NATIVE_CHECKED, InitStage.GPU_INIT)) {
                LOGGER.debug("GPU initialization completed");
            }
            return true;
        } catch (Exception e) {
            LOGGER.warn("GPU initialization failed: {}", e.getMessage());
            recordError(ErrorType.GPU_INIT_FAILURE, e.getMessage());
            return false;
        }
    }

    /**
     * Execute window and resolution initialization
     */
    public boolean initWindow(Window window) {
        InitStage current = currentStage.get();
        if (current.ordinal() >= InitStage.WINDOW_INIT.ordinal()) {
            if (current == InitStage.READY) return true;
            if (checkResolutionChange(window)) {
                return updateResolution(window);
            }
            return true;
        }

        if (!isNativeAvailable()) {
            return false;
        }

        try {
            displayWidth = window.getWidth();
            displayHeight = window.getHeight();
            float renderScale = FSR3Manager.getRenderScaleStatic();
            if (renderScale <= 0) {
                renderScale = FSR3Config.getRenderScale();
            }
            renderWidth = (int)(displayWidth * renderScale);
            renderHeight = (int)(displayHeight * renderScale);
            frameGenerationEnabled = FSR3Manager.isFrameGenerationEnabledStatic();

            LOGGER.info("Window init: display={}x{}, render={}x{}, scale={}",
                displayWidth, displayHeight, renderWidth, renderHeight, renderScale);

            currentStage.set(InitStage.WINDOW_INIT);
            return true;
        } catch (Exception e) {
            LOGGER.error("Window initialization failed: {}", e.getMessage());
            recordError(ErrorType.WINDOW_INIT_FAILURE, e.getMessage());
            return false;
        }
    }

    /**
     * Check whether resolution has changed
     */
    private boolean checkResolutionChange(Window window) {
        int newWidth = window.getWidth();
        int newHeight = window.getHeight();
        return newWidth != displayWidth || newHeight != displayHeight;
    }

    /**
     * Update resolution
     */
    public boolean updateResolution(Window window) {
        int newWidth = window.getWidth();
        int newHeight = window.getHeight();

        if (newWidth == displayWidth && newHeight == displayHeight) {
            return true;
        }

        LOGGER.info("Resolution changed: {}x{} -> {}x{}",
            displayWidth, displayHeight, newWidth, newHeight);

        displayWidth = newWidth;
        displayHeight = newHeight;
        float renderScale = FSR3Manager.getRenderScaleStatic();
        if (renderScale <= 0) {
            renderScale = FSR3Config.getRenderScale();
        }
        renderWidth = (int)(displayWidth * renderScale);
        renderHeight = (int)(displayHeight * renderScale);

        try {
            FSR3Native.updateFSR3ContextDimensions(renderWidth, renderHeight, displayWidth, displayHeight);
            LOGGER.info("Native resolution updated");
        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("Native not ready for resolution update: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            LOGGER.error("Failed to update native resolution: {}", e.getMessage());
            recordError(ErrorType.RESOLUTION_FAILURE, e.getMessage());
            return false;
        }

        resetRendererState();
        return true;
    }

    /**
     * Reset renderer state
     */
    public void resetRendererState() {
        LOGGER.debug("Resetting renderer state for re-initialization");
        InitStage current = currentStage.get();
        if (current.ordinal() > InitStage.WINDOW_INIT.ordinal()) {
            currentStage.set(InitStage.WINDOW_INIT);
        }
    }

    /**
     * Execute renderer initialization
     */
    public boolean initRenderers() {
        InitStage current = currentStage.get();
        if (current == InitStage.READY) {
            return true;
        }

        if (current.ordinal() < InitStage.WINDOW_INIT.ordinal()) {
            LOGGER.warn("Cannot init renderers: window not initialized (stage={})", current);
            return false;
        }

        if (!isNativeAvailable()) {
            return false;
        }

        if (!canRetryInit()) {
            return false;
        }

        long currentTime = System.currentTimeMillis();
        long timeSinceLastAttempt = currentTime - lastInitAttemptTime.get();

        if (timeSinceLastAttempt < 100) {
            return currentStage.get() == InitStage.READY;
        }

        initAttempts.incrementAndGet();
        lastInitAttemptTime.set(currentTime);

        if (firstInitTime == 0) {
            firstInitTime = currentTime;
        }

        try {
            // Phase 1: Initialize FSR3Manager
            if (!FSR3Manager.getInstance().isInitialized()) {
                LOGGER.debug("Initializing FSR3 Manager...");
                FSR3Manager.initializeFSR3Static(renderWidth, renderHeight, displayWidth, displayHeight);

                if (!FSR3Manager.getInstance().isInitialized()) {
                    throw new RuntimeException("FSR3Manager failed to initialize");
                }
            }

            if (currentStage.compareAndSet(InitStage.WINDOW_INIT, InitStage.PIPELINE_INIT)) {
                LOGGER.debug("Pipeline init stage reached");
            }

            // Phase 2: Initialize OptimizedGLVulkanFSR
            OptimizedGLVulkanFSR optimizedFSR = OptimizedGLVulkanFSR.getInstance();
            if (!optimizedFSR.isInitialized()) {
                boolean success = optimizedFSR.initialize(
                    renderWidth, renderHeight,
                    displayWidth, displayHeight,
                    frameGenerationEnabled
                );

                if (success) {
                    zeroCopyEnabled = optimizedFSR.isZeroCopyEnabled();
                    LOGGER.info("OptimizedGLVulkanFSR initialized: zeroCopy={}", zeroCopyEnabled);
                } else {
                    LOGGER.warn("OptimizedGLVulkanFSR.initialize() returned false, attempting graceful degradation");
                    // Attempt degradation
                    handleDegradation(DegradationLevel.GRACEful);
                }
            }

            // Phase 3: Complete
            if (currentStage.compareAndSet(InitStage.PIPELINE_INIT, InitStage.READY)) {
                LOGGER.info("FSR3 Render Coordinator: READY (attempts={}, total_time={}ms)",
                    initAttempts.get(), currentTime - firstInitTime);
                initAttempts.set(0);
                clearError();
            }

            return currentStage.get() == InitStage.READY;

        } catch (UnsatisfiedLinkError e) {
            lastFailureTime.set(System.currentTimeMillis());
            consecutiveFailures.incrementAndGet();
            recordError(ErrorType.NATIVE_LOAD_FAILURE, e.getMessage());
            handleDegradation(DegradationLevel.FALLBACK);
            LOGGER.error("Native link error during renderer init: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            lastFailureTime.set(System.currentTimeMillis());
            consecutiveFailures.incrementAndGet();
            LOGGER.warn("Renderer initialization failed (attempt {}): {}",
                initAttempts.get(), e.getMessage(), e);
            recordError(ErrorType.RENDERER_INIT_FAILURE, e.getMessage());

            // Determine degradation level based on consecutive failures
            if (consecutiveFailures.get() >= 2) {
                handleDegradation(DegradationLevel.GRACEful);
            }

            return false;
        }
    }

    /**
     * Record an error
     */
    private void recordError(ErrorType type, String message) {
        lastErrorType.set(type);
        lastErrorMessage.set(message);
        LOGGER.error("FSR3 Error [{}]: {}", type.getDescription(), message);
    }

    /**
     * Clear error state
     */
    private void clearError() {
        lastErrorType.set(null);
        lastErrorMessage.set(null);
    }

    /**
     * Handle degradation
     */
    private void handleDegradation(DegradationLevel newLevel) {
        DegradationLevel current = degradationLevel.get();
        if (newLevel.isWorseThan(current)) {
            LOGGER.warn("Degradation level change: {} -> {}", current, newLevel);
            degradationLevel.set(newLevel);

            // Execute degradation operation
            switch (newLevel) {
                case GRACEful:
                    // Disable frame gen, keep upscaling
                    frameGenerationEnabled = false;
                    LOGGER.info("Degraded to graceful mode: frame generation disabled");
                    break;
                case MINIMAL:
                    // Keep only basic functionality
                    LOGGER.info("Degraded to minimal mode: reducing quality settings");
                    // Disable frame generation
                    FSR3Config.setFrameGenerationEnabled(false);
                    // Reduce render scale
                    FSR3Config.setRenderScale(0.5);
                    // Disable advanced features
                    FSR3Config.setReactiveMaskEnabled(false);
                    FSR3Config.setUISeparationEnabled(false);
                    break;
                case FALLBACK:
                    // Fallback to basic implementation
                    LOGGER.info("Degraded to fallback mode: using basic FSR1 only");
                    // Switch to FSR1
                    FSR3Config.setFSRVersion(1);
                    // Disable all advanced features
                    FSR3Config.setFrameGenerationEnabled(false);
                    FSR3Config.setReactiveMaskEnabled(false);
                    FSR3Config.setUISeparationEnabled(false);
                    FSR3Config.setZeroCopyEnabled(false);
                    break;
                case DISABLED:
                    // Fully disable
                    LOGGER.info("Degraded to disabled: FSR3 fully disabled");
                    currentStage.set(InitStage.FAILED);
                    break;
                default:
                    break;
            }
        }
    }

    /**
     * Execute beginFrame
     */
    public void beginFrame() {
        if (!isReady()) return;

        totalFrames.incrementAndGet();

        try {
            OptimizedGLVulkanFSR optimizedFSR = OptimizedGLVulkanFSR.getInstance();
            if (optimizedFSR.isInitialized()) {
                optimizedFSR.beginFrame();
                successfulFrames.incrementAndGet();
                lastSuccessfulFrameTime = System.currentTimeMillis();
                return;
            }

            OptimizedGLVulkanFSR renderer = OptimizedGLVulkanFSR.getInstance();
            if (renderer.isInitialized()) {
                renderer.beginFrame();
                successfulFrames.incrementAndGet();
                lastSuccessfulFrameTime = System.currentTimeMillis();
            }
        } catch (Exception e) {
            failedFrames.incrementAndGet();
            LOGGER.debug("beginFrame failed: {}", e.getMessage());

            // If too many consecutive failures, trigger degradation
            if (consecutiveFailures.incrementAndGet() >= 5) {
                LOGGER.warn("Multiple consecutive frame failures, triggering degradation");
                handleDegradation(DegradationLevel.GRACEful);
                consecutiveFailures.set(0);
            }
        }
    }

    /**
     * Execute endFrame
     */
    public void endFrame() {
        if (!isReady()) return;

        try {
            OptimizedGLVulkanFSR optimizedFSR = OptimizedGLVulkanFSR.getInstance();
            if (optimizedFSR.isInitialized()) {
                optimizedFSR.endFrame();
                return;
            }

            OptimizedGLVulkanFSR renderer = OptimizedGLVulkanFSR.getInstance();
            if (renderer.isInitialized()) {
                renderer.endFrame();
            }
        } catch (Exception e) {
            LOGGER.debug("endFrame failed: {}", e.getMessage());
        }
    }

    /**
     * Reset all state
     */
    public void reset() {
        LOGGER.info("Resetting FSR3 Render Coordinator");
        currentStage.set(InitStage.NOT_STARTED);
        initAttempts.set(0);
        lastInitAttemptTime.set(0);
        lastFailureTime.set(0);
        degradationLevel.set(DegradationLevel.NONE);
        clearError();
        frameGenerationEnabled = FSR3Manager.isFrameGenerationEnabledStatic();
    }

    /**
     * Clean up resources
     */
    public void cleanup() {
        LOGGER.info("Cleaning up FSR3 Render Coordinator");

        try {
            OptimizedGLVulkanFSR renderer = OptimizedGLVulkanFSR.getInstance();
            if (renderer != null) {
                renderer.cleanup();
            }
        } catch (Exception e) {
            LOGGER.error("Renderer cleanup failed: {}", e.getMessage());
        }

        try {
            OptimizedGLVulkanFSR optimizedFSR = OptimizedGLVulkanFSR.getInstance();
            if (optimizedFSR != null && optimizedFSR.isInitialized()) {
                optimizedFSR.cleanup();
            }
        } catch (Exception e) {
            LOGGER.error("OptimizedFSR cleanup failed: {}", e.getMessage());
        }

        try {
            FSR3Manager manager = FSR3Manager.getInstance();
            if (manager != null) {
                manager.shutdown();
            }
        } catch (Exception e) {
            LOGGER.error("FSR3Manager cleanup failed: {}", e.getMessage());
        }

        reset();
    }

    // ==================== Getters and Diagnostic Interface ====================

    /**
     * Get the rendering resolution
     */
    public int getRenderWidth() { return renderWidth; }
    public int getRenderHeight() { return renderHeight; }
    public int getDisplayWidth() { return displayWidth; }
    public int getDisplayHeight() { return displayHeight; }

    /**
     * Get the degradation level
     */
    public DegradationLevel getDegradationLevel() {
        return degradationLevel.get();
    }

    /**
     * Get the last error type
     */
    public ErrorType getLastErrorType() {
        return lastErrorType.get();
    }

    /**
     * Get the last error message
     */
    public String getLastErrorMessage() {
        return lastErrorMessage.get();
    }

    /**
     * Check whether zero-copy is enabled
     */
    public boolean isZeroCopyEnabled() {
        return zeroCopyEnabled;
    }

    /**
     * Check whether frame generation is enabled
     */
    public boolean isFrameGenerationEnabled() {
        return frameGenerationEnabled && degradationLevel.get().getLevel() < DegradationLevel.GRACEful.getLevel();
    }

    /**
     * Get diagnostic information
     */
    public DiagnosticInfo getDiagnosticInfo() {
        return new DiagnosticInfo(
            currentStage.get(),
            degradationLevel.get(),
            lastErrorType.get(),
            lastErrorMessage.get(),
            totalFrames.get(),
            successfulFrames.get(),
            failedFrames.get(),
            initAttempts.get(),
            renderWidth,
            renderHeight,
            displayWidth,
            displayHeight,
            zeroCopyEnabled,
            frameGenerationEnabled,
            firstInitTime > 0 ? System.currentTimeMillis() - firstInitTime : 0,
            lastSuccessfulFrameTime > 0 ? System.currentTimeMillis() - lastSuccessfulFrameTime : 0
        );
    }

    /**
     * Diagnostic information data class
     */
    public static class DiagnosticInfo {
        public final InitStage stage;
        public final DegradationLevel degradationLevel;
        public final ErrorType lastErrorType;
        public final String lastErrorMessage;
        public final long totalFrames;
        public final long successfulFrames;
        public final long failedFrames;
        public final int initAttempts;
        public final int renderWidth;
        public final int renderHeight;
        public final int displayWidth;
        public final int displayHeight;
        public final boolean zeroCopyEnabled;
        public final boolean frameGenerationEnabled;
        public final long uptimeMs;
        public final long timeSinceLastFrame;

        public DiagnosticInfo(
            InitStage stage,
            DegradationLevel degradationLevel,
            ErrorType lastErrorType,
            String lastErrorMessage,
            long totalFrames,
            long successfulFrames,
            long failedFrames,
            int initAttempts,
            int renderWidth,
            int renderHeight,
            int displayWidth,
            int displayHeight,
            boolean zeroCopyEnabled,
            boolean frameGenerationEnabled,
            long uptimeMs,
            long timeSinceLastFrame
        ) {
            this.stage = stage;
            this.degradationLevel = degradationLevel;
            this.lastErrorType = lastErrorType;
            this.lastErrorMessage = lastErrorMessage;
            this.totalFrames = totalFrames;
            this.successfulFrames = successfulFrames;
            this.failedFrames = failedFrames;
            this.initAttempts = initAttempts;
            this.renderWidth = renderWidth;
            this.renderHeight = renderHeight;
            this.displayWidth = displayWidth;
            this.displayHeight = displayHeight;
            this.zeroCopyEnabled = zeroCopyEnabled;
            this.frameGenerationEnabled = frameGenerationEnabled;
            this.uptimeMs = uptimeMs;
            this.timeSinceLastFrame = timeSinceLastFrame;
        }

        public float getSuccessRate() {
            if (totalFrames == 0) return 100.0f;
            return (float) successfulFrames / totalFrames * 100.0f;
        }

        @Override
        public String toString() {
            return String.format(
                "FSR3 Diagnostic:\n" +
                "  Stage: %s\n" +
                "  Degradation: %s\n" +
                "  Error: %s - %s\n" +
                "  Frames: %d total, %d success, %d failed (%.1f%%)\n" +
                "  Init Attempts: %d\n" +
                "  Resolution: %dx%d (render) -> %dx%d (display)\n" +
                "  Features: zeroCopy=%s, frameGen=%s\n" +
                "  Uptime: %dms, Last Frame: %dms ago",
                stage, degradationLevel,
                lastErrorType != null ? lastErrorType.name() : "none",
                lastErrorMessage != null ? lastErrorMessage : "none",
                totalFrames, successfulFrames, failedFrames, getSuccessRate(),
                initAttempts,
                renderWidth, renderHeight, displayWidth, displayHeight,
                zeroCopyEnabled, frameGenerationEnabled,
                uptimeMs, timeSinceLastFrame
            );
        }
    }
}

