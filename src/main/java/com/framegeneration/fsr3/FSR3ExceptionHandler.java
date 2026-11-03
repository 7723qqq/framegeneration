package com.framegeneration.fsr3;

import java.io.PrintWriter;
import java.io.StringWriter;
import java.time.Instant;
import java.time.ZoneId;
import java.time.format.DateTimeFormatter;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicLong;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.fallback.FSR3FallbackManager;

/**
 * @brief FSR3ExceptionHandler - handler for framegeneration
 * @details Provides functionality for the FSR3ExceptionHandler module.
 */
public class FSR3ExceptionHandler implements Thread.UncaughtExceptionHandler {

    private static final String LOG_TAG = "FSR3Exception";

    private static final FSR3ExceptionHandler INSTANCE = new FSR3ExceptionHandler();

    private static volatile Thread.UncaughtExceptionHandler previousHandler = null;

    private static volatile boolean registered = false;

    private static final int MAX_ERROR_HISTORY_LENGTH = 32768;

    private static final StringBuilder errorHistory = new StringBuilder(MAX_ERROR_HISTORY_LENGTH * 2);

    private static final DateTimeFormatter DATE_FORMAT =
        DateTimeFormatter.ofPattern("yyyy-MM-dd HH:mm:ss.SSS").withZone(ZoneId.systemDefault());

    private static final Map<String, AtomicInteger> errorTypeCounts = new ConcurrentHashMap<>();

    private static final AtomicLong lastErrorTime = new AtomicLong(0);

    private static final AtomicInteger totalErrorCount = new AtomicInteger(0);

    private static final int ERROR_RATE_LIMIT_MS = 1000;

    // P1-03 Fix: Removed unused MAX_ERRORS_PER_MINUTE constant (was never enforced)

    static {
        errorHistory.append("=== FSR3 Exception Handler ===\n");
    }

    private FSR3ExceptionHandler() {
    }

    public static void register() {
        if (registered) {
            FSR3Logger.warn("[{}] Already registered", LOG_TAG);
            return;
        }

        try {
            previousHandler = Thread.getDefaultUncaughtExceptionHandler();
            Thread.setDefaultUncaughtExceptionHandler(INSTANCE);
            registered = true;

            FSR3Logger.info("[{}] [OK] Registered", LOG_TAG);
            FSR3Logger.debug("[{}] Previous handler: {}", LOG_TAG,
                previousHandler != null ? previousHandler.getClass().getName() : "null");

        } catch (Exception e) {
            FSR3Logger.error("[{}] [ERROR] Registration failed: {}", LOG_TAG, e.getMessage());
            registered = false;
        }
    }

    public static void unregister() {
        if (!registered) {
            FSR3Logger.warn("[{}] Not registered", LOG_TAG);
            return;
        }

        try {
            Thread.setDefaultUncaughtExceptionHandler(previousHandler);
            registered = false;

            FSR3Logger.info("[{}] [OK] Unregistered", LOG_TAG);

        } catch (Exception e) {
            FSR3Logger.error("[{}] [ERROR] Unregistration failed: {}", LOG_TAG, e.getMessage());
        }
    }

    @Override
    public void uncaughtException(Thread t, Throwable e) {
        long now = System.currentTimeMillis();
        long lastError = lastErrorTime.get();

        if (now - lastError < ERROR_RATE_LIMIT_MS) {
            FSR3Logger.warn("[{}] Rate limited", LOG_TAG);
            return;
        }

        lastErrorTime.set(now);
        totalErrorCount.incrementAndGet();

        String errorType = e.getClass().getSimpleName();
        errorTypeCounts.computeIfAbsent(errorType, k -> new AtomicInteger(0)).incrementAndGet();

        FSR3Logger.error("[{}] ========== EXCEPTION ==========", LOG_TAG);
        FSR3Logger.error("[{}] Thread: {} (ID: {})", LOG_TAG, t.getName(), t.getId());
        FSR3Logger.error("[{}] Class: {}", LOG_TAG, e.getClass().getName());
        FSR3Logger.error("[{}] Message: {}", LOG_TAG, e.getMessage());

        logErrorContext(t, e);

        recordError(t, e);

        FSR3FallbackManager.ErrorType classifiedType = classifyError(e);
        FSR3Logger.error("[{}] Type: {}", LOG_TAG, classifiedType.name());

        FSR3FallbackManager.smartFallback(e, "", classifiedType);

        if (previousHandler != null && previousHandler != this) {
            FSR3Logger.debug("[{}] Delegating to previous handler", LOG_TAG);
            previousHandler.uncaughtException(t, e);
        }

        FSR3Logger.error("[{}] ==============================", LOG_TAG);
    }

