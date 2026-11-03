package com.framegeneration.fsr3;

import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicLong;
import java.util.concurrent.atomic.AtomicReference;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Constants;

/**
 * @brief EnhancedSemaphoreManager - manager for framegeneration
 * @details Provides functionality for the EnhancedSemaphoreManager module.
 */
public class EnhancedSemaphoreManager {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/EnhancedSemaphoreManager");
    private static class Holder {
        private static final EnhancedSemaphoreManager INSTANCE = new EnhancedSemaphoreManager();
    }

    public static EnhancedSemaphoreManager getInstance() {
        return Holder.INSTANCE;
    }

    public enum RenderMode {
        ZERO_COPY,
        FALLBACK_COPY,
        PURE_OPENGL_FSR1,
        NATIVE_RENDER
    }

    private final AtomicReference<RenderMode> currentMode = new AtomicReference<>(RenderMode.NATIVE_RENDER);
    private final AtomicReference<RenderMode> previousMode = new AtomicReference<>(RenderMode.NATIVE_RENDER);

    private final AtomicBoolean zeroCopySupported = new AtomicBoolean(false);
    private final AtomicBoolean semaphoreSupported = new AtomicBoolean(false);
    private final AtomicBoolean memoryObjectSupported = new AtomicBoolean(false);

    private final AtomicInteger consecutiveFailures = new AtomicInteger(0);
    private final AtomicLong lastFailureTime = new AtomicLong(0);
    private final AtomicLong lastSuccessfulFrame = new AtomicLong(0);

    private static final int MAX_CONSECUTIVE_FAILURES = 3;
    private static final long FAILURE_COOLDOWN_MS = 5000;
    private static final long SEMAPHORE_TIMEOUT_MS = 100;

    private final AtomicBoolean fallbackActive = new AtomicBoolean(false);
    private volatile String fallbackReason = "None";

    private volatile long totalFrames = 0;
    private volatile long successfulZeroCopyFrames = 0;
    private volatile long successfulFallbackFrames = 0;
    private volatile long successfulNativeRenderFrames = 0;
    private volatile long totalFailures = 0;

    private volatile boolean debugMode = false;
    private volatile boolean autoRecoveryEnabled = true;

    private EnhancedSemaphoreManager() {
    }

    public void initialize(boolean zeroCopy, boolean semaphore, boolean memoryObject) {
        zeroCopySupported.set(zeroCopy);
        semaphoreSupported.set(semaphore);
        memoryObjectSupported.set(memoryObject);

        if (zeroCopy && semaphore && memoryObject) {
            currentMode.set(RenderMode.ZERO_COPY);
            LOGGER.info("Initial mode: Zero Copy (all features supported)");
        } else if (semaphore) {
            currentMode.set(RenderMode.FALLBACK_COPY);
            LOGGER.info("Initial mode: Fallback Copy (semaphore supported, memory object unavailable)");
        } else {
            currentMode.set(RenderMode.PURE_OPENGL_FSR1);
            LOGGER.info("Initial mode: Pure OpenGL FSR1 (no Vulkan interop available)");
        }

        LOGGER.info("EnhancedSemaphoreManager initialized");
        LOGGER.info("  ZeroCopy: {}", zeroCopySupported.get());
        LOGGER.info("  Semaphore: {}", semaphoreSupported.get());
        LOGGER.info("  MemoryObject: {}", memoryObjectSupported.get());
    }

    public boolean canUseZeroCopy() {
        return zeroCopySupported.get() && semaphoreSupported.get() && memoryObjectSupported.get();
    }

    public boolean canUseSemaphore() {
        return semaphoreSupported.get();
    }

    public void onFrameStart() {
        if (debugMode) {
            LOGGER.debug("Frame {} started, mode: {}", totalFrames + 1, currentMode.get());
        }
    }

    public void onFrameSuccess() {
        consecutiveFailures.set(0);
        lastSuccessfulFrame.set(System.currentTimeMillis());
        totalFrames++;

        switch (currentMode.get()) {
            case ZERO_COPY:
                successfulZeroCopyFrames++;
                break;
            case FALLBACK_COPY:
                successfulFallbackFrames++;
                break;
            case PURE_OPENGL_FSR1:
            case NATIVE_RENDER:
                successfulNativeRenderFrames++;
                break;
        }

        if (fallbackActive.get()) {
            attemptRecovery();
        }
    }

    public void onFrameFailure(String reason) {
        consecutiveFailures.incrementAndGet();
        lastFailureTime.set(System.currentTimeMillis());
        totalFailures++;

        LOGGER.warn("Frame failure: {} (consecutive failures: {})", reason, consecutiveFailures.get());

        if (autoRecoveryEnabled && consecutiveFailures.get() >= MAX_CONSECUTIVE_FAILURES) {
            triggerFallback(reason);
        }
    }

    public void onSemaphoreWaitTimeout() {
        String reason = "Semaphore wait timed out";
        consecutiveFailures.incrementAndGet();
        lastFailureTime.set(System.currentTimeMillis());

        LOGGER.error("Semaphore wait timeout (consecutive: {})", consecutiveFailures.get());

        if (autoRecoveryEnabled && consecutiveFailures.get() >= MAX_CONSECUTIVE_FAILURES) {
            triggerFallback(reason);
        }
    }

    private void attemptRecovery() {
        long timeSinceLastFailure = System.currentTimeMillis() - lastFailureTime.get();

        if (timeSinceLastFailure >= FAILURE_COOLDOWN_MS) {
            if (previousMode.get() == RenderMode.ZERO_COPY && canUseZeroCopy()) {
                LOGGER.info("Attempting recovery to Zero Copy mode...");
                currentMode.set(RenderMode.ZERO_COPY);
                fallbackActive.set(false);
                fallbackReason = "None";
                LOGGER.info("Recovery successful");
            }
        }
    }

