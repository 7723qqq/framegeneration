package com.framegeneration.fsr3;

import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicLong;
import java.util.concurrent.atomic.AtomicReference;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.backend.VulkanBackend;
import com.framegeneration.fsr3.fallback.FSR3FallbackManager;

/**
 * @brief FSR3ErrorRecovery component for framegeneration
 * @details Provides functionality for the FSR3ErrorRecovery module.
 */
public class FSR3ErrorRecovery {

    private static final String LOG_TAG = "FSR3Recovery";

    public enum RecoveryAction {
        NONE,
        RETRY,
        REBUILD_SWAPCHAIN,
        REBUILD_RESOURCES,
        REINITIALIZE_CONTEXT,
        FALLBACK_ONE_LEVEL,
        FULL_FALLBACK,
        RESTART_RENDERER
    }

    public enum RecoveryState {
        IDLE,
        RECOVERING,
        RECOVERED,
        FAILED
    }

    private static final AtomicReference<RecoveryState> currentState =
        new AtomicReference<>(RecoveryState.IDLE);

    private static final AtomicInteger retryCount = new AtomicInteger(0);
    private static final AtomicInteger totalRecoveryAttempts = new AtomicInteger(0);
    private static final AtomicInteger successfulRecoveries = new AtomicInteger(0);
    private static final AtomicInteger failedRecoveries = new AtomicInteger(0);

    private static final AtomicLong lastRecoveryTime = new AtomicLong(0);
    private static final AtomicLong recoveryStartTime = new AtomicLong(0);

    private static final AtomicBoolean isRecovering = new AtomicBoolean(false);

    // Use constants from FSR3Constants for configurable values
    private static final int MAX_RETRY_ATTEMPTS = FSR3Constants.MAX_RETRY_ATTEMPTS;
    private static final long RECOVERY_COOLDOWN_MS = FSR3Constants.RECOVERY_COOLDOWN_MS;
    private static final long RECOVERY_TIMEOUT_MS = FSR3Constants.RECOVERY_TIMEOUT_MS;

    private static final AtomicInteger consecutiveDeviceLostErrors = new AtomicInteger(0);
    private static final int MAX_DEVICE_LOST_ERRORS = FSR3Constants.MAX_DEVICE_LOST_ERRORS;

    // Use authoritative Vulkan constants from FSR3Constants
    private static final int VK_ERROR_OUT_OF_HOST_MEMORY = FSR3Constants.VK_ERROR_OUT_OF_HOST_MEMORY;
    private static final int VK_ERROR_OUT_OF_DEVICE_MEMORY = FSR3Constants.VK_ERROR_OUT_OF_DEVICE_MEMORY;
    private static final int VK_ERROR_INITIALIZATION_FAILED = FSR3Constants.VK_ERROR_INITIALIZATION_FAILED;
    private static final int VK_ERROR_DEVICE_LOST = FSR3Constants.VK_ERROR_DEVICE_LOST;
    private static final int VK_ERROR_OUT_OF_DATE_KHR = FSR3Constants.VK_ERROR_OUT_OF_DATE_KHR;
    private static final int VK_SUBOPTIMAL_KHR = FSR3Constants.VK_SUBOPTIMAL_KHR;
    private static final int VK_ERROR_OUT_OF_POOL_MEMORY = FSR3Constants.VK_ERROR_OUT_OF_POOL_MEMORY;
    private static final int VK_ERROR_INVALID_EXTERNAL_HANDLE = FSR3Constants.VK_ERROR_INVALID_EXTERNAL_HANDLE;
    private static final int VK_ERROR_MEMORY_MAP_FAILED = FSR3Constants.VK_ERROR_MEMORY_MAP_FAILED;
    private static final int VK_ERROR_SURFACE_LOST_KHR = FSR3Constants.VK_ERROR_SURFACE_LOST_KHR;
    private static final int VK_ERROR_NATIVE_WINDOW_IN_USE_KHR = FSR3Constants.VK_ERROR_NATIVE_WINDOW_IN_USE_KHR;
    private static final int VK_ERROR_VALIDATION_FAILED_EXT = FSR3Constants.VK_ERROR_VALIDATION_FAILED_EXT;
    private static final int VK_ERROR_FRAGMENTATION = FSR3Constants.VK_ERROR_FRAGMENTATION;

