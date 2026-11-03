package com.framegeneration.fsr3.nativeapi;

import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Native;

import java.util.concurrent.atomic.AtomicBoolean;

/**
 * Depth buffer system facade - extracted from FSR3Native.DepthFacade.
 * Maintains local state and delegates native calls to {@link FSR3Native}.
 *
 * <p>Native method declarations remain in {@code FSR3Native} for JNI naming compatibility.
 * This class only holds Java wrapper methods and state variables.</p>
 */
public final class NativeDepth {

    // State variables (migrated from DepthFacade)
    private final AtomicBoolean initialized = new AtomicBoolean(false);
    private volatile boolean depthInverted = false;
    private volatile boolean depthInfinite = false;
    private volatile float nearPlane = 0.1f;
    private volatile float farPlane = 1000.0f;
    private volatile boolean useReverseZ = false;

    public boolean initialize(int width, int height, boolean useReverseZParam) {
        if (width <= 0 || height <= 0) {
            FSR3Logger.error("[DepthFacade] Invalid dimensions: {}x{}", width, height);
            return false;
        }
        if (!initialized.compareAndSet(false, true)) {
            FSR3Logger.info("[DepthFacade] Already initialized");
            return true;
        }
        try {
            boolean result = FSR3Native.nativeInitializeDepthBufferSystem(width, height, useReverseZParam);
            if (result) {
                useReverseZ = useReverseZParam;
                FSR3Logger.info("[DepthFacade] Initialized: {}x{}, reverseZ={}", width, height, useReverseZParam);
            } else {
                initialized.set(false);
            }
            return result;
        } catch (UnsatisfiedLinkError | Exception e) {
            initialized.set(false);
            FSR3Logger.error("[DepthFacade] Failed to initialize", e);
            return false;
        }
    }

    public void cleanup() {
        if (!initialized.get()) {
            return;
        }
        try {
            FSR3Native.nativeCleanupDepthBufferSystem();
            initialized.set(false);
            FSR3Logger.info("[DepthFacade] Cleanup complete");
        } catch (UnsatisfiedLinkError | Exception e) {
            initialized.set(false);
            FSR3Logger.error("[DepthFacade] Cleanup failed", e);
        }
    }

    public synchronized void setDepthPlanes(float near, float far) {
        try {
            FSR3Native.nativeSetDepthPlanes(near, far);
            nearPlane = near;
            farPlane = far;
            FSR3Logger.debug("[DepthFacade] Depth planes set: near={}, far={}", near, far);
        } catch (UnsatisfiedLinkError | Exception e) {
            FSR3Logger.error("[DepthFacade] Failed to set depth planes", e);
        }
    }

    public synchronized void setDepthConfiguration(boolean depthInvertedParam, boolean depthInfiniteParam,
                                                   float nearPlaneParam, float farPlaneParam) {
        try {
            FSR3Native.nativeSetDepthConfiguration(depthInvertedParam, depthInfiniteParam, nearPlaneParam, farPlaneParam);
            depthInverted = depthInvertedParam;
            depthInfinite = depthInfiniteParam;
            nearPlane = nearPlaneParam;
            farPlane = farPlaneParam;
            FSR3Logger.debug("[DepthFacade] Depth configuration: inverted={}, infinite={}, near={}, far={}",
                depthInvertedParam, depthInfiniteParam, nearPlaneParam, farPlaneParam);
        } catch (UnsatisfiedLinkError | Exception e) {
            FSR3Logger.error("[DepthFacade] Failed to set depth configuration", e);
        }
    }

    public void setDepthVisualization(boolean enabled) {
        try {
            FSR3Native.nativeSetDepthVisualization(enabled);
            FSR3Logger.debug("[DepthFacade] Depth visualization: {}", enabled);
        } catch (UnsatisfiedLinkError | Exception e) {
            FSR3Logger.error("[DepthFacade] Failed to set depth visualization", e);
        }
    }

    public void storeFrameToHistory(long frameImage, int width, int height) {
        try {
            FSR3Native.nativeStoreFrameToHistory(frameImage, width, height);
        } catch (UnsatisfiedLinkError | Exception e) {
            FSR3Logger.error("[DepthFacade] Failed to store frame to history", e);
        }
    }

    public boolean isInitialized() {
        return initialized.get();
    }

    public boolean isDepthInverted() {
        return depthInverted;
    }

    public boolean isDepthInfinite() {
        return depthInfinite;
    }

    public float getNearPlane() {
        return nearPlane;
    }

    public float getFarPlane() {
        return farPlane;
    }
}