    private FSR3FallbackManager.ErrorType classifyError(Throwable e) {
        if (e == null) {
            return FSR3FallbackManager.ErrorType.UNKNOWN_ERROR;
        }

        String className = e.getClass().getName();
        String message = e.getMessage() != null ? e.getMessage().toLowerCase() : "";

        if (className.contains("UnsatisfiedLinkError")) {
            return FSR3FallbackManager.ErrorType.NATIVE_LIBRARY_ERROR;
        }

        // NOTE: specific Vk result tokens are matched before the generic Vulkan
        // gate — messages like "surface_lost KHR error" carry no "vulkan" prefix.
        if (message.contains("device_lost")) {
            return FSR3FallbackManager.ErrorType.VULKAN_DEVICE_LOST;
        }
        if (message.contains("out_of_memory")) {
            return FSR3FallbackManager.ErrorType.VULKAN_OUT_OF_MEMORY;
        }
        if (message.contains("surface_lost")) {
            return FSR3FallbackManager.ErrorType.VULKAN_SURFACE_LOST;
        }
        if (message.contains("out_of_date")) {
            return FSR3FallbackManager.ErrorType.VULKAN_OUT_OF_DATE;
        }

        if (className.contains("Vulkan") || message.contains("vulkan") || message.contains("vk_error")) {
            return FSR3FallbackManager.ErrorType.VULKAN_UNKNOWN_ERROR;
        }

        if (message.contains("fsr") || message.contains("ffx")) {
            if (message.contains("context")) {
                return FSR3FallbackManager.ErrorType.FSR_CONTEXT_ERROR;
            }
            if (message.contains("dispatch")) {
                return FSR3FallbackManager.ErrorType.FSR_DISPATCH_ERROR;
            }
        }

        if (message.contains("memory") || message.contains("oom") || message.contains("allocation")) {
            return FSR3FallbackManager.ErrorType.MEMORY_ERROR;
        }

        if (message.contains("extension") || message.contains("gl_ext")) {
            return FSR3FallbackManager.ErrorType.OPENGL_EXTENSION_ERROR;
        }

        return FSR3FallbackManager.ErrorType.UNKNOWN_ERROR;
    }

    private void logErrorContext(Thread t, Throwable e) {
        FSR3Logger.error("[{}] --- CONTEXT ---", LOG_TAG);

        FSR3Logger.error("[{}] State: {}", LOG_TAG, t.getState());
        FSR3Logger.error("[{}] Priority: {}", LOG_TAG, t.getPriority());
        FSR3Logger.error("[{}] Daemon: {}", LOG_TAG, t.isDaemon());

        FSR3Logger.error("[{}] FSR3 State:", LOG_TAG);
        FSR3Logger.error("[{}]   Native: {}", LOG_TAG, FSR3Native.isNativeLibraryLoaded());
        FSR3Logger.error("[{}]   Level: {}", LOG_TAG, FSR3FallbackManager.getCurrentLevel().getName());
        FSR3Logger.error("[{}]   Reason: {}", LOG_TAG, FSR3FallbackManager.getFallbackReason());

        FSR3Logger.error("[{}] JVM Info:", LOG_TAG);
        FSR3Logger.error("[{}]   Java Ver: {}", LOG_TAG, System.getProperty("java.version"));
        FSR3Logger.error("[{}]   Java Vendor: {}", LOG_TAG, System.getProperty("java.vendor"));
        FSR3Logger.error("[{}]   JVM Name: {}", LOG_TAG, System.getProperty("java.vm.name"));
        FSR3Logger.error("[{}]   JVM Ver: {}", LOG_TAG, System.getProperty("java.vm.version"));

        FSR3Logger.error("[{}] System:", LOG_TAG);
        FSR3Logger.error("[{}]   OS: {} {}", LOG_TAG,
            System.getProperty("os.name"), System.getProperty("os.version"));
        FSR3Logger.error("[{}]   Arch: {}", LOG_TAG, System.getProperty("os.arch"));
        FSR3Logger.error("[{}]   CPUs: {}", LOG_TAG, Runtime.getRuntime().availableProcessors());
        FSR3Logger.error("[{}]   MaxMem: {} MB", LOG_TAG,
            Runtime.getRuntime().maxMemory() / 1024 / 1024);
        FSR3Logger.error("[{}]   UsedMem: {} MB", LOG_TAG,
            (Runtime.getRuntime().totalMemory() - Runtime.getRuntime().freeMemory()) / 1024 / 1024);

        FSR3Logger.error("[{}] --- STACKTRACE ---", LOG_TAG);
        StringWriter sw = new StringWriter();
        PrintWriter pw = new PrintWriter(sw);
        e.printStackTrace(pw);
        FSR3Logger.error("[{}] {}", LOG_TAG, sw.toString());
    }

