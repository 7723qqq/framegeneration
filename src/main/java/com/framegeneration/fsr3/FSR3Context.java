package com.framegeneration.fsr3;

import java.util.concurrent.locks.ReentrantLock;
import org.slf4j.Logger;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.fsr3.backend.VulkanBackend;
import com.mojang.logging.LogUtils;

/**
 * @brief FSR3Context - context for framegeneration
 * @details Provides functionality for the FSR3Context module.
 */
public class FSR3Context {
    private static final Logger LOGGER = LogUtils.getLogger();

    private final ReentrantLock contextLock = new ReentrantLock();
    private volatile long nativeContext = 0;
    private volatile boolean initialized = false;
    private volatile boolean frameGenerationEnabled = false;
    private volatile boolean hdrEnabled = false;

    private volatile int currentWidth = 0;
    private volatile int currentHeight = 0;
    private volatile float renderScale = 1.0f;
    private volatile float sharpness = 0.2f;

    private volatile int jitterIndex = 0;
    private static final float[] JITTER_SEQUENCE = {
        -0.5f, -0.5f,  0.5f, -0.5f, -0.5f,  0.5f,  0.5f,  0.5f,
        -0.25f, -0.25f,  0.25f, -0.25f, -0.25f,  0.25f,  0.25f,  0.25f
    };

    public FSR3Context() {
        if (!SelfContainedNativeLoader.isNativeLoaded()) {
            LOGGER.error("FSR3 native library not loaded");
        }
    }

    private long[] ensureVulkanHandles() {
        if (!VulkanBackend.isInitialized()) {
            if (!VulkanBackend.initialize()) {
                LOGGER.error("ensureVulkanHandles: VulkanBackend initialization failed - {}",
                    VulkanBackend.getLastError());
                return null;
            }
        }
        long instance = VulkanBackend.getInstance();
        long physicalDevice = VulkanBackend.getPhysicalDevice();
        long device = VulkanBackend.getDevice();
        if (instance == 0 || physicalDevice == 0) {
            LOGGER.error("ensureVulkanHandles: Invalid cached handles - instance={}, physicalDevice={}, device={}",
                instance, physicalDevice, device);
            return null;
        }
        return new long[]{instance, physicalDevice, device};
    }

    public boolean initialize(int width, int height) {
        contextLock.lock();
        try {
            if (initialized) {
                if (!shutdownInternal()) {
                    LOGGER.warn("Previous context shutdown failed, forcing cleanup");
                    forceCleanupInternal();
                }
            }

            if (!SelfContainedNativeLoader.isNativeLoaded()) {
                LOGGER.error("Cannot initialize FSR3: native library not loaded");
                return false;
            }

            LOGGER.info("Initializing FSR3 context: {}x{}", width, height);

            float effectiveScale = renderScale > 0.0f ? renderScale : 1.0f;
            int displayWidth = Math.max(1, Math.round(width / effectiveScale));
            int displayHeight = Math.max(1, Math.round(height / effectiveScale));

            long[] handles = ensureVulkanHandles();
            if (handles == null) {
                LOGGER.error("Failed to obtain Vulkan handles for FSR3 context creation");
                return false;
            }

            nativeContext = FSR3Native.Safe.createFSR3Context(
                handles[0], handles[1], handles[2],
                width, height, displayWidth, displayHeight, true
            );
            if (nativeContext == 0) {
                LOGGER.error("Failed to create native FSR3 context");
                return false;
            }

            currentWidth = width;
            currentHeight = height;

            applyConfigurationInternal();

            initialized = true;
            LOGGER.info("FSR3 context initialized successfully with native handle: {}", nativeContext);
            return true;

        } catch (Exception e) {
            LOGGER.error("Failed to initialize FSR3 context", e);
            forceCleanupInternal();
            return false;
        } finally {
            contextLock.unlock();
        }
    }

    public boolean shutdown() {
        contextLock.lock();
        try {
            return shutdownInternal();
        } finally {
            contextLock.unlock();
        }
    }

    private boolean shutdownInternal() {
        if (!initialized || nativeContext == 0) {
            return true;
        }

        long contextToCleanup = nativeContext;
        boolean success = true;
        try {
            FSR3Native.Safe.destroyFSR3Context(contextToCleanup);
            LOGGER.info("FSR3 context shutdown");
        } catch (Exception e) {
            LOGGER.error("Error shutting down FSR3 context", e);
            success = false;
        } finally {
            nativeContext = 0;
            initialized = false;
        }

        if (!success) {
            LOGGER.warn("FSR3 context shutdown completed with errors, forcing cleanup");
        }
        return success;
    }

    private void forceCleanup() {
        contextLock.lock();
        try {
            forceCleanupInternal();
        } finally {
            contextLock.unlock();
        }
    }

