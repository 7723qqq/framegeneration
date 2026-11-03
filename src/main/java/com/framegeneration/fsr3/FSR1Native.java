package com.framegeneration.fsr3;

import java.util.concurrent.atomic.AtomicBoolean;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

/**
 * @brief FSR1Native - native for framegeneration
 * @details Provides functionality for the FSR1Native module.
 */
public class FSR1Native {
    private static final Logger LOGGER = LoggerFactory.getLogger("FSR1Native");
    private static final AtomicBoolean libraryLoadAttempted = new AtomicBoolean(false);
    private static volatile boolean libraryLoaded = false;

    static {
        tryLoadLibrary();
    }

    private static void tryLoadLibrary() {
        if (!libraryLoadAttempted.compareAndSet(false, true)) {
            return;
        }
        if (SelfContainedNativeLoader.isNativeLoaded()) {
            libraryLoaded = true;
            LOGGER.info("FSR1 native methods available via main native library");
            return;
        }
        try {
            SelfContainedNativeLoader.loadNativeLibrary();
            if (SelfContainedNativeLoader.isNativeLoaded()) {
                libraryLoaded = true;
                LOGGER.info("FSR1 native library loaded via SelfContainedNativeLoader");
            } else {
                libraryLoaded = false;
                LOGGER.warn("FSR1 native library not available: SelfContainedNativeLoader failed - {}",
                    SelfContainedNativeLoader.getFailureReason());
            }
        } catch (Exception e) {
            libraryLoaded = false;
            LOGGER.warn("FSR1 native library load failed: {}", e.getMessage());
        }
    }

    public static boolean isLibraryLoaded() {
        return libraryLoaded;
    }

    public static native boolean nativeInitialize(
        int renderWidth, int renderHeight,
        int outputWidth, int outputHeight,
        float sharpness
    );

    public static native void nativeCleanup();

    public static native boolean nativeUpscaleBilinear(
        long inputTexture, long outputTexture,
        int srcWidth, int srcHeight,
        int dstWidth, int dstHeight
    );

    public static native boolean nativeCopyTexture(
        long inputTexture, long outputTexture,
        int width, int height
    );

    public static native boolean nativeUpscaleFSR1(
        long inputTexture, long outputTexture,
        int srcWidth, int srcHeight,
        int dstWidth, int dstHeight,
        float sharpness
    );

    public static native boolean nativeUpscaleOpenGL(
        long inputTexture, long outputTexture,
        int srcWidth, int srcHeight,
        int dstWidth, int dstHeight,
        float sharpness
    );

    public static native boolean nativeCopyTextureOpenGL(
        long inputTexture, long outputTexture,
        int width, int height
    );

    public static native void nativeCleanupOpenGL();

    public static boolean initialize(
            int renderWidth, int renderHeight,
            int outputWidth, int outputHeight,
            float sharpness) {
        if (renderWidth <= 0 || renderHeight <= 0 || outputWidth <= 0 || outputHeight <= 0) {
            LOGGER.error("Invalid dimensions: {}x{} -> {}x{}", renderWidth, renderHeight, outputWidth, outputHeight);
            return false;
        }
        try {
            return nativeInitialize(renderWidth, renderHeight, outputWidth, outputHeight, sharpness);
        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("Native call failed: {}", e.getMessage());
            return false;
        }
    }

    public static void cleanup() {
        try {
            nativeCleanup();
        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("Native cleanup failed: {}", e.getMessage());
        }
    }

    public static boolean upscaleBilinear(
            long inputTexture, long outputTexture,
            int srcWidth, int srcHeight,
            int dstWidth, int dstHeight) {
        if (inputTexture == 0 || outputTexture == 0) {
            LOGGER.error("Invalid texture handles: input={}, output={}", inputTexture, outputTexture);
            return false;
        }
        if (srcWidth <= 0 || srcHeight <= 0 || dstWidth <= 0 || dstHeight <= 0) {
            LOGGER.error("Invalid dimensions: src={}x{}, dst={}x{}", srcWidth, srcHeight, dstWidth, dstHeight);
            return false;
        }
        try {
            return nativeUpscaleBilinear(inputTexture, outputTexture,
                    srcWidth, srcHeight, dstWidth, dstHeight);
        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("Native upscaleBilinear failed: {}", e.getMessage());
            return false;
        }
    }

    public static boolean copyTexture(
            long inputTexture, long outputTexture,
            int width, int height) {
        if (inputTexture == 0 || outputTexture == 0) {
            LOGGER.error("Invalid texture handles: input={}, output={}", inputTexture, outputTexture);
            return false;
        }
        if (width <= 0 || height <= 0) {
            LOGGER.error("Invalid dimensions: {}x{}", width, height);
            return false;
        }
        try {
            return nativeCopyTexture(inputTexture, outputTexture, width, height);
        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("Native copyTexture failed: {}", e.getMessage());
            return false;
        }
    }

    public static boolean upscaleFSR1(
            long inputTexture, long outputTexture,
            int srcWidth, int srcHeight,
            int dstWidth, int dstHeight,
            float sharpness) {
        if (inputTexture == 0 || outputTexture == 0) {
            LOGGER.error("Invalid texture handles: input={}, output={}", inputTexture, outputTexture);
            return false;
        }
        if (srcWidth <= 0 || srcHeight <= 0 || dstWidth <= 0 || dstHeight <= 0) {
            LOGGER.error("Invalid dimensions: src={}x{}, dst={}x{}", srcWidth, srcHeight, dstWidth, dstHeight);
            return false;
        }
        try {
            return nativeUpscaleFSR1(inputTexture, outputTexture,
                    srcWidth, srcHeight, dstWidth, dstHeight, sharpness);
        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("Native upscaleFSR1 failed: {}", e.getMessage());
            return false;
        }
    }

    public static boolean upscaleOpenGL(
            long inputTexture, long outputTexture,
            int srcWidth, int srcHeight,
            int dstWidth, int dstHeight,
            float sharpness) {
        if (inputTexture == 0 || outputTexture == 0) {
            LOGGER.error("Invalid texture handles: input={}, output={}", inputTexture, outputTexture);
            return false;
        }
        if (srcWidth <= 0 || srcHeight <= 0 || dstWidth <= 0 || dstHeight <= 0) {
            LOGGER.error("Invalid dimensions: src={}x{}, dst={}x{}", srcWidth, srcHeight, dstWidth, dstHeight);
            return false;
        }
        try {
            return nativeUpscaleOpenGL(inputTexture, outputTexture,
                    srcWidth, srcHeight, dstWidth, dstHeight, sharpness);
        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("Native upscaleOpenGL failed: {}", e.getMessage());
            return false;
        }
    }

    public static boolean copyTextureOpenGL(
            long inputTexture, long outputTexture,
            int width, int height) {
        if (inputTexture == 0 || outputTexture == 0) {
            LOGGER.error("Invalid texture handles: input={}, output={}", inputTexture, outputTexture);
            return false;
        }
        if (width <= 0 || height <= 0) {
            LOGGER.error("Invalid dimensions: {}x{}", width, height);
            return false;
        }
        try {
            return nativeCopyTextureOpenGL(inputTexture, outputTexture, width, height);
        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("Native copyTextureOpenGL failed: {}", e.getMessage());
            return false;
        }
    }

    public static void cleanupOpenGL() {
        try {
            nativeCleanupOpenGL();
        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("Native cleanupOpenGL failed: {}", e.getMessage());
        }
    }
}