    private void recordError(Thread t, Throwable e) {
        synchronized (errorHistory) {
            String timestamp = DATE_FORMAT.format(Instant.now());
            errorHistory.append(String.format("\n[%s] Thread:%s | Class:%s | Message:%s\n",
                timestamp,
                t.getName(),
                e.getClass().getSimpleName(),
                e.getMessage()));

            StringWriter sw = new StringWriter();
            PrintWriter pw = new PrintWriter(sw);
            e.printStackTrace(pw);
            errorHistory.append("  StackTrace:\n");
            for (String line : sw.toString().split("\n")) {
                errorHistory.append("    ").append(line).append("\n");
            }

            if (errorHistory.length() > MAX_ERROR_HISTORY_LENGTH) {
                int cutoffPos = errorHistory.length() - MAX_ERROR_HISTORY_LENGTH;
                int newlinePos = errorHistory.indexOf("\n", cutoffPos);
                if (newlinePos > 0 && newlinePos < errorHistory.length()) {
                    errorHistory.delete(0, newlinePos + 1);
                } else {
                    errorHistory.delete(0, cutoffPos);
                }
                errorHistory.insert(0, "... [truncated " + (errorHistory.length() > 0 ? "older entries]" : "]"));
            }
        }
    }

    public static String getErrorHistory() {
        synchronized (errorHistory) {
            return errorHistory.toString();
        }
    }

    public static void clearErrorHistory() {
        synchronized (errorHistory) {
            errorHistory.setLength(0);
            errorHistory.append("=== FSR3 Exception Handler ===\n");
        }
        FSR3Logger.info("[{}] Cleared", LOG_TAG);
    }

    public static boolean isRegistered() {
        return registered;
    }

    public static void handleException(String context, Throwable e) {
        handleException(context, e, FSR3FallbackManager.ErrorType.UNKNOWN_ERROR);
    }

    public static void handleException(String context, Throwable e, FSR3FallbackManager.ErrorType errorType) {
        long now = System.currentTimeMillis();
        long lastError = lastErrorTime.get();

        if (now - lastError < ERROR_RATE_LIMIT_MS) {
            FSR3Logger.debug("[{}] Rate limited", LOG_TAG);
            FSR3FallbackManager.smartFallback(e, context, errorType);
            return;
        }

        lastErrorTime.set(now);
        totalErrorCount.incrementAndGet();

        if (e != null) {
            String errorTypeStr = e.getClass().getSimpleName();
            errorTypeCounts.computeIfAbsent(errorTypeStr, k -> new AtomicInteger(0)).incrementAndGet();
        }

        FSR3Logger.error("[{}] ========== EXCEPTION ==========", LOG_TAG);
        FSR3Logger.error("[{}] Context: {}", LOG_TAG, context);
        FSR3Logger.error("[{}] Exception Class: {}", LOG_TAG, e != null ? e.getClass().getName() : "null");
        FSR3Logger.error("[{}] Message: {}", LOG_TAG, e != null ? e.getMessage() : "null");
        FSR3Logger.error("[{}] Error Type: {}", LOG_TAG, errorType.name());

        if (e != null) {
            StringWriter sw = new StringWriter();
            PrintWriter pw = new PrintWriter(sw);
            e.printStackTrace(pw);
            FSR3Logger.error("[{}] Stack Trace:\n{}", LOG_TAG, sw.toString());
        }

        FSR3FallbackManager.smartFallback(e, context, errorType);

        FSR3Logger.error("[{}] ==============================", LOG_TAG);
    }

    public static void handleVulkanError(String context, int vkResult) {
        FSR3Logger.error("[{}] ========== Vulkan Error ==========", LOG_TAG);
        FSR3Logger.error("[{}] Context: {}", LOG_TAG, context);
        FSR3Logger.error("[{}] Vulkan Result: {}", LOG_TAG, vkResult);
        FSR3Logger.error("[{}] Description: {}", LOG_TAG, vkResultToString(vkResult));

        FSR3FallbackManager.handleVulkanError(vkResult, context);

        FSR3Logger.error("[{}] ==============================", LOG_TAG);
    }