    private void forceCleanupInternal() {
        long contextToCleanup = nativeContext;
        nativeContext = 0;
        initialized = false;
        currentWidth = 0;
        currentHeight = 0;
        jitterIndex = 0;

        if (contextToCleanup != 0) {
            try {
                FSR3Native.Safe.destroyFSR3Context(contextToCleanup);
                LOGGER.info("FSR3 context force-cleanup: native context 0x{} destroyed",
                    Long.toHexString(contextToCleanup));
            } catch (Exception e) {
                LOGGER.error("FSR3 context force-cleanup: failed to destroy native context 0x{}: {}",
                    Long.toHexString(contextToCleanup), e.getMessage());
            }
        }
    }

    public boolean isInitialized() {
        return initialized && nativeContext != 0;
    }

    public boolean resize(int width, int height) {
        if (currentWidth != width || currentHeight != height) {
            LOGGER.info("Resizing FSR3 context to {}x{}", width, height);
            return initialize(width, height);
        }
        LOGGER.debug("FSR3 context resize skipped - dimensions unchanged ({}x{})", width, height);
        return true;
    }

    public void applyConfiguration() {
        contextLock.lock();
        try {
            applyConfigurationInternal();
        } finally {
            contextLock.unlock();
        }
    }

    private void applyConfigurationInternal() {
        if (!initialized) return;

        renderScale = (float) FSR3Config.getRenderScale();
        sharpness = (float) FSR3Config.getSharpness();

        FSR3Native.setSharpnessForContext(nativeContext, sharpness);

        frameGenerationEnabled = FSR3Config.isFrameGenerationEnabled();
        hdrEnabled = false;

        LOGGER.debug("FSR3 configuration applied: scale={}, sharpness={}, frameGen={}",
            renderScale, sharpness, frameGenerationEnabled);
    }

    public boolean generateFrame(int colorTexture, int depthTexture, int motionVectors, int outputTexture) {
        if (!initialized || nativeContext == 0) {
            return false;
        }

        contextLock.lock();
        try {
            if (!initialized || nativeContext == 0) {
                return false;
            }

            int maxJitterIndex = JITTER_SEQUENCE.length / 2;
            if (jitterIndex < 0 || jitterIndex >= maxJitterIndex) {
                jitterIndex = 0;
            }

            int idxX = jitterIndex * 2;
            int idxY = jitterIndex * 2 + 1;
            if (idxX >= JITTER_SEQUENCE.length || idxY >= JITTER_SEQUENCE.length) {
                jitterIndex = 0;
                idxX = 0;
                idxY = 1;
            }

            float jitterX = currentWidth > 0 ? JITTER_SEQUENCE[idxX] / currentWidth : 0.0f;
            float jitterY = currentHeight > 0 ? JITTER_SEQUENCE[idxY] / currentHeight : 0.0f;

            jitterIndex = (jitterIndex + 1) % maxJitterIndex;

            boolean success = FSR3Native.Safe.dispatchUpscale(
                colorTexture, depthTexture, motionVectors, outputTexture,
                jitterX, jitterY, jitterIndex
            );

            if (!success) {
                LOGGER.warn("FSR3 frame generation failed");
            }

            return success;

        } catch (Exception e) {
            LOGGER.error("Error during FSR3 frame generation", e);
            return false;
        } finally {
            contextLock.unlock();
        }
    }

    public void reset() {
        contextLock.lock();
        try {
            if (initialized && nativeContext != 0) {
                FSR3Native.Safe.resetHistory();
                jitterIndex = 0;
                LOGGER.debug("FSR3 context reset");
            }
        } finally {
            contextLock.unlock();
        }
    }

    public float[] getPerformanceStats() {
        contextLock.lock();
        try {
            if (initialized && nativeContext != 0) {
                return FSR3Native.Safe.getStats(nativeContext);
            }
            return new float[0];
        } finally {
            contextLock.unlock();
        }
    }

    public float getRenderScale() {
        return renderScale;
    }

    public float getSharpness() {
        return sharpness;
    }

    public boolean isFrameGenerationEnabled() {
        return frameGenerationEnabled;
    }

    public boolean isHDREnabled() {
        return hdrEnabled;
    }

    public String getVersion() {
        if (SelfContainedNativeLoader.isNativeLoaded()) {
            return FSR3Native.Safe.getVersion();
        }
        return "Unknown";
    }

    public boolean isFrameGenerationSupported() {
        return FSR3Native.Safe.isFrameGenerationSupported();
    }

    public long getNativeContext() {
        contextLock.lock();
        try {
            return nativeContext;
        } finally {
            contextLock.unlock();
        }
    }

    public void cleanup() {
        contextLock.lock();
        try {
            if (initialized && nativeContext != 0) {
                FSR3Native.Safe.destroyFSR3Context(nativeContext);
                initialized = false;
                LOGGER.info("FSR3 context cleaned up");
            }
        } finally {
            contextLock.unlock();
        }
    }
}
