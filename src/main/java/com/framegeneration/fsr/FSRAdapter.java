package com.framegeneration.fsr;

import java.nio.file.Path;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.SelfContainedNativeLoader;

/**
 * FSR Adapter - Java frontend for AMD FidelityFX SDK integration
 *
 * This class provides a Java interface to the official AMD FidelityFX SDK
 * that we've integrated directly into our codebase.
 *
 * Copyright (c) 2023 Advanced Micro Devices, Inc. All rights reserved.
 * Modified for Minecraft FSR integration by framegeneration project
 */
public class FSRAdapter implements AutoCloseable {

    private static final org.slf4j.Logger LOGGER = org.slf4j.LoggerFactory.getLogger(FSRAdapter.class);

    // Native pointer to C++ FSR adapter instance
    private long nativePtr;

    // FSR version enumeration
    public enum FSRVersion {
        FSR1(0),
        FSR2(1),
        FSR3(2),
        AUTO(3);

        private final int value;

        FSRVersion(int value) {
            this.value = value;
        }

        public int getValue() {
            return value;
        }
    }

    // FSR quality settings
    public enum FSRQuality {
        ULTRA_QUALITY(0),
        QUALITY(1),
        BALANCED(2),
        PERFORMANCE(3),
        CUSTOM(4);

        private final int value;

        FSRQuality(int value) {
            this.value = value;
        }

        public int getValue() {
            return value;
        }
    }

    // Configuration
    private FSRVersion version = FSRVersion.AUTO;
    private FSRQuality quality = FSRQuality.BALANCED;
    private float sharpness = 0.5f;
    private boolean initialized = false;

    // Event listeners
    private FSRAdapterListener listener;

    public interface FSRAdapterListener {
        void onError(String message);
        void onInfo(String message);
        void onFrameProcessed(float frameTimeMs);
    }

    private static volatile boolean nativeLibraryLoaded = false;
    private static final java.util.concurrent.atomic.AtomicBoolean libraryLoadAttempted = new java.util.concurrent.atomic.AtomicBoolean(false);

    static {
        tryLoadLibrary();
    }

    private static void tryLoadLibrary() {
        if (!libraryLoadAttempted.compareAndSet(false, true)) {
            return;
        }
        try {
            Path dllPath = SelfContainedNativeLoader.extractAndLoadLibrary(FSR3Constants.FSR_NATIVE_DLL);
            nativeLibraryLoaded = (dllPath != null);
        } catch (UnsatisfiedLinkError e) {
            nativeLibraryLoaded = false;
            LOGGER.warn("Failed to load native library {}: {}", FSR3Constants.FSR_NATIVE_DLL, e.getMessage());
        }
    }

    public FSRAdapter() {
        this.nativePtr = nativeCreate();
    }

    /**
     * Initialize the FSR adapter with specified settings
     */
    public boolean initialize(FSRVersion version, FSRQuality quality, float sharpness) {
        if (nativePtr == 0) {
            onError("Native adapter not created");
            return false;
        }

        this.version = version;
        this.quality = quality;
        this.sharpness = sharpness;

        boolean result = nativeInitialize(nativePtr, version.getValue(), quality.getValue(), sharpness);
        if (result) {
            initialized = true;
            onInfo("FSR adapter initialized successfully - Version: " + version + ", Quality: " + quality);
        } else {
            onError("Failed to initialize FSR adapter");
        }

        return result;
    }

    /**
     * Process a frame with FSR upscaling
     *
     * @param glInputTexture OpenGL texture ID for input (low resolution)
     * @param glOutputTexture OpenGL texture ID for output (high resolution)
     * @return true if processing was successful
     */
    public boolean processFrame(int glInputTexture, int glOutputTexture) {
        if (!initialized) {
            onError("FSR adapter not initialized");
            return false;
        }

        if (nativePtr == 0) {
            onError("Native adapter not available");
            return false;
        }

        return nativeProcessFrame(nativePtr, glInputTexture, glOutputTexture);
    }

