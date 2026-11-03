package com.framegeneration.fsr3.degradation;

import java.util.concurrent.ConcurrentLinkedQueue;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicLong;
import java.util.concurrent.atomic.AtomicReference;

import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.fallback.FSR3FallbackManager;

/**
 * Manages render mode degradation (zero-copy → standard → minimal → disabled).
 * Extracted from OptimizedGLVulkanFSR.
 *
 * <p>Thread-safe: uses atomic references and a concurrent queue for event history.
 */
public class DegradationManager {

    /**
     * Callbacks that the DegradationManager needs from its host (OptimizedGLVulkanFSR).
     */
    public interface Host {
        /** Clean up zero-copy Vulkan resources. */
        void cleanupZeroCopyResources();
        /** Initialize standard-mode resources after falling back from zero-copy. */
        void initializeStandardResources();
        /** Clean up just the 4 frame buffers (lowRes, depth, output, history) without full teardown. */
        void cleanupFrameBuffers();
        /** Full cleanup of all resources (calls the host's main cleanup method). */
        void doFullCleanup();
        /** Disable zero-copy flags. */
        void disableZeroCopy();
        /** Handle a critical error through the GL-Vulkan interop layer. */
        void handleCriticalError(Exception e, String context);
        /** Return whether the host is initialized. */
        boolean isHostInitialized();
        /** Set host initialization state. */
        void setHostInitialized(boolean value);
    }

    // -------------------------------------------------------------------------
    // Render mode enum
    // -------------------------------------------------------------------------

    public enum RenderMode {
        ZERO_COPY("Zero-copy mode", "Vulkan shared texture + semaphore sync", 3),
        STANDARD("Standard mode", "OpenGL texture copy + shader processing", 2),
        MINIMAL("Minimal mode", "Basic rendering only, no FSR", 1),
        DISABLED("Disabled mode", "FSR fully disabled", 0);

        private final String name;
        private final String description;
        private final int level;

        RenderMode(String name, String description, int level) {
            this.name = name;
            this.description = description;
            this.level = level;
        }

        public String getName() { return name; }
        public String getDescription() { return description; }
        public int getLevel() { return level; }

        public boolean isHigherThan(RenderMode other) {
            return this.level > other.level;
        }

        public boolean isLowerThan(RenderMode other) {
            return this.level < other.level;
        }
    }

    // -------------------------------------------------------------------------
    // Status snapshot
    // -------------------------------------------------------------------------

    public static class DegradationStatus {
        public final RenderMode currentMode;
        public final RenderMode previousMode;
        public final String reason;
        public final long degradationTime;
        public final int degradationCount;
        public final boolean isDegraded;
        public final long uptimeMs;

        private DegradationStatus(RenderMode current, RenderMode previous, String reason,
                                  long time, int count, boolean degraded, long uptime) {
            this.currentMode = current;
            this.previousMode = previous;
            this.reason = reason;
            this.degradationTime = time;
            this.degradationCount = count;
            this.isDegraded = degraded;
            this.uptimeMs = uptime;
        }

        public String getSummary() {
            StringBuilder sb = new StringBuilder();
            sb.append("=== Renderer Degradation Status ===\n");
            sb.append("Current mode: ").append(currentMode.getName()).append("\n");
            sb.append("Mode description: ").append(currentMode.getDescription()).append("\n");
            sb.append("Is degraded: ").append(isDegraded ? "Yes" : "No").append("\n");
            if (isDegraded) {
                sb.append("Degradation reason: ").append(reason).append("\n");
                sb.append("Degradation time: ").append(new java.util.Date(degradationTime)).append("\n");
                sb.append("Previous mode: ").append(previousMode.getName()).append("\n");
            }
            sb.append("Total degradations: ").append(degradationCount).append(" times\n");
            sb.append("Uptime: ").append(uptimeMs / 1000).append(" seconds\n");
            return sb.toString();
        }
    }

    // -------------------------------------------------------------------------
    // Internal event record
    // -------------------------------------------------------------------------

    private static class DegradationEvent {
        final long timestamp;
        final RenderMode fromMode;
        final RenderMode toMode;
        final String reason;
        final String triggerMethod;

