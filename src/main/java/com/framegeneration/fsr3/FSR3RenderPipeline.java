package com.framegeneration.fsr3;

import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicInteger;
import java.util.concurrent.atomic.AtomicLong;
import java.util.concurrent.atomic.AtomicReference;
import java.util.concurrent.locks.ReentrantLock;
import com.framegeneration.config.FSR3Constants;

/**
 * @brief FSR3RenderPipeline component for framegeneration
 * @details Provides functionality for the FSR3RenderPipeline module.
 */
public class FSR3RenderPipeline {

    private static final AtomicBoolean initialized = new AtomicBoolean(false);
    private static final ReentrantLock lock = new ReentrantLock();
    private static volatile FSR3RenderPipeline instance;

    private volatile long outputTextureHandle;
    private volatile long colorTextureHandle;

    public static FSR3RenderPipeline getInstance() {
        if (instance == null) {
            synchronized (FSR3RenderPipeline.class) {
                if (instance == null) {
                    instance = new FSR3RenderPipeline(
                        FSR3Constants.RESOLUTION_720P_WIDTH, FSR3Constants.RESOLUTION_720P_HEIGHT,
                        FSR3Constants.RESOLUTION_1080P_WIDTH, FSR3Constants.RESOLUTION_1080P_HEIGHT);
                }
            }
        }
        return instance;
    }

    public boolean initialize(int renderWidth, int renderHeight, int displayWidth, int displayHeight) {
        this.renderWidth = renderWidth;
        this.renderHeight = renderHeight;
        this.displayWidth = displayWidth;
        this.displayHeight = displayHeight;
        this.outputTextureHandle = 0;
        initialized.set(true);
        FSR3Logger.info("[FSR3RenderPipeline] Initialized: {}x{} -> {}x{}", renderWidth, renderHeight, displayWidth, displayHeight);
        return true;
    }

    public long getOutputTexture() {
        return outputTextureHandle;
    }

    public long getColorTexture() {
        return colorTextureHandle != 0 ? colorTextureHandle : outputTextureHandle;
    }

    public int getFrameId() {
        return currentFrameIndex.get();
    }

    private volatile long contextHandle;

    private volatile int renderWidth;
    private volatile int renderHeight;
    private volatile int displayWidth;
    private volatile int displayHeight;

    private volatile float sharpness;
    private volatile boolean frameGenerationEnabled;
    private volatile boolean debugMode;
    private volatile boolean hdrEnabled;

    // P0-04: Changed to atomic type, supports lock-free dispatch
    private final AtomicInteger currentFrameIndex = new AtomicInteger(0);
    private volatile long lastUpdateTimeMs;

    private final AtomicReference<Float> avgUpscaleTimeMs = new AtomicReference<>(0.0f);
    private final AtomicLong totalDispatches = new AtomicLong(0);
    private final AtomicLong failedDispatches = new AtomicLong(0);

    public FSR3RenderPipeline(int renderWidth, int renderHeight,
                              int displayWidth, int displayHeight) {
        this(renderWidth, renderHeight, displayWidth, displayHeight, 1.0f, false);
    }

    public FSR3RenderPipeline(int renderWidth, int renderHeight,
                              int displayWidth, int displayHeight,
                              float sharpness, boolean frameGenerationEnabled) {
        this.renderWidth = renderWidth;
        this.renderHeight = renderHeight;
        this.displayWidth = displayWidth;
        this.displayHeight = displayHeight;
        this.sharpness = Math.max(FSR3Constants.MIN_SHARPNESS, Math.min(FSR3Constants.MAX_SHARPNESS, sharpness));
        this.frameGenerationEnabled = frameGenerationEnabled;
    }

    public boolean initialize(long vkInstance, long physicalDevice, long device) {
        lock.lock();
        try {
            if (initialized.get()) {
                FSR3Logger.debug("[FSR3RenderPipeline] Already initialized");
                return true;
            }

            if (vkInstance == 0 || physicalDevice == 0 || device == 0) {
                FSR3Logger.error("[FSR3RenderPipeline] Invalid Vulkan handles");
                return false;
            }

            if (renderWidth <= 0 || renderHeight <= 0 ||
                displayWidth <= 0 || displayHeight <= 0) {
                FSR3Logger.error("[FSR3RenderPipeline] Invalid resolution parameters");
                return false;
            }

            try {
                contextHandle = FSR3Native.createFSR3Context(
                    vkInstance, physicalDevice, device,
                    renderWidth, renderHeight, displayWidth, displayHeight,
                    frameGenerationEnabled);

                if (contextHandle == 0) {
                    FSR3Logger.error("[FSR3RenderPipeline] Failed to create context");
                    return false;
                }

                setSharpness(sharpness);
                setHDRMode(hdrEnabled);

                initialized.set(true);
                currentFrameIndex.set(0);
                lastUpdateTimeMs = System.currentTimeMillis();
                avgUpscaleTimeMs.set(0.0f);
                totalDispatches.set(0);
                failedDispatches.set(0);

                FSR3Logger.info("[FSR3RenderPipeline] Initialized: {}x{} -> {}x{}, sharpness={}",
                    renderWidth, renderHeight, displayWidth, displayHeight, String.format("%.2f", sharpness));

                return true;
            } catch (UnsatisfiedLinkError e) {
                FSR3Logger.error("[FSR3RenderPipeline] Native library error: {}", e.getMessage());
                return false;
            }
        } finally {
            lock.unlock();
        }
    }