    /**
     * Update FSR configuration
     */
    public boolean updateConfig(FSRVersion version, FSRQuality quality, float sharpness) {
        if (!initialized) {
            return false;
        }

        this.version = version;
        this.quality = quality;
        this.sharpness = sharpness;

        boolean result = nativeUpdateConfig(nativePtr, version.getValue(), quality.getValue(), sharpness);
        if (result) {
            onInfo("FSR configuration updated - Version: " + version + ", Quality: " + quality);
        }

        return result;
    }

    /**
     * Check if Vulkan is supported on this system
     */
    public static boolean checkVulkanSupport() {
        return nativeCheckVulkanSupport();
    }

    /**
     * Detect the best FSR version for current hardware
     */
    public static FSRVersion detectBestVersion() {
        int versionValue = nativeDetectBestVersion();
        for (FSRVersion version : FSRVersion.values()) {
            if (version.getValue() == versionValue) {
                return version;
            }
        }
        return FSRVersion.FSR1; // Fallback
    }

    /**
     * Get recommended quality setting for current hardware
     */
    public static FSRQuality getRecommendedQuality() {
        int qualityValue = nativeGetRecommendedQuality();
        for (FSRQuality quality : FSRQuality.values()) {
            if (quality.getValue() == qualityValue) {
                return quality;
            }
        }
        return FSRQuality.BALANCED; // Fallback
    }

    // Getters
    public boolean isInitialized() {
        return initialized && nativeIsInitialized(nativePtr);
    }

    public boolean isVulkanAvailable() {
        return nativeIsVulkanAvailable(nativePtr);
    }

    public float getLastFrameTime() {
        return nativeGetLastFrameTime(nativePtr);
    }

    public int getFrameCount() {
        return nativeGetFrameCount(nativePtr);
    }

    public FSRVersion getVersion() {
        return version;
    }

    public FSRQuality getQuality() {
        return quality;
    }

    public float getSharpness() {
        return sharpness;
    }

    // Event listener management
    public void setListener(FSRAdapterListener listener) {
        this.listener = listener;
    }

    // Cleanup
    public void destroy() {
        if (nativePtr != 0) {
            nativeDestroy(nativePtr);
            nativePtr = 0;
        }
        initialized = false;
    }

    @Override
    public void close() {
        destroy();
    }

    // MIGRATION NOTE: finalize() is deprecated for removal since Java 18 (JEP 421).
    // This class already implements AutoCloseable/close(), which is the preferred
    // cleanup mechanism. Callers should use try-with-resources or explicit close().
    // The finalize() method is retained as a safety net for leaked instances only.
    // Future cleanup: replace with java.lang.ref.Cleaner if a GC-triggered fallback
    // is still needed.
    @Deprecated(since = "9", forRemoval = true)
    @Override
    protected void finalize() throws Throwable {
        try {
            destroy();
        } finally {
            super.finalize();
        }
    }

    // Event callbacks (called from native code)
    private void onError(String message) {
        if (listener != null) {
            listener.onError(message);
        }
    }

    private void onInfo(String message) {
        if (listener != null) {
            listener.onInfo(message);
        }
    }

    private void onFrameProcessed(float frameTimeMs) {
        if (listener != null) {
            listener.onFrameProcessed(frameTimeMs);
        }
    }

    // Native methods
    private native long nativeCreate();
    private native void nativeDestroy(long nativePtr);
    private native boolean nativeInitialize(long nativePtr, int version, int quality, float sharpness);
    private native boolean nativeProcessFrame(long nativePtr, int glInputTexture, int glOutputTexture);
    private native boolean nativeUpdateConfig(long nativePtr, int version, int quality, float sharpness);
    private native boolean nativeIsInitialized(long nativePtr);
    private native boolean nativeIsVulkanAvailable(long nativePtr);
    private native float nativeGetLastFrameTime(long nativePtr);
    private native int nativeGetFrameCount(long nativePtr);

    private static native boolean nativeCheckVulkanSupport();
    private static native int nativeDetectBestVersion();
    private static native int nativeGetRecommendedQuality();
}