    // P2-02 Fix: Converted from if-else chain to switch expression for readability
    public static String vkResultToString(int result) {
        switch (result) {
            case FSR3Constants.VK_SUCCESS:                    return "VK_SUCCESS";
            case FSR3Constants.VK_NOT_READY:                  return "VK_NOT_READY";
            case FSR3Constants.VK_TIMEOUT:                    return "VK_TIMEOUT";
            case FSR3Constants.VK_EVENT_SET:                  return "VK_EVENT_SET";
            case FSR3Constants.VK_EVENT_RESET:                return "VK_EVENT_RESET";
            case FSR3Constants.VK_INCOMPLETE:                 return "VK_INCOMPLETE";
            case FSR3Constants.VK_ERROR_OUT_OF_HOST_MEMORY:   return "VK_ERROR_OUT_OF_HOST_MEMORY";
            case FSR3Constants.VK_ERROR_OUT_OF_DEVICE_MEMORY: return "VK_ERROR_OUT_OF_DEVICE_MEMORY";
            case FSR3Constants.VK_ERROR_INITIALIZATION_FAILED: return "VK_ERROR_INITIALIZATION_FAILED";
            case FSR3Constants.VK_ERROR_DEVICE_LOST:          return "VK_ERROR_DEVICE_LOST";
            case FSR3Constants.VK_ERROR_MEMORY_MAP_FAILED:    return "VK_ERROR_MEMORY_MAP_FAILED";
            case FSR3Constants.VK_ERROR_LAYER_NOT_PRESENT:    return "VK_ERROR_LAYER_NOT_PRESENT";
            case FSR3Constants.VK_ERROR_EXTENSION_NOT_PRESENT: return "VK_ERROR_EXTENSION_NOT_PRESENT";
            case FSR3Constants.VK_ERROR_FEATURE_NOT_PRESENT:  return "VK_ERROR_FEATURE_NOT_PRESENT";
            case FSR3Constants.VK_ERROR_INCOMPATIBLE_DRIVER:  return "VK_ERROR_INCOMPATIBLE_DRIVER";
            case FSR3Constants.VK_ERROR_TOO_MANY_OBJECTS:     return "VK_ERROR_TOO_MANY_OBJECTS";
            case FSR3Constants.VK_ERROR_FORMAT_NOT_SUPPORTED: return "VK_ERROR_FORMAT_NOT_SUPPORTED";
            case FSR3Constants.VK_ERROR_FRAGMENTED_POOL: return "VK_ERROR_FRAGMENTATION";
            case FSR3Constants.VK_ERROR_UNKNOWN:              return "VK_ERROR_UNKNOWN";
            case FSR3Constants.VK_ERROR_OUT_OF_POOL_MEMORY:   return "VK_ERROR_OUT_OF_POOL_MEMORY";
            case FSR3Constants.VK_ERROR_INVALID_EXTERNAL_HANDLE: return "VK_ERROR_INVALID_EXTERNAL_HANDLE";
            case FSR3Constants.VK_ERROR_SURFACE_LOST_KHR:     return "VK_ERROR_SURFACE_LOST_KHR";
            case FSR3Constants.VK_ERROR_NATIVE_WINDOW_IN_USE_KHR: return "VK_ERROR_NATIVE_WINDOW_IN_USE_KHR";
            case FSR3Constants.VK_SUBOPTIMAL_KHR:             return "VK_SUBOPTIMAL_KHR";
            case FSR3Constants.VK_ERROR_OUT_OF_DATE_KHR:      return "VK_ERROR_OUT_OF_DATE_KHR";
            case FSR3Constants.VK_ERROR_VALIDATION_FAILED_EXT:  return "VK_ERROR_VALIDATION_FAILED_EXT";
            default:                                          return "UNKNOWN_VK_RESULT(" + result + ")";
        }
    }