    public boolean dispatch(long colorTexture, long depthTexture,
                           long motionVectorTexture, long outputTexture,
                           float jitterX, float jitterY) {
        // P0-04: Lock-free fast path - fully lockless
        if (!initialized.get()) {
            FSR3Logger.error("[FSR3RenderPipeline] Not initialized");
            return false;
        }
        long ctxHandle = contextHandle;  // volatile read
        if (ctxHandle == 0) {
            FSR3Logger.error("[FSR3RenderPipeline] Context handle is 0");
            return false;
        }

        if (colorTexture == 0 || depthTexture == 0 ||
            motionVectorTexture == 0 || outputTexture == 0) {
            FSR3Logger.error("[FSR3RenderPipeline] Invalid texture handles");
            failedDispatches.incrementAndGet();
            return false;
        }

        if (jitterX < -FSR3Constants.JITTER_RANGE_HALF || jitterX > FSR3Constants.JITTER_RANGE_HALF ||
            jitterY < -FSR3Constants.JITTER_RANGE_HALF || jitterY > FSR3Constants.JITTER_RANGE_HALF) {
            FSR3Logger.warn("[FSR3RenderPipeline] Jitter out of range: ({}, {})", jitterX, jitterY);
        }

        long startTime = System.nanoTime();

        boolean success;
        try {
            success = FSR3Native.dispatchFSR3(
                ctxHandle, colorTexture, depthTexture,
                motionVectorTexture, outputTexture);
        } catch (UnsatisfiedLinkError | NullPointerException e) {
            FSR3Logger.error("[FSR3RenderPipeline] Native dispatch failed with invalid context: {}", e.getMessage());
            failedDispatches.incrementAndGet();
            return false;
        }

        long endTime = System.nanoTime();
        float elapsedMs = (endTime - startTime) / 1_000_000.0f;

        // P0-04: Lock-free statistics update
        long total = totalDispatches.incrementAndGet();

        // CAS loop updates moving average (better than mutex under high concurrency)
        float prevAvg, newAvg;
        do {
            prevAvg = avgUpscaleTimeMs.get();
            newAvg = (prevAvg * (total - 1) + elapsedMs) / total;
        } while (!avgUpscaleTimeMs.compareAndSet(prevAvg, newAvg));

        if (!success) {
            failedDispatches.incrementAndGet();
            FSR3Logger.error("[FSR3RenderPipeline] Dispatch failed");
            return false;
        }

        currentFrameIndex.incrementAndGet();
        lastUpdateTimeMs = System.currentTimeMillis();

        if (FSR3Logger.isDebugEnabled()) {
            FSR3Logger.debug("[FSR3RenderPipeline] Dispatch #{} in {}ms",
                currentFrameIndex.get(), String.format("%.2f", elapsedMs));
        }

        return true;
    }

    // Halton sequence provides low-discrepancy sampling for sub-pixel jitter,
    // distributing samples more uniformly than random or grid patterns
    public float[] calculateJitterOffset(int sampleIndex, int totalSamples) {
        if (totalSamples <= 0 || sampleIndex < 0 || sampleIndex >= totalSamples) {
            return new float[]{0.0f, 0.0f};
        }

        float jitterX = halton(sampleIndex, 2);
        float jitterY = halton(sampleIndex, 3);

        return new float[]{jitterX - FSR3Constants.NDC_TO_PIXEL_SCALE, jitterY - FSR3Constants.NDC_TO_PIXEL_SCALE};
    }

    // Halton (2,3) sequence: base-2 for X, base-3 for Y gives best 2D distribution
    private float halton(int index, int base) {
        float result = 0;
        float fraction = 1.0f / base;

        while (index > 0) {
            result += (index % base) * fraction;
            index /= base;
            fraction /= base;
        }

        return result;
    }

    public void updateJitter(int frameIndex, float[] jitterOffset) {
        if (!initialized.get() || jitterOffset == null || jitterOffset.length < 2) {
            return;
        }

        try {
            FSR3Native.updateFSR3Context(contextHandle, frameIndex,
                jitterOffset[0], jitterOffset[1]);
        } catch (Exception e) {
            FSR3Logger.error("[FSR3RenderPipeline] Error updating jitter via native: {}, using Java fallback", e.getMessage());
            float haltonX = halton(frameIndex, 2) - 0.5f;
            float haltonY = halton(frameIndex, 3) - 0.5f;
            jitterOffset[0] = haltonX;
            jitterOffset[1] = haltonY;
        }
    }