    public static class RecoveryResult {
        public final boolean success;
        public final RecoveryAction action;
        public final String message;
        public final long durationMs;

        public RecoveryResult(boolean success, RecoveryAction action, String message, long durationMs) {
            this.success = success;
            this.action = action;
            this.message = message;
            this.durationMs = durationMs;
        }
    }

    public static RecoveryResult handleVulkanErrorWithRecovery(int vkResult, String context) {
        if (context == null || context.isEmpty()) {
            FSR3Logger.warn("[{}] Context is null or empty, using default", LOG_TAG);
            context = "unknown";
        }

        RecoveryAction action = determineRecoveryAction(vkResult);

        FSR3Logger.info("[{}] Handling Vulkan error: {} ({})",
            LOG_TAG, vkResult, FSR3ExceptionHandler.vkResultToString(vkResult));
        FSR3Logger.info("[{}] Recovery action: {}", LOG_TAG, action.name());

        return executeRecovery(action, context);
    }

    public static RecoveryAction determineRecoveryAction(int vkResult) {
        return classifyVulkanError(vkResult);
    }

    private static RecoveryAction classifyVulkanError(int vkResult) {
        if (vkResult == 0) {
            return RecoveryAction.NONE;
        } else if (vkResult == VK_ERROR_OUT_OF_DATE_KHR || vkResult == VK_SUBOPTIMAL_KHR) {
            return RecoveryAction.REBUILD_SWAPCHAIN;
        } else if (vkResult == VK_ERROR_DEVICE_LOST) {
            consecutiveDeviceLostErrors.incrementAndGet();
            if (consecutiveDeviceLostErrors.get() > MAX_DEVICE_LOST_ERRORS) {
                return RecoveryAction.FULL_FALLBACK;
            }
            return RecoveryAction.REINITIALIZE_CONTEXT;
        } else if (vkResult == VK_ERROR_OUT_OF_HOST_MEMORY || vkResult == VK_ERROR_OUT_OF_DEVICE_MEMORY || vkResult == VK_ERROR_FRAGMENTATION) {
            return RecoveryAction.FALLBACK_ONE_LEVEL;
        } else if (vkResult == VK_ERROR_OUT_OF_POOL_MEMORY) {
            return RecoveryAction.REBUILD_SWAPCHAIN;
        } else if (vkResult == VK_ERROR_INVALID_EXTERNAL_HANDLE) {
            return RecoveryAction.RETRY;
        } else if (vkResult == VK_ERROR_INITIALIZATION_FAILED || vkResult == VK_ERROR_MEMORY_MAP_FAILED || vkResult == VK_ERROR_SURFACE_LOST_KHR || vkResult == VK_ERROR_NATIVE_WINDOW_IN_USE_KHR || vkResult == VK_ERROR_VALIDATION_FAILED_EXT) {
            return RecoveryAction.REINITIALIZE_CONTEXT;
        } else {
            return RecoveryAction.FALLBACK_ONE_LEVEL;
        }
    }

