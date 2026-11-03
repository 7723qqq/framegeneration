package com.framegeneration.fsr3.fallback;

import java.time.Instant;
import java.time.ZoneId;
import java.time.format.DateTimeFormatter;
import java.util.concurrent.ConcurrentLinkedQueue;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicLong;
import java.util.concurrent.atomic.AtomicReference;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Logger;

/**
 * @brief FSR3FallbackManager - Unified fallback manager for frame generation.
 * @details Merges the static FSR3 fallback level state machine (previously in
 *          {@code com.framegeneration.fsr3.FSR3FallbackManager}) with the
 *          instance-based smart performance monitoring (previously in
 *          {@code SmartFallbackManager}).
 *
 *          <p>Static methods manage the global fallback level state
 *          (FSR4 -> FSR3 -> FSR2 -> FSR1 -> NativeGL).</p>
 *          <p>Instance methods provide frame-time-based auto upgrade/downgrade
 *          of a separate performance level.</p>
 */
public class FSR3FallbackManager {

    // =========================================================================
    // Static fallback state machine (from original FSR3FallbackManager)
    // =========================================================================

    private static final String LOG_TAG = "FSR3Fallback";

    public enum FallbackLevel {
        FSR4("FSR4 (Best)", "Zero-copy + FSR4 AI", 4),
        FSR3("FSR3 (High)", "Zero-copy + FSR3", 3),
        FSR2("FSR2 (Balanced)", "OpenGL Blit + FSR2", 2),
        FSR1("FSR1 (Fallback)", "Fallback FSR1", 1),
        NATIVE_GL("Native OpenGL", "Fallback without FSR", 0);

        private final String name;
        private final String description;
        private final int fsrVersion;

        FallbackLevel(String name, String description, int fsrVersion) {
            this.name = name;
            this.description = description;
            this.fsrVersion = fsrVersion;
        }

        public String getName() {
            return name;
        }

        public String getDescription() {
            return description;
        }

        public int getFSRVersion() {
            return fsrVersion;
        }

        public boolean isHigherThan(FallbackLevel other) {
            return this.ordinal() < other.ordinal();
        }

        public boolean isLowerThan(FallbackLevel other) {
            return this.ordinal() > other.ordinal();
        }

        public FallbackLevel nextLowerLevel() {
            int next = this.ordinal() + 1;
            if (next < values().length) {
                return values()[next];
            }
            return this;
        }

        public static FallbackLevel fromFSRVersion(int version) {
            for (FallbackLevel level : values()) {
                if (level.fsrVersion == version) {
                    return level;
                }
            }
            return NATIVE_GL;
        }
    }

    public enum ErrorType {
        VULKAN_SUCCESS,
        VULKAN_OUT_OF_DATE,
        VULKAN_DEVICE_LOST,
        VULKAN_OUT_OF_MEMORY,
        VULKAN_SURFACE_LOST,
        VULKAN_UNKNOWN_ERROR,
        FSR_CONTEXT_ERROR,
        FSR_DISPATCH_ERROR,
        NATIVE_LIBRARY_ERROR,
        OPENGL_EXTENSION_ERROR,
        MEMORY_ERROR,
        UNKNOWN_ERROR
    }

    private static final AtomicReference<FallbackLevel> currentLevel =
        new AtomicReference<>(FallbackLevel.FSR3);

    private static final AtomicReference<String> fallbackReason =
        new AtomicReference<>("");

    private static final AtomicLong fallbackTime =
        new AtomicLong(System.currentTimeMillis());

    private static final AtomicLong fallbackCount =
        new AtomicLong(0);

    private static final AtomicInteger consecutiveErrorCount =
        new AtomicInteger(0);

    private static final AtomicInteger recoveryAttempts =
        new AtomicInteger(0);

    private static final ConcurrentLinkedQueue<FallbackEvent> fallbackHistory =
        new ConcurrentLinkedQueue<>();

    private static final StringBuilder fallbackHistoryText = new StringBuilder(65536);