        DegradationEvent(RenderMode from, RenderMode to, String reason, String method) {
            this.timestamp = System.currentTimeMillis();
            this.fromMode = from;
            this.toMode = to;
            this.reason = reason;
            this.triggerMethod = method;
        }
    }

    // -------------------------------------------------------------------------
    // State
    // -------------------------------------------------------------------------

    private final AtomicReference<RenderMode> currentRenderMode = new AtomicReference<>(RenderMode.ZERO_COPY);
    private final AtomicReference<RenderMode> previousRenderMode = new AtomicReference<>(null);
    private final AtomicLong degradationTime = new AtomicLong(0);
    private final AtomicInteger degradationCount = new AtomicInteger(0);
    private final AtomicLong initializationTime = new AtomicLong(0);
    private final AtomicReference<String> degradationReason = new AtomicReference<>("");
    private final ConcurrentLinkedQueue<DegradationEvent> degradationHistory = new ConcurrentLinkedQueue<>();
    private static final int MAX_DEGRADATION_HISTORY = 20;

    private final Host host;

    // -------------------------------------------------------------------------
    // Construction
    // -------------------------------------------------------------------------

    public DegradationManager(Host host) {
        this.host = host;
        this.initializationTime.set(System.currentTimeMillis());
    }

    // -------------------------------------------------------------------------
    // Public API — degradation triggers
    // -------------------------------------------------------------------------

    public boolean degradeToStandardMode(String reason) {
        return degradeToMode(RenderMode.STANDARD, reason, "degradeToStandardMode");
    }

    public boolean degradeToMinimalMode(String reason) {
        return degradeToMode(RenderMode.MINIMAL, reason, "degradeToMinimalMode");
    }

    public boolean disableFSR(String reason) {
        return degradeToMode(RenderMode.DISABLED, reason, "disableFSR");
    }

    // -------------------------------------------------------------------------
    // Public API — status queries
    // -------------------------------------------------------------------------

    public DegradationStatus getDegradationStatus() {
        long uptime = initializationTime.get() > 0 ?
            System.currentTimeMillis() - initializationTime.get() : 0;

        return new DegradationStatus(
            currentRenderMode.get(),
            previousRenderMode.get(),
            degradationReason.get(),
            degradationTime.get(),
            degradationCount.get(),
            degradationCount.get() > 0,
            uptime
        );
    }

    public RenderMode getCurrentRenderMode() {
        return currentRenderMode.get();
    }

    public boolean isDegraded() {
        return degradationCount.get() > 0;
    }

    public String getDegradationHistory() {
        StringBuilder sb = new StringBuilder();
        sb.append("=== Degradation History ===\n");
        sb.append("Current mode: ").append(currentRenderMode.get().getName()).append("\n");
        sb.append("Total degradations: ").append(degradationCount.get()).append(" times\n\n");

        if (degradationHistory.isEmpty()) {
            sb.append("No degradation events\n");
        } else {
            int count = 0;
            for (DegradationEvent event : degradationHistory) {
                sb.append(String.format("[%d] %s -> %s\n",
                    ++count,
                    event.fromMode.getName(),
                    event.toMode.getName()));
                sb.append("    Reason: ").append(event.reason).append("\n");
                sb.append("    Trigger: ").append(event.triggerMethod).append("\n");
                sb.append("    Time: ").append(new java.util.Date(event.timestamp)).append("\n\n");
            }
        }

        return sb.toString();
    }

    public void resetDegradationState() {
        FSR3Logger.warn("Resetting degradation state...");
        currentRenderMode.set(RenderMode.ZERO_COPY);
        previousRenderMode.set(null);
        degradationReason.set("");
        degradationTime.set(0);
        degradationHistory.clear();
        FSR3Logger.info("Degradation state reset completed");
    }

    // -------------------------------------------------------------------------
    // Exception handler with automatic degradation cascade
    // -------------------------------------------------------------------------

    public void handleRenderException(Exception e, String context) {
        FSR3Logger.error(" [{}]: {}", context, e.getMessage());

        host.handleCriticalError(e, context);

        RenderMode current = currentRenderMode.get();

        if (current == RenderMode.ZERO_COPY) {
            FSR3Logger.warn("Zero-copy mode error, degrading to standard mode");
            degradeToStandardMode(context + ": " + e.getMessage());
        } else if (current == RenderMode.STANDARD) {
            FSR3Logger.warn("Standard mode error, degrading to minimal mode");
            degradeToMinimalMode(context + ": " + e.getMessage());
        } else if (current == RenderMode.MINIMAL) {
            FSR3Logger.error("Minimal mode error, disabling FSR completely");
            disableFSR(context + ": " + e.getMessage());
        }
    }