    public static String createUserFriendlyMessage(Throwable e) {
        if (e == null) {
            return "";
        }

        String errorClass = e.getClass().getSimpleName();
        String errorMessage = e.getMessage() != null ? e.getMessage() : "";

        StringBuilder message = new StringBuilder();
        message.append("FSR3 Error Details:\n\n");

        if (errorClass.contains("UnsatisfiedLinkError")) {
            message.append("❌ Native library failed to load\n\n");
            message.append("Possible causes:\n");
            message.append("  • Missing fsr3_vulkanmod.dll file\n");
            message.append("  • Visual C++ Redistributable not installed\n");
            message.append("  • GPU does not meet minimum requirements\n\n");
            message.append("Suggested fixes:\n");
            message.append("  1. Reinstall the FSR3 mod\n");
            message.append("  2. Install VC++ Redistributable: ").append(FSR3Constants.VC_REDIST_DOWNLOAD_URL).append("\n");
            message.append("  3. Update your GPU drivers\n");

        } else if (errorClass.contains("Vulkan") || errorMessage.toLowerCase().contains("vulkan")) {
            message.append("❌ Vulkan rendering error\n\n");
            message.append("Possible causes:\n");
            message.append("  • GPU does not support Vulkan\n");
            message.append("  • Vulkan runtime not installed\n");
            message.append("  • Driver incompatibility\n\n");
            message.append("Suggested fixes:\n");
            message.append("  1. Update your GPU drivers\n");
            message.append("  2. Install the Vulkan runtime\n");
            message.append("  3. Restart the game\n");
            message.append("  4. Check log files for details\n");

        } else if (errorMessage.toLowerCase().contains("memory") ||
                   errorMessage.toLowerCase().contains("oom") ||
                   errorClass.toLowerCase().contains("memory") ||
                   errorClass.toLowerCase().contains("oom")) {
            message.append("❌ Out of memory\n\n");
            message.append("Possible causes:\n");
            message.append("  • Insufficient GPU memory\n");
            message.append("  • Insufficient system memory\n");
            message.append("  • Memory leak in another application\n\n");
            message.append("Suggested fixes:\n");
            message.append("  1. Lower render resolution\n");
            message.append("  2. Close other applications\n");
            message.append("  3. Lower render scale in settings\n");
            message.append("  4. Restart the game\n");

        } else if (errorMessage.toLowerCase().contains("extension") ||
                   errorMessage.toLowerCase().contains("gl_ext")) {
            message.append("⚠️ OpenGL extension error\n\n");
            message.append("Possible causes:\n");
            message.append("  • GPU does not support required OpenGL extensions\n");
            message.append("  • Outdated GPU drivers\n\n");
            message.append("Suggested fixes:\n");
            message.append("  1. Update your GPU drivers\n");
            message.append("  2. Check GPU compatibility\n");

        } else {
            message.append("❌ Unexpected error\n\n");
            message.append("Error type: ").append(errorClass).append("\n");
            message.append("Details: ").append(errorMessage).append("\n\n");
            message.append("Suggested fixes:\n");
            message.append("  • Check the game log files for more details\n");
            message.append("  • Restart the game\n");
            message.append("  • Report this issue if it persists\n");
        }

        message.append("\nFallback level: ").append(FSR3FallbackManager.getCurrentLevel().getName());
        message.append("\nFallback reason: ").append(FSR3FallbackManager.getFallbackReason());

        return message.toString();
    }

    public static String getExceptionSummary(Throwable e) {
        if (e == null) {
            return "";
        }

        return String.format("%s: %s",
            e.getClass().getSimpleName(),
            e.getMessage() != null ? e.getMessage() : "");
    }

    public static String getErrorStatistics() {
        StringBuilder stats = new StringBuilder();
        stats.append("=== FSR3 Error Statistics ===\n");
        stats.append("Total errors: ").append(totalErrorCount.get()).append("\n");
        stats.append("\nError type distribution:\n");

        for (Map.Entry<String, AtomicInteger> entry : errorTypeCounts.entrySet()) {
            stats.append(String.format("  %s: %d occurrences\n", entry.getKey(), entry.getValue().get()));
        }

        stats.append("\nFallback status:\n");
        stats.append("  Current level: ").append(FSR3FallbackManager.getCurrentLevel().getName()).append("\n");
        stats.append("  Consecutive errors: ").append(FSR3FallbackManager.getConsecutiveErrorCount()).append("\n");
        stats.append("====================\n");

        return stats.toString();
    }

    public static void resetErrorStatistics() {
        totalErrorCount.set(0);
        errorTypeCounts.clear();
        lastErrorTime.set(0);
        FSR3Logger.info("[{}] Error statistics reset", LOG_TAG);
    }

    public static int getTotalErrorCount() {
        return totalErrorCount.get();
    }

    public static int getErrorCountByType(String errorType) {
        AtomicInteger count = errorTypeCounts.get(errorType);
        return count != null ? count.get() : 0;
    }
}