    private static final int MAX_CONSECUTIVE_ERRORS = 3;
    private static final int MAX_RECOVERY_ATTEMPTS = 3;
    private static final int MAX_HISTORY_SIZE = 20;

    private static final DateTimeFormatter TIME_FORMAT =
        DateTimeFormatter.ofPattern("HH:mm:ss.SSS").withZone(ZoneId.systemDefault());

    public static class FallbackEvent {
        public final long timestamp;
        public final FallbackLevel fromLevel;
        public final FallbackLevel toLevel;
        public final String reason;
        public final ErrorType errorType;
        public final boolean isRecovery;

        public FallbackEvent(FallbackLevel from, FallbackLevel to, String reason,
                             ErrorType errorType, boolean isRecovery) {
            this.timestamp = System.currentTimeMillis();
            this.fromLevel = from;
            this.toLevel = to;
            this.reason = reason;
            this.errorType = errorType;
            this.isRecovery = isRecovery;
        }
    }

    static {
        fallbackHistoryText.append("=== FSR3  ===\n");
        fallbackHistoryText.append("[] ：FSR3 | ：\n");
    }

    public static boolean fallback(FallbackLevel target, String reason) {
        return fallback(target, reason, ErrorType.UNKNOWN_ERROR);
    }

    public static boolean fallback(FallbackLevel target, String reason, ErrorType errorType) {
        if (target == null) {
            FSR3Logger.error("[{}] ： null", LOG_TAG);
            return false;
        }

        // Check if automatic fallback is disabled in config
        if (!FSR3Config.isAutoFallbackEnabled()) {
            FSR3Logger.info("[{}] Auto-fallback disabled, staying at {}", LOG_TAG, currentLevel.get().getName());
            return false;
        }

        if (reason == null || reason.trim().isEmpty()) {
            reason = "";
        }

        FallbackLevel current = currentLevel.get();

        if (current == target) {
            FSR3Logger.debug("[{}]  {} ，", LOG_TAG, target.getName());
            return true;
        }

        if (target.isHigherThan(current)) {
            FSR3Logger.warn("[{}] ： {}， {}",
                LOG_TAG, current.getName(), target.getName());
            FSR3Logger.warn("[{}] ", LOG_TAG);
            return false;
        }

        boolean success = currentLevel.compareAndSet(current, target);

        if (success) {
            fallbackReason.set(reason);
            fallbackTime.set(System.currentTimeMillis());
            fallbackCount.incrementAndGet();
            consecutiveErrorCount.incrementAndGet();

            FallbackEvent event = new FallbackEvent(current, target, reason, errorType, false);
            fallbackHistory.offer(event);

            while (fallbackHistory.size() > MAX_HISTORY_SIZE) {
                fallbackHistory.poll();
            }

            String logEntry = String.format("[%s] %s -> %s | :%s | :%s\n",
                TIME_FORMAT.format(Instant.now()),
                current.getName(),
                target.getName(),
                reason,
                errorType.name());

            synchronized (fallbackHistoryText) {
                fallbackHistoryText.append(logEntry);
            }

            FSR3Logger.info("[{}] ==========  ==========", LOG_TAG);
            FSR3Logger.info("[{}]  {}  {}", LOG_TAG, current.getName(), target.getName());
            FSR3Logger.info("[{}] ：{}", LOG_TAG, reason);
            FSR3Logger.info("[{}] ：{}", LOG_TAG, errorType.name());
            FSR3Logger.info("[{}] ：{}", LOG_TAG, target.getDescription());
            FSR3Logger.info("[{}] ：{}", LOG_TAG, fallbackCount.get());
            FSR3Logger.info("[{}] ：{}", LOG_TAG, consecutiveErrorCount.get());
            FSR3Logger.info("[{}] ==============================", LOG_TAG);

            if (consecutiveErrorCount.get() >= MAX_CONSECUTIVE_ERRORS) {
                FSR3Logger.warn("[{}] ，", LOG_TAG);
            }

            return true;
        } else {
            FSR3Logger.warn("[{}] ：", LOG_TAG);
            return false;
        }
    }