    private void triggerFallback(String reason) {
        LOGGER.error("Triggering fallback: {}", reason);

        previousMode.set(currentMode.get());

        if (currentMode.get() == RenderMode.ZERO_COPY) {
            if (canUseSemaphore()) {
                currentMode.set(RenderMode.FALLBACK_COPY);
                fallbackReason = "Zero copy failed: " + reason;
            } else {
                currentMode.set(RenderMode.PURE_OPENGL_FSR1);
                fallbackReason = "Semaphore not supported: " + reason;
            }
        } else if (currentMode.get() == RenderMode.FALLBACK_COPY) {
            currentMode.set(RenderMode.PURE_OPENGL_FSR1);
            fallbackReason = "Fallback copy failed: " + reason;
        } else if (currentMode.get() == RenderMode.PURE_OPENGL_FSR1) {
            currentMode.set(RenderMode.NATIVE_RENDER);
            fallbackReason = "Pure FSR1 failed: " + reason;
        }

        fallbackActive.set(true);
        consecutiveFailures.set(0);

        LOGGER.warn("Fallback triggered: mode={} (reason: {})", currentMode.get(), fallbackReason);
    }

    public RenderMode getCurrentMode() {
        return currentMode.get();
    }

    public boolean isFallbackActive() {
        return fallbackActive.get();
    }

    public String getFallbackReason() {
        return fallbackReason;
    }

    public void forceMode(RenderMode mode) {
        LOGGER.info("Force mode: {} -> {}", currentMode.get(), mode);
        currentMode.set(mode);
        previousMode.set(mode);
    }

    public void setDebugMode(boolean enabled) {
        debugMode = enabled;
    }

    public void setAutoRecoveryEnabled(boolean enabled) {
        autoRecoveryEnabled = enabled;
        LOGGER.info("Auto recovery: {}", enabled ? "enabled" : "disabled");
    }

    public long getTotalFrames() {
        return totalFrames;
    }

    public long getSuccessfulZeroCopyFrames() {
        return successfulZeroCopyFrames;
    }

    public long getSuccessfulFallbackFrames() {
        return successfulFallbackFrames;
    }

    public long getTotalFailures() {
        return totalFailures;
    }

    public double getSuccessRate() {
        long total = totalFrames + totalFailures;
        if (total == 0) return 0.0;
        return (double) totalFrames / total * 100.0;
    }

    public int getConsecutiveFailures() {
        return consecutiveFailures.get();
    }

    public String getStatusReport() {
        StringBuilder sb = new StringBuilder();
        sb.append("EnhancedSemaphoreManager Status Report\n");
        sb.append("================================\n");
        sb.append("Current mode: ").append(currentMode.get()).append("\n");
        sb.append("Fallback active: ").append(fallbackActive.get() ? "Yes" : "No").append("\n");
        sb.append("Fallback reason: ").append(fallbackReason).append("\n");
        sb.append("--------------------------------\n");
        sb.append("Zero copy supported: ").append(zeroCopySupported.get()).append("\n");
        sb.append("Semaphore supported: ").append(semaphoreSupported.get()).append("\n");
        sb.append("Memory object supported: ").append(memoryObjectSupported.get()).append("\n");
        sb.append("--------------------------------\n");
        sb.append("Total frames: ").append(totalFrames).append("\n");
        sb.append("Zero copy frames: ").append(successfulZeroCopyFrames).append("\n");
        sb.append("Fallback frames: ").append(successfulFallbackFrames).append("\n");
        sb.append("Native render frames: ").append(successfulNativeRenderFrames).append("\n");
        sb.append("Total failures: ").append(totalFailures).append("\n");
        sb.append("Success rate: ").append(String.format("%.2f%%", getSuccessRate())).append("\n");
        sb.append("Consecutive failures: ").append(consecutiveFailures.get()).append("\n");
        sb.append("================================\n");
        return sb.toString();
    }

    public void printStatusReport() {
        LOGGER.info(getStatusReport());
    }

    public void reset() {
        currentMode.set(RenderMode.NATIVE_RENDER);
        previousMode.set(RenderMode.NATIVE_RENDER);
        fallbackActive.set(false);
        fallbackReason = "None";
        consecutiveFailures.set(0);
        lastFailureTime.set(0);
        totalFrames = 0;
        successfulZeroCopyFrames = 0;
        successfulFallbackFrames = 0;
        successfulNativeRenderFrames = 0;
        totalFailures = 0;
        LOGGER.info("EnhancedSemaphoreManager reset to defaults");
    }

    public static class SemaphoreGuard implements AutoCloseable {
        private final EnhancedSemaphoreManager manager;
        private final long startTime;
        private final String operation;

        public SemaphoreGuard(EnhancedSemaphoreManager manager, String operation) {
            this.manager = manager;
            this.operation = operation;
            this.startTime = System.currentTimeMillis();
            manager.onFrameStart();
        }

        @Override
        public void close() {
            long elapsed = System.currentTimeMillis() - startTime;

            if (elapsed > SEMAPHORE_TIMEOUT_MS) {
                LOGGER.warn("SemaphoreGuard {} exceeded timeout: {}ms", operation, elapsed);
                manager.onSemaphoreWaitTimeout();
            } else {
                manager.onFrameSuccess();
            }
        }

        public void success() {
            manager.onFrameSuccess();
        }

        public void failure(String reason) {
            manager.onFrameFailure(reason);
        }
    }

    public SemaphoreGuard guard(String operation) {
        return new SemaphoreGuard(this, operation);
    }
}