    public static RecoveryResult executeRecovery(RecoveryAction action, String context) {
        if (action == null) {
            FSR3Logger.error("[{}] RecoveryAction is null", LOG_TAG);
            return new RecoveryResult(false, RecoveryAction.NONE, "Invalid action", 0);
        }

        if (context == null || context.isEmpty()) {
            FSR3Logger.warn("[{}] Context is null or empty, using default", LOG_TAG);
            context = "unknown";
        }

        if (action == RecoveryAction.NONE) {
            return new RecoveryResult(true, action, "", 0);
        }

        if (!isRecovering.compareAndSet(false, true)) {
            FSR3Logger.warn("[{}] Recovery already in progress", LOG_TAG);
            return new RecoveryResult(false, action, "", 0);
        }

        long startTime = System.currentTimeMillis();
        recoveryStartTime.set(startTime);
        currentState.set(RecoveryState.RECOVERING);
        totalRecoveryAttempts.incrementAndGet();

        FSR3Logger.info("[{}] ========== Recovery Started ==========", LOG_TAG);
        FSR3Logger.info("[{}] Action: {}", LOG_TAG, action.name());
        FSR3Logger.info("[{}] Context: {}", LOG_TAG, context);

        boolean success = false;
        String message = "";

        try {
            switch (action) {
                case RETRY:
                    success = executeRetry(context);
                    message = success ? "Retry successful" : "Retry failed";
                    break;

                case REBUILD_SWAPCHAIN:
                    success = executeRebuildSwapChain(context);
                    message = success ? "SwapChain rebuilt" : "SwapChain rebuild failed";
                    break;

                case REBUILD_RESOURCES:
                    success = executeRebuildResources(context);
                    message = success ? "Resources rebuilt" : "Resources rebuild failed";
                    break;

                case REINITIALIZE_CONTEXT:
                    success = executeReinitializeContext(context);
                    message = success ? "Context reinitialized" : "Context reinitialization failed";
                    break;

                case FALLBACK_ONE_LEVEL:
                    success = executeFallbackOneLevel(context);
                    message = success ? "Fallback successful" : "Fallback failed";
                    break;

                case FULL_FALLBACK:
                    success = executeFullFallback(context);
                    message = success ? "Full fallback successful" : "Full fallback failed";
                    break;

                case RESTART_RENDERER:
                    success = executeRestartRenderer(context);
                    message = success ? "Renderer restarted" : "Renderer restart failed";
                    break;

                default:
                    message = "Unknown action";
                    break;
            }
        } catch (Throwable e) {
            FSR3Logger.error("[{}] Exception: {}", LOG_TAG, e.getMessage(), e);
            message = "Exception: " + e.getMessage();
            success = false;
        }

        long duration = System.currentTimeMillis() - startTime;
        lastRecoveryTime.set(System.currentTimeMillis());

        if (success) {
            successfulRecoveries.incrementAndGet();
            currentState.set(RecoveryState.RECOVERED);
            consecutiveDeviceLostErrors.set(0);
            FSR3FallbackManager.resetConsecutiveErrors();
            FSR3Logger.info("[{}] Recovery successful (duration: {}ms)", LOG_TAG, duration);
        } else {
            failedRecoveries.incrementAndGet();
            currentState.set(RecoveryState.FAILED);
            FSR3Logger.error("[{}] Recovery failed (duration: {}ms)", LOG_TAG, duration);
        }

        FSR3Logger.info("[{}] ========== Recovery Ended ==========", LOG_TAG);

        isRecovering.set(false);

        return new RecoveryResult(success, action, message, duration);
    }

    private static boolean executeRetry(String context) {
        int currentRetry = retryCount.incrementAndGet();

        if (currentRetry > MAX_RETRY_ATTEMPTS) {
            FSR3Logger.warn("[{}] Max retries exceeded: {}", LOG_TAG, currentRetry);
            retryCount.set(0);
            return false;
        }

        FSR3Logger.info("[{}] Retrying ({}/{})", LOG_TAG, currentRetry, MAX_RETRY_ATTEMPTS);

        try {
            Thread.sleep(100 * currentRetry);

            if (context.contains("dispatch") || context.contains("frame")) {
                FSR3Native.deviceWaitIdle();
            }

            if (context.contains("swapchain") || context.contains("SwapChain")) {
                return executeRebuildSwapChain(context);
            }

            if (context.contains("resource") || context.contains("Resource")) {
                return executeRebuildResources(context);
            }

            return true;
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            return false;
        } catch (Throwable e) {
            FSR3Logger.error("[{}] Retry error: {}", LOG_TAG, e.getMessage());
            return false;
        }
    }

    private static boolean executeRebuildSwapChain(String context) {
        FSR3Logger.info("[{}] Rebuilding SwapChain...", LOG_TAG);

        try {
            OptimizedGLVulkanFSR renderer = OptimizedGLVulkanFSR.getInstance();
            if (renderer == null || !renderer.isInitialized()) {
                FSR3Logger.error("[{}] Renderer not initialized", LOG_TAG);
                return false;
            }

            FSR3Native.destroySwapChain();

            int width = renderer.getDisplayWidth();
            int height = renderer.getDisplayHeight();

            if (width <= 0 || height <= 0) {
                FSR3Logger.error("[{}] Invalid dimensions: {}x{}", LOG_TAG, width, height);
                return false;
            }

            boolean result = FSR3Native.recreateSwapChainWithResult(width, height);

            if (result) {
                FSR3Logger.info("[{}] SwapChain rebuilt: {}x{}", LOG_TAG, width, height);
            } else {
                FSR3Logger.error("[{}] SwapChain rebuild failed", LOG_TAG);
            }

            return result;

        } catch (Throwable e) {
            FSR3Logger.error("[{}] SwapChain error: {}", LOG_TAG, e.getMessage(), e);
            return false;
        }
    }