    public static boolean fallbackOneLevel(String reason) {
        return fallbackOneLevel(reason, ErrorType.UNKNOWN_ERROR);
    }

    public static boolean fallbackOneLevel(String reason, ErrorType errorType) {
        FallbackLevel current = currentLevel.get();
        FallbackLevel next = current.nextLowerLevel();

        if (next == current) {
            FSR3Logger.warn("[{}] ，", LOG_TAG);
            return false;
        }

        return fallback(next, reason, errorType);
    }

    public static boolean fallbackToFSR2(String reason) {
        return fallback(FallbackLevel.FSR2, reason, ErrorType.UNKNOWN_ERROR);
    }

    public static boolean fallbackToFSR2(String reason, ErrorType errorType) {
        return fallback(FallbackLevel.FSR2, reason, errorType);
    }

    public static boolean fallbackToFSR1(String reason) {
        return fallback(FallbackLevel.FSR1, reason, ErrorType.UNKNOWN_ERROR);
    }

    public static boolean fallbackToFSR1(String reason, ErrorType errorType) {
        return fallback(FallbackLevel.FSR1, reason, errorType);
    }

    public static boolean disableFSR(String reason) {
        return fallback(FallbackLevel.NATIVE_GL, reason, ErrorType.UNKNOWN_ERROR);
    }

    public static boolean disableFSR(String reason, ErrorType errorType) {
        return fallback(FallbackLevel.NATIVE_GL, reason, errorType);
    }

    public static FallbackLevel getCurrentLevel() {
        return currentLevel.get();
    }

    public static String getFallbackReason() {
        return fallbackReason.get();
    }

    public static long getFallbackTime() {
        return fallbackTime.get();
    }

    public static long getFallbackCount() {
        return fallbackCount.get();
    }

    public static boolean isFullMode() {
        FallbackLevel level = currentLevel.get();
        return level == FallbackLevel.FSR4 || level == FallbackLevel.FSR3;
    }

    public static boolean supportsZeroCopy() {
        FallbackLevel level = currentLevel.get();
        return level == FallbackLevel.FSR4 || level == FallbackLevel.FSR3;
    }

    public static boolean supportsFSR4() {
        return currentLevel.get() == FallbackLevel.FSR4;
    }

    public static boolean supportsFSR3() {
        FallbackLevel level = currentLevel.get();
        return level == FallbackLevel.FSR4 || level == FallbackLevel.FSR3;
    }

    public static boolean supportsFSR2() {
        FallbackLevel level = currentLevel.get();
        return level.ordinal() <= FallbackLevel.FSR2.ordinal();
    }

    public static boolean supportsFSR1() {
        FallbackLevel level = currentLevel.get();
        return level.ordinal() <= FallbackLevel.FSR1.ordinal();
    }

    public static boolean isFSREnabled() {
        return currentLevel.get() != FallbackLevel.NATIVE_GL;
    }

    public static boolean supportsFrameGeneration() {
        FallbackLevel level = currentLevel.get();
        return level == FallbackLevel.FSR4 || level == FallbackLevel.FSR3;
    }

    public static boolean supportsTemporalProcessing() {
        FallbackLevel level = currentLevel.get();
        return level.ordinal() <= FallbackLevel.FSR2.ordinal();
    }

    public static int getCurrentFSRVersion() {
        return currentLevel.get().getFSRVersion();
    }

    public static String getFallbackHistory() {
        synchronized (fallbackHistoryText) {
            return fallbackHistoryText.toString();
        }
    }

    public static FallbackEvent getLastFallbackEvent() {
        FallbackEvent last = null;
        for (FallbackEvent event : fallbackHistory) {
            last = event;
        }
        return last;
    }

