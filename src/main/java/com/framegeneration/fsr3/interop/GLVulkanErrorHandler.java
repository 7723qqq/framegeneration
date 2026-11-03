package com.framegeneration.fsr3.interop;

import java.util.concurrent.ConcurrentLinkedQueue;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicLong;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.fallback.FSR3FallbackManager;

/**
 * @brief Error handling subsystem extracted from FSR3GLVulkanInterop.
 * @details Manages error classification, recording, statistics, and
 *          severity-based recovery/fallback logic for the GL-Vulkan interop layer.
 */
public class GLVulkanErrorHandler {
    private static final Logger LOGGER = LoggerFactory.getLogger("GLVulkanErrorHandler");

    private static final int MAX_ERROR_HISTORY = FSR3Constants.MAX_ERROR_HISTORY;
    private static final int MAX_CONSECUTIVE_ERRORS = FSR3Constants.MAX_CONSECUTIVE_ERRORS;

    private final ConcurrentLinkedQueue<ErrorRecord> errorHistory = new ConcurrentLinkedQueue<>();
    private final AtomicInteger consecutiveErrorCount = new AtomicInteger(0);
    private final AtomicLong lastErrorTime = new AtomicLong(0);
    private final AtomicLong totalErrorCount = new AtomicLong(0);

    private final FatalCleanupCallback fatalCleanupCallback;

    /**
     * @brief Callback invoked when a fatal error occurs, so the owning interop
     *        can perform cleanup and disable its state.
     */
    @FunctionalInterface
    public interface FatalCleanupCallback {
        void onFatalError();
    }

    public enum ErrorSeverity {
        WARNING,
        RECOVERABLE,
        CRITICAL,
        FATAL
    }

    public static class ErrorRecord {
        public final long timestamp;
        public final String exceptionClass;
        public final String message;
        public final String stackTrace;
        public final ErrorSeverity severity;
        public final String context;
        public final String threadName;

        public ErrorRecord(Exception e, ErrorSeverity severity, String context) {
            this.timestamp = System.currentTimeMillis();
            this.exceptionClass = e.getClass().getName();
            this.message = e.getMessage() != null ? e.getMessage() : "";
            this.severity = severity;
            this.context = context != null ? context : "";
            this.threadName = Thread.currentThread().getName();

            StringBuilder sb = new StringBuilder();
            for (StackTraceElement element : e.getStackTrace()) {
                sb.append("    at ").append(element.toString()).append("\n");
                if (sb.length() > 2000) {
                    sb.append("    ... ()\n");
                    break;
                }
            }
            this.stackTrace = sb.toString();
        }
    }

    public static class ErrorStatistics {
        public final long totalErrors;
        public final int consecutiveErrors;
        public final long lastErrorTime;
        public final int historySize;
        public final long warningCount;
        public final long recoverableCount;
        public final long criticalCount;
        public final long fatalCount;

        private ErrorStatistics(long total, int consecutive, long lastTime, int history,
                                long warning, long recoverable, long critical, long fatal) {
            this.totalErrors = total;
            this.consecutiveErrors = consecutive;
            this.lastErrorTime = lastTime;
            this.historySize = history;
            this.warningCount = warning;
            this.recoverableCount = recoverable;
            this.criticalCount = critical;
            this.fatalCount = fatal;
        }
    }

    // -------------------------------------------------------------------------
    // Constructor
    // -------------------------------------------------------------------------

    public GLVulkanErrorHandler(FatalCleanupCallback fatalCleanupCallback) {
        this.fatalCleanupCallback = fatalCleanupCallback;
    }

    // -------------------------------------------------------------------------
    // Public API
    // -------------------------------------------------------------------------

    public void handleCriticalError(Exception e) {
        handleCriticalError(e, null);
    }

    public void handleCriticalError(Exception e, String context) {
        ErrorSeverity severity = classifyError(e);
        recordError(e, severity, context);

        LOGGER.error("========== GLVulkanErrorHandler Error Report ==========");
        LOGGER.error("Exception: {}", e.getClass().getName());
        LOGGER.error("Message: {}", e.getMessage());
        LOGGER.error("Severity: {}", severity.name());
        LOGGER.error("Error context: {}", context != null ? context : "");
        LOGGER.error("Thread: {}", Thread.currentThread().getName());
        LOGGER.error("Consecutive errors: {}", consecutiveErrorCount.get());
        LOGGER.error("Total errors: {}", totalErrorCount.get());

        if (e.getStackTrace().length > 0) {
            LOGGER.error("Stack trace (first 5 frames):");
            for (int i = 0; i < Math.min(5, e.getStackTrace().length); i++) {
                LOGGER.error("    at {}", e.getStackTrace()[i].toString());
            }
        }

        LOGGER.error("========================================================");

        if (severity == ErrorSeverity.FATAL) {
            handleFatalError(e, context);
        } else if (severity == ErrorSeverity.CRITICAL) {
            handleCriticalErrorInternal(e, context);
        } else if (severity == ErrorSeverity.RECOVERABLE) {
            handleRecoverableError(e, context);
        }
    }