    public void setSharpness(float sharpness) {
        lock.lock();
        try {
            if (contextHandle == 0) {
                return;
            }
            this.sharpness = Math.max(FSR3Constants.MIN_SHARPNESS, Math.min(FSR3Constants.MAX_SHARPNESS, sharpness));
            FSR3Native.setSharpnessForContext(contextHandle, sharpness);
        } catch (Exception e) {
            FSR3Logger.error("[FSR3RenderPipeline] Error setting sharpness: {}", e.getMessage());
        } finally {
            lock.unlock();
        }
    }

    public float getSharpness() {
        return sharpness;
    }

    public void setHDRMode(boolean enabled) {
        this.hdrEnabled = enabled;
        try {
            FSR3Native.setHDRMode(enabled);
        } catch (Exception e) {
            FSR3Logger.error("[FSR3RenderPipeline] Error setting HDR mode: {}", e.getMessage());
        }
    }

    public boolean isHDRMode() {
        return hdrEnabled;
    }

    public boolean isInitialized() {
        return initialized.get();
    }

    public void destroy() {
        lock.lock();
        try {
            if (!initialized.get()) {
                return;
            }

            try {
                if (contextHandle != 0) {
                    FSR3Native.destroyFSR3Context(contextHandle);
                    contextHandle = 0;
                }

                initialized.set(false);
                currentFrameIndex.set(0);
                lastUpdateTimeMs = 0;
                avgUpscaleTimeMs.set(0.0f);
                totalDispatches.set(0);
                failedDispatches.set(0);

                FSR3Logger.info("[FSR3RenderPipeline] Destroyed successfully");
            } catch (Exception e) {
                FSR3Logger.error("[FSR3RenderPipeline] Error during destroy: {}", e.getMessage());
            }
        } finally {
            lock.unlock();
        }
    }

    public float[] getStats() {
        lock.lock();
        try {
            if (!initialized.get()) {
                return new float[]{0, 0, 0, 0};
            }

            try {
                float[] nativeStats = FSR3Native.getStats(contextHandle);

                long totalD = totalDispatches.get();
                long failedD = failedDispatches.get();
                float successRate = totalD > 0
                    ? (float)(totalD - failedD) / totalD * 100.0f
                    : 100.0f;

                float nativeLatencyMs = (nativeStats != null && nativeStats.length > 0) ? nativeStats[0] : 0.0f;
                float nativeFps = (nativeStats != null && nativeStats.length > 1) ? nativeStats[1] : 0.0f;

                return new float[]{
                    renderWidth,
                    renderHeight,
                    avgUpscaleTimeMs.get(),
                    successRate,
                    nativeLatencyMs,
                    nativeFps
                };
            } catch (Exception e) {
                FSR3Logger.error("[FSR3RenderPipeline] Error getting stats: {}", e.getMessage());
                return new float[]{0, 0, 0, 0};
            }
        } finally {
            lock.unlock();
        }
    }

    public void setDebugMode(boolean enabled) {
        this.debugMode = enabled;
        try {
            FSR3Native.setFSR3Debug(enabled);
        } catch (Exception e) {
            FSR3Logger.error("[FSR3RenderPipeline] Error setting debug mode: {}", e.getMessage());
        }
    }

    public boolean isDebugMode() {
        return debugMode;
    }

    public int getCurrentFrameIndex() {
        return currentFrameIndex.get();
    }

    public long getTimeSinceLastUpdateMs() {
        if (!initialized.get()) {
            return -1;
        }
        return System.currentTimeMillis() - lastUpdateTimeMs;
    }

    public void resetStats() {
        lock.lock();
        try {
            totalDispatches.set(0);
            failedDispatches.set(0);
            avgUpscaleTimeMs.set(0.0f);
        } finally {
            lock.unlock();
        }
    }

    public static String getVersion() {
        try {
            return FSR3Native.getVersion();
        } catch (Exception e) {
            FSR3Logger.error("[FSR3RenderPipeline] Error getting version: {}", e.getMessage());
            return "Unknown";
        }
    }

    public static boolean isFSR4Available() {
        try {
            return FSR3Native.isFSR4Supported();
        } catch (Exception e) {
            FSR3Logger.error("[FSR3RenderPipeline] Error checking FSR4: {}", e.getMessage());
            return false;
        }
    }

    public static void cleanup() {
        FSR3RenderPipeline current = instance;
        if (current != null) {
            current.destroy();
        }
        try {
            FSR3Native.cleanup();
        } catch (Exception e) {
            FSR3Logger.error("[FSR3RenderPipeline] Error during cleanup: {}", e.getMessage());
        }
        synchronized (FSR3RenderPipeline.class) {
            instance = null;
        }
        FSR3Logger.info("[FSR3RenderPipeline] Cleaned up");
    }

    public float getSuccessRate() {
        if (!initialized.get() || totalDispatches.get() == 0) {
            return 100.0f;
        }
        long totalD = totalDispatches.get();
        long failedD = failedDispatches.get();
        return (float)(totalD - failedD) / totalD * 100.0f;
    }

    public float getAverageUpscaleTimeMs() {
        return avgUpscaleTimeMs.get();
    }
}