    public static String getStatusSummary() {
        FallbackLevel level = currentLevel.get();

        StringBuilder summary = new StringBuilder();
        summary.append("=== FSR3  ===\n");
        summary.append("：").append(level.getName()).append("\n");
        summary.append("：").append(level.getDescription()).append("\n");
        summary.append("FSR ：").append(level.getFSRVersion()).append("\n");
        summary.append("：").append(fallbackReason.get()).append("\n");
        summary.append("：").append(new java.util.Date(fallbackTime.get())).append("\n");
        summary.append("：").append(fallbackCount.get()).append(" \n");
        summary.append("：").append(consecutiveErrorCount.get()).append(" \n");
        summary.append("：").append(recoveryAttempts.get()).append(" \n");
        summary.append("\n：\n");
        summary.append("  ：").append(supportsZeroCopy() ? "✅" : "❌").append("\n");
        summary.append("  FSR4：").append(supportsFSR4() ? "✅" : "❌").append("\n");
        summary.append("  FSR3 ：").append(supportsFSR3() ? "✅" : "❌").append("\n");
        summary.append("  FSR2 ：").append(supportsFSR2() ? "✅" : "❌").append("\n");
        summary.append("  FSR1 ：").append(supportsFSR1() ? "✅" : "❌").append("\n");
        summary.append("  ：").append(supportsFrameGeneration() ? "✅" : "❌").append("\n");
        summary.append("  ：").append(supportsTemporalProcessing() ? "✅" : "❌").append("\n");
        summary.append("====================\n");

        return summary.toString();
    }

    /**
     * Resets the static fallback state machine to defaults (FSR3 level).
     */
    public static void reset() {
        FSR3Logger.warn("[{}]  FSR3 ", LOG_TAG);
        FSR3Logger.warn("[{}] ，", LOG_TAG);

        currentLevel.set(FallbackLevel.FSR3);
        fallbackReason.set("");
        fallbackTime.set(System.currentTimeMillis());
        consecutiveErrorCount.set(0);
        recoveryAttempts.set(0);

        synchronized (fallbackHistoryText) {
            fallbackHistoryText.append("[] ：FSR3 | ：\n");
        }
    }

    public static boolean attemptRecovery() {
        if (recoveryAttempts.get() >= MAX_RECOVERY_ATTEMPTS) {
            FSR3Logger.warn("[{}] ", LOG_TAG);
            return false;
        }

        FallbackLevel current = currentLevel.get();
        if (current.ordinal() == 0) {
            FSR3Logger.debug("[{}] ，", LOG_TAG);
            return true;
        }

        recoveryAttempts.incrementAndGet();

        int targetOrdinal = current.ordinal() - 1;
        FallbackLevel target = FallbackLevel.values()[targetOrdinal];

        FSR3Logger.info("[{}] ：{} → {}", LOG_TAG, current.getName(), target.getName());

        if (currentLevel.compareAndSet(current, target)) {
            consecutiveErrorCount.set(0);
            fallbackReason.set("");
            fallbackTime.set(System.currentTimeMillis());

            FallbackEvent event = new FallbackEvent(current, target, "",
                ErrorType.VULKAN_SUCCESS, true);
            fallbackHistory.offer(event);

            FSR3Logger.info("[{}] ✅ ：{}", LOG_TAG, target.getName());
            return true;
        }

        FSR3Logger.warn("[{}] ：", LOG_TAG);
        return false;
    }

    public static void resetConsecutiveErrors() {
        int previous = consecutiveErrorCount.getAndSet(0);
        if (previous > 0) {
            FSR3Logger.info("[{}] ：{} → 0", LOG_TAG, previous);
        }
    }

    public static void resetRecoveryAttempts() {
        int previous = recoveryAttempts.getAndSet(0);
        if (previous > 0) {
            FSR3Logger.info("[{}] ：{} → 0", LOG_TAG, previous);
        }
    }

    public static FallbackLevel suggestFallbackLevel(Throwable error) {
        return suggestFallbackLevel(error, ErrorType.UNKNOWN_ERROR);
    }