    // -------------------------------------------------------------------------
    // Core degradation logic
    // -------------------------------------------------------------------------

    private boolean degradeToMode(RenderMode targetMode, String reason, String triggerMethod) {
        if (reason == null || reason.trim().isEmpty()) {
            reason = "";
        }

        RenderMode currentMode = currentRenderMode.get();

        if (currentMode == targetMode) {
            FSR3Logger.debug("Already in {} mode, skipping degradation", targetMode.getName());
            return true;
        }

        if (targetMode.isHigherThan(currentMode)) {
            FSR3Logger.warn("Invalid degradation: cannot upgrade from {} to {}", currentMode.getName(), targetMode.getName());
            return false;
        }

        FSR3Logger.warn("========== RENDER MODE DEGRADATION ==========");
        FSR3Logger.warn("Degrading from {} to {}", currentMode.getName(), targetMode.getName());
        FSR3Logger.warn("Reason: {}", reason);
        FSR3Logger.warn("Trigger: {}", triggerMethod);
        FSR3Logger.warn("============================================");

        boolean success = currentRenderMode.compareAndSet(currentMode, targetMode);

        if (success) {
            previousRenderMode.set(currentMode);
            degradationReason.set(reason);
            degradationTime.set(System.currentTimeMillis());
            degradationCount.incrementAndGet();

            DegradationEvent event = new DegradationEvent(currentMode, targetMode, reason, triggerMethod);
            degradationHistory.offer(event);

            while (degradationHistory.size() > MAX_DEGRADATION_HISTORY) {
                degradationHistory.poll();
            }

            switch (targetMode) {
                case STANDARD:
                    performDegradationToStandard(reason);
                    break;
                case MINIMAL:
                    performDegradationToMinimal(reason);
                    break;
                case DISABLED:
                    performDegradationToDisabled(reason);
                    break;
                default:
                    break;
            }

            FSR3FallbackManager.fallbackOneLevel(reason, FSR3FallbackManager.ErrorType.FSR_DISPATCH_ERROR);

            return true;
        }

        FSR3Logger.warn("Degradation CAS failed: concurrent modification");
        return false;
    }

    // -------------------------------------------------------------------------
    // Degradation action implementations
    // -------------------------------------------------------------------------

    private void performDegradationToStandard(String reason) {
        FSR3Logger.info("Performing degradation to standard mode...");

        try {
            host.cleanupZeroCopyResources();
            host.disableZeroCopy();

            host.initializeStandardResources();

            FSR3Logger.info("Degradation to standard mode completed");
        } catch (Exception e) {
            FSR3Logger.error("Degradation to standard mode failed: {}", e.getMessage());
            host.handleCriticalError(e, "performDegradationToStandard");
            degradeToMinimalMode("Degradation failed: " + e.getMessage());
        }
    }

    private void performDegradationToMinimal(String reason) {
        FSR3Logger.info("Performing degradation to minimal mode...");

        try {
            host.cleanupZeroCopyResources();
            host.disableZeroCopy();

            host.cleanupFrameBuffers();

            FSR3Logger.info("Degradation to minimal mode completed (no FSR)");
        } catch (Exception e) {
            FSR3Logger.error("Degradation to minimal mode failed: {}", e.getMessage());
            host.handleCriticalError(e, "performDegradationToMinimal");
            disableFSR("Degradation failed: " + e.getMessage());
        }
    }

    private void performDegradationToDisabled(String reason) {
        FSR3Logger.error("Performing degradation to disabled mode...");

        try {
            host.doFullCleanup();
            host.setHostInitialized(false);

            FSR3FallbackManager.disableFSR(reason, FSR3FallbackManager.ErrorType.FSR_DISPATCH_ERROR);

            FSR3Logger.error("FSR fully disabled");
        } catch (Exception e) {
            FSR3Logger.error("Degradation to disabled mode failed: {}", e.getMessage());
        }
    }
}