    private static boolean executeRebuildResources(String context) {
        FSR3Logger.info("[{}] Rebuilding resources...", LOG_TAG);

        try {
            OptimizedGLVulkanFSR renderer = OptimizedGLVulkanFSR.getInstance();
            if (renderer == null) {
                FSR3Logger.error("[{}] Renderer is null", LOG_TAG);
                return false;
            }

            int renderWidth = renderer.getRenderWidth();
            int renderHeight = renderer.getRenderHeight();
            int displayWidth = renderer.getDisplayWidth();
            int displayHeight = renderer.getDisplayHeight();

            if (renderWidth <= 0 || renderHeight <= 0 || displayWidth <= 0 || displayHeight <= 0) {
                FSR3Logger.error("[{}] Invalid dimensions: {}x{} -> {}x{}", LOG_TAG,
                    renderWidth, renderHeight, displayWidth, displayHeight);
                return false;
            }

            renderer.cleanup();

            boolean result = renderer.initialize(
                renderWidth, renderHeight,
                displayWidth, displayHeight,
                FSR3FallbackManager.supportsFrameGeneration()
            );

            if (result) {
                FSR3Logger.info("[{}] Resources rebuilt successfully", LOG_TAG);
            } else {
                FSR3Logger.error("[{}] Resources rebuild failed", LOG_TAG);
            }

            return result;

        } catch (Throwable e) {
            FSR3Logger.error("[{}] Resource error: {}", LOG_TAG, e.getMessage(), e);
            return false;
        }
    }

    private static boolean executeReinitializeContext(String context) {
        FSR3Logger.info("[{}] Reinitializing context...", LOG_TAG);

        try {
            FSR3Native.cleanup();

            Thread.sleep(100);

            long[] vkHandles;
            if (!VulkanBackend.initialize()) {
                FSR3Logger.error("[{}] Vulkan initialization failed: {}", LOG_TAG, VulkanBackend.getLastError());
                return false;
            }
            vkHandles = new long[]{
                VulkanBackend.getInstance(),
                VulkanBackend.getPhysicalDevice(),
                VulkanBackend.getDevice()
            };

            OptimizedGLVulkanFSR renderer = OptimizedGLVulkanFSR.getInstance();
            if (renderer != null && renderer.isInitialized()) {
                int rW = renderer.getRenderWidth();
                int rH = renderer.getRenderHeight();
                int dW = renderer.getDisplayWidth();
                int dH = renderer.getDisplayHeight();

                if (rW <= 0 || rH <= 0 || dW <= 0 || dH <= 0) {
                    FSR3Logger.error("[{}] Invalid dimensions: {}x{} -> {}x{}", LOG_TAG, rW, rH, dW, dH);
                    return false;
                }

                renderer.cleanup();

                boolean result = renderer.initialize(rW, rH, dW, dH,
                    FSR3FallbackManager.supportsFrameGeneration()
                );

                if (!result) {
                    FSR3Logger.error("[{}] Renderer reinitialization failed", LOG_TAG);
                    return false;
                }
            }

            FSR3Logger.info("[{}] Context reinitialized successfully", LOG_TAG);
            return true;

        } catch (Throwable e) {
            FSR3Logger.error("[{}] Reinitialize error: {}", LOG_TAG, e.getMessage(), e);
            return false;
        }
    }

    private static boolean executeFallbackOneLevel(String context) {
        FSR3Logger.info("[{}] Falling back one level...", LOG_TAG);

        boolean result = FSR3FallbackManager.fallbackOneLevel(context);

        if (result) {
            FSR3FallbackManager.FallbackLevel level = FSR3FallbackManager.getCurrentLevel();
            FSR3Logger.info("[{}] Fallback successful: {}", LOG_TAG,
                level != null ? level.getName() : "unknown");
        } else {
            FSR3Logger.error("[{}] Fallback failed", LOG_TAG);
        }

        return result;
    }