    public static FallbackLevel suggestFallbackLevel(Throwable error, ErrorType errorType) {
        if (error == null && errorType == ErrorType.UNKNOWN_ERROR) {
            return FallbackLevel.FSR2;
        }

        String errorClass = error != null ? error.getClass().getName() : "";
        String errorMessage = error != null && error.getMessage() != null ?
            error.getMessage().toLowerCase() : "";

        if (errorType == ErrorType.VULKAN_DEVICE_LOST) {
            FSR3Logger.error("[{}]  Vulkan ， FSR1", LOG_TAG);
            return FallbackLevel.FSR1;
        }

        if (errorType == ErrorType.VULKAN_OUT_OF_MEMORY) {
            FSR3Logger.error("[{}] ， FSR1", LOG_TAG);
            return FallbackLevel.FSR1;
        }

        if (errorType == ErrorType.NATIVE_LIBRARY_ERROR) {
            FSR3Logger.error("[{}] ， FSR", LOG_TAG);
            return FallbackLevel.NATIVE_GL;
        }

        if (errorType == ErrorType.OPENGL_EXTENSION_ERROR) {
            FSR3Logger.error("[{}]  OpenGL ， FSR1", LOG_TAG);
            return FallbackLevel.FSR1;
        }

        if (errorType == ErrorType.FSR_CONTEXT_ERROR || errorType == ErrorType.FSR_DISPATCH_ERROR) {
            FSR3Logger.error("[{}]  FSR ，", LOG_TAG);
            return currentLevel.get().nextLowerLevel();
        }

        if (errorClass.contains("UnsatisfiedLinkError") ||
            errorMessage.contains("native") ||
            errorMessage.contains("dll")) {
            return FallbackLevel.NATIVE_GL;
        }

        if (errorClass.contains("Vulkan") ||
            errorMessage.contains("vulkan") ||
            errorMessage.contains("vk")) {
            return FallbackLevel.FSR2;
        }

        if (errorMessage.contains("memory") ||
            errorMessage.contains("allocation") ||
            errorMessage.contains("oom")) {
            return FallbackLevel.FSR1;
        }

        if (errorMessage.contains("extension") ||
            errorMessage.contains("gl_ext")) {
            return FallbackLevel.FSR1;
        }

        return FallbackLevel.FSR2;
    }

    public static FallbackLevel suggestFallbackLevelForVulkanResult(int vkResult) {
        if (vkResult == VK_SUCCESS) {
            return null;
        } else if (vkResult == VK_ERROR_OUT_OF_DATE_KHR || vkResult == VK_SUBOPTIMAL_KHR) {
            FSR3Logger.warn("[{}] SwapChain ，", LOG_TAG);
            return null;
        } else if (vkResult == VK_ERROR_DEVICE_LOST) {
            FSR3Logger.error("[{}] Vulkan ， FSR1", LOG_TAG);
            return FallbackLevel.FSR1;
        } else if (vkResult == VK_ERROR_OUT_OF_HOST_MEMORY || vkResult == VK_ERROR_OUT_OF_DEVICE_MEMORY || vkResult == VK_ERROR_OUT_OF_POOL_MEMORY) {
            FSR3Logger.error("[{}] ， FSR1", LOG_TAG);
            return FallbackLevel.FSR1;
        } else if (vkResult == VK_ERROR_SURFACE_LOST_KHR) {
            FSR3Logger.error("[{}] Surface ， FSR2", LOG_TAG);
            return FallbackLevel.FSR2;
        } else if (vkResult == VK_ERROR_NATIVE_WINDOW_IN_USE_KHR) {
            FSR3Logger.warn("[{}] ，", LOG_TAG);
            return null;
        } else {
            FSR3Logger.warn("[{}]  Vulkan : {}, ", LOG_TAG, vkResult);
            return currentLevel.get().nextLowerLevel();
        }
    }