    public void resetConsecutiveErrors() {
        int previous = consecutiveErrorCount.getAndSet(0);
        if (previous > 0) {
            LOGGER.info("Reset consecutive error count: {} -> 0", previous);
        }
    }

    public ErrorStatistics getErrorStatistics() {
        long warning = 0, recoverable = 0, critical = 0, fatal = 0;

        for (ErrorRecord record : errorHistory) {
            switch (record.severity) {
                case WARNING: warning++; break;
                case RECOVERABLE: recoverable++; break;
                case CRITICAL: critical++; break;
                case FATAL: fatal++; break;
            }
        }

        return new ErrorStatistics(
            totalErrorCount.get(),
            consecutiveErrorCount.get(),
            lastErrorTime.get(),
            errorHistory.size(),
            warning, recoverable, critical, fatal
        );
    }

    public String getErrorHistorySummary() {
        StringBuilder sb = new StringBuilder();
        sb.append("=== GLVulkanErrorHandler Error History ===\n");
        sb.append("Total: ").append(totalErrorCount.get()).append("\n");
        sb.append("Consecutive: ").append(consecutiveErrorCount.get()).append("\n");
        sb.append("History size: ").append(errorHistory.size()).append("\n\n");

        int count = 0;
        for (ErrorRecord record : errorHistory) {
            if (count++ >= 10) {
                sb.append("... (showing first 10 of many)\n");
                break;
            }
            sb.append(String.format("[%s] %s: %s\n",
                record.severity.name(),
                record.exceptionClass,
                record.message));
        }

        return sb.toString();
    }

    // -------------------------------------------------------------------------
    // Private internal methods
    // -------------------------------------------------------------------------

    private ErrorSeverity classifyError(Exception e) {
        String className = e.getClass().getName();
        String message = e.getMessage() != null ? e.getMessage().toLowerCase() : "";

        if (className.contains("UnsatisfiedLinkError") ||
            className.contains("NoClassDefFoundError")) {
            return ErrorSeverity.FATAL;
        }

        if (className.contains("OutOfMemoryError") ||
            message.contains("out of memory") ||
            message.contains("allocation failed")) {
            return ErrorSeverity.FATAL;
        }

        if (className.contains("Vulkan") ||
            message.contains("vulkan") ||
            message.contains("vkerror") ||
            message.contains("device lost")) {
            return ErrorSeverity.CRITICAL;
        }

        if (className.contains("OpenGL") ||
            className.contains("GL") ||
            message.contains("invalid operation") ||
            message.contains("invalid enum")) {
            return ErrorSeverity.CRITICAL;
        }

        if (className.contains("NullPointerException") ||
            className.contains("IllegalArgumentException")) {
            return ErrorSeverity.RECOVERABLE;
        }

        return ErrorSeverity.WARNING;
    }

    private void recordError(Exception e, ErrorSeverity severity, String context) {
        ErrorRecord record = new ErrorRecord(e, severity, context);
        errorHistory.offer(record);

        while (errorHistory.size() > MAX_ERROR_HISTORY) {
            errorHistory.poll();
        }

        consecutiveErrorCount.incrementAndGet();
        lastErrorTime.set(System.currentTimeMillis());
        totalErrorCount.incrementAndGet();
    }

    private void handleFatalError(Exception e, String context) {
        LOGGER.error("FATAL ERROR - Disabling FSR");
        LOGGER.error("FATAL: {}", e.getMessage());

        FSR3FallbackManager.disableFSR(
            String.format("Fatal: %s - %s (context: %s)",
                e.getClass().getSimpleName(),
                e.getMessage(),
                context != null ? context : ""),
            FSR3FallbackManager.ErrorType.NATIVE_LIBRARY_ERROR
        );

        fatalCleanupCallback.onFatalError();
    }

    private void handleCriticalErrorInternal(Exception e, String context) {
        LOGGER.error("CRITICAL error detected");

        if (consecutiveErrorCount.get() >= MAX_CONSECUTIVE_ERRORS) {
            LOGGER.error("Too many consecutive errors ({}), falling back", consecutiveErrorCount.get());
            FSR3FallbackManager.fallbackOneLevel(
                String.format("Critical: %s - %s",
                    e.getClass().getSimpleName(),
                    e.getMessage()),
                FSR3FallbackManager.ErrorType.FSR_DISPATCH_ERROR
            );
        } else {
            LOGGER.warn("Critical error, consecutive count: {}", consecutiveErrorCount.get());
        }
    }

    private void handleRecoverableError(Exception e, String context) {
        LOGGER.warn("Recoverable error: {}", e.getMessage());
        LOGGER.warn("Warning context: {}", context != null ? context : "");

        if (consecutiveErrorCount.get() >= MAX_CONSECUTIVE_ERRORS * 2) {
            LOGGER.warn("Too many consecutive recoverable errors, falling back");
            FSR3FallbackManager.fallbackOneLevel(
                String.format("Recoverable: %s", e.getMessage()),
                FSR3FallbackManager.ErrorType.FSR_DISPATCH_ERROR
            );
        }
    }
}