    private static boolean executeFullFallback(String context) {
        FSR3Logger.info("[{}] Executing full fallback...", LOG_TAG);

        boolean result = FSR3FallbackManager.disableFSR(
            context,
            FSR3FallbackManager.ErrorType.VULKAN_DEVICE_LOST
        );

        if (result) {
            FSR3Logger.info("[{}] Full fallback, FSR disabled", LOG_TAG);
        } else {
            FSR3Logger.error("[{}] Full fallback failed", LOG_TAG);
        }

        return result;
    }

    private static boolean executeRestartRenderer(String context) {
        FSR3Logger.info("[{}] Restarting renderer...", LOG_TAG);

        try {
            OptimizedGLVulkanFSR renderer = OptimizedGLVulkanFSR.getInstance();
            if (renderer != null) {
                renderer.cleanup();
            }

            Thread.sleep(200);

            FSR3Native.cleanup();
            FSR3Native.shutdown();

            Thread.sleep(100);

            FSR3FallbackManager.reset();

            // NOTE: resetForTesting() and reloadNativeLibrary() are unsafe in production.
            // The JVM does not allow re-loading a native library that was already loaded.
            // Instead, attempt to reinitialize using the already-loaded library.
            if (!SelfContainedNativeLoader.isNativeLoaded()) {
                boolean loadSuccess = SelfContainedNativeLoader.loadNativeLibrary();
                if (!loadSuccess) {
                    FSR3Logger.error("[{}] Native load failed: {}", LOG_TAG, SelfContainedNativeLoader.getFailureReason());
                    return false;
                }
            }

            if (renderer != null) {
                boolean initSuccess = renderer.initialize(renderer.getRenderWidth(), renderer.getRenderHeight(),
                    renderer.getDisplayWidth(), renderer.getDisplayHeight(), true);
                if (!initSuccess) {
                    FSR3Logger.error("[{}] Renderer restart failed", LOG_TAG);
                    return false;
                }
            }

            FSR3Logger.info("[{}] Renderer restarted successfully", LOG_TAG);
            return true;

        } catch (Throwable e) {
            FSR3Logger.error("[{}] Restart error: {}", LOG_TAG, e.getMessage(), e);
            return false;
        }
    }

    public static boolean canAttemptRecovery() {
        if (isRecovering.get()) {
            return false;
        }

        long lastRecovery = lastRecoveryTime.get();
        if (lastRecovery > 0) {
            long elapsed = System.currentTimeMillis() - lastRecovery;
            if (elapsed < RECOVERY_COOLDOWN_MS) {
                return false;
            }
        }

        return true;
    }

    public static RecoveryState getCurrentState() {
        return currentState.get();
    }

    public static boolean isRecovering() {
        return isRecovering.get();
    }

    public static void resetRetryCount() {
        retryCount.set(0);
    }

    public static String getRecoveryStatistics() {
        StringBuilder stats = new StringBuilder();
        stats.append("=== FSR3 Recovery Statistics ===\n");
        stats.append("State: ").append(currentState.get().name()).append("\n");
        stats.append("Total attempts: ").append(totalRecoveryAttempts.get()).append("\n");
        stats.append("Successful: ").append(successfulRecoveries.get()).append("\n");
        stats.append("Failed: ").append(failedRecoveries.get()).append("\n");

        double successRate = 0.0;
        int total = totalRecoveryAttempts.get();
        if (total > 0) {
            successRate = (double) successfulRecoveries.get() / total * 100.0;
        }
        stats.append("Success rate: ").append(String.format("%.1f%%", successRate)).append("\n");
        stats.append("Consecutive device lost: ").append(consecutiveDeviceLostErrors.get()).append("\n");
        stats.append("====================\n");

        return stats.toString();
    }

    public static void resetStatistics() {
        retryCount.set(0);
        totalRecoveryAttempts.set(0);
        successfulRecoveries.set(0);
        failedRecoveries.set(0);
        consecutiveDeviceLostErrors.set(0);
        lastRecoveryTime.set(0);
        currentState.set(RecoveryState.IDLE);

        FSR3Logger.info("[{}] Statistics reset", LOG_TAG);
    }

    public static int getTotalRecoveryAttempts() {
        return totalRecoveryAttempts.get();
    }

    public static int getSuccessfulRecoveries() {
        return successfulRecoveries.get();
    }

    public static int getFailedRecoveries() {
        return failedRecoveries.get();
    }
}