    // Use authoritative Vulkan constants from FSR3Constants
    private static final int VK_SUCCESS = FSR3Constants.VK_SUCCESS;
    private static final int VK_ERROR_OUT_OF_HOST_MEMORY = FSR3Constants.VK_ERROR_OUT_OF_HOST_MEMORY;
    private static final int VK_ERROR_OUT_OF_DEVICE_MEMORY = FSR3Constants.VK_ERROR_OUT_OF_DEVICE_MEMORY;
    private static final int VK_ERROR_DEVICE_LOST = FSR3Constants.VK_ERROR_DEVICE_LOST;
    private static final int VK_ERROR_OUT_OF_POOL_MEMORY = FSR3Constants.VK_ERROR_OUT_OF_POOL_MEMORY;
    private static final int VK_ERROR_SURFACE_LOST_KHR = FSR3Constants.VK_ERROR_SURFACE_LOST_KHR;
    private static final int VK_ERROR_NATIVE_WINDOW_IN_USE_KHR = FSR3Constants.VK_ERROR_NATIVE_WINDOW_IN_USE_KHR;
    private static final int VK_SUBOPTIMAL_KHR = FSR3Constants.VK_SUBOPTIMAL_KHR;
    private static final int VK_ERROR_OUT_OF_DATE_KHR = FSR3Constants.VK_ERROR_OUT_OF_DATE_KHR;

    public static boolean smartFallback(Throwable error, String context) {
        return smartFallback(error, context, ErrorType.UNKNOWN_ERROR);
    }

    public static boolean smartFallback(Throwable error, String context, ErrorType errorType) {
        FallbackLevel suggested = suggestFallbackLevel(error, errorType);
        FallbackLevel current = currentLevel.get();

        if (suggested == null) {
            FSR3Logger.debug("[{}] ", LOG_TAG);
            return false;
        }

        if (suggested.ordinal() <= current.ordinal()) {
            FSR3Logger.debug("[{}] ，", LOG_TAG);
            return false;
        }

        String reason = String.format("%s - %s: %s",
            context,
            error != null ? error.getClass().getSimpleName() : errorType.name(),
            error != null ? error.getMessage() : "");

        return fallback(suggested, reason, errorType);
    }

    public static boolean handleVulkanError(int vkResult, String context) {
        FallbackLevel suggested = suggestFallbackLevelForVulkanResult(vkResult);

        if (suggested == null) {
            if (vkResult == VK_ERROR_OUT_OF_DATE_KHR || vkResult == VK_SUBOPTIMAL_KHR) {
                return true;
            }
            return false;
        }

        ErrorType errorType;
        if (vkResult == VK_ERROR_DEVICE_LOST) {
            errorType = ErrorType.VULKAN_DEVICE_LOST;
        } else if (vkResult == VK_ERROR_OUT_OF_HOST_MEMORY || vkResult == VK_ERROR_OUT_OF_DEVICE_MEMORY || vkResult == VK_ERROR_OUT_OF_POOL_MEMORY) {
            errorType = ErrorType.VULKAN_OUT_OF_MEMORY;
        } else if (vkResult == VK_ERROR_SURFACE_LOST_KHR) {
            errorType = ErrorType.VULKAN_SURFACE_LOST;
        } else {
            errorType = ErrorType.VULKAN_UNKNOWN_ERROR;
        }

        String reason = String.format("Vulkan  %d (%s) - %s",
            vkResult, errorType.name(), context);

        fallback(suggested, reason, errorType);

        return vkResult == VK_ERROR_OUT_OF_DATE_KHR || vkResult == VK_SUBOPTIMAL_KHR;
    }

    public static int getConsecutiveErrorCount() {
        return consecutiveErrorCount.get();
    }

    public static int getRecoveryAttemptCount() {
        return recoveryAttempts.get();
    }

    public static boolean shouldAttemptRecovery() {
        return consecutiveErrorCount.get() == 0 &&
               recoveryAttempts.get() < MAX_RECOVERY_ATTEMPTS &&
               currentLevel.get().ordinal() > 0;
    }

    // =========================================================================
    // P2-03 Fix: Instance-based smart performance monitoring removed (was dead code).
    // Use {@link SmartFallbackManager} for frame-time-based auto upgrade/downgrade.
    // FSR3FallbackManager now exclusively owns the global fallback level state machine.
    // =========================================================================
}
