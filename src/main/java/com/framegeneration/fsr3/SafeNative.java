package com.framegeneration.fsr3;

/**
 * Safe wrapper around {@link FSR3Native} native methods.
 * <p>
 * Extracted from {@code FSR3Native.Safe} inner class. Each method wraps
 * the corresponding {@code FSR3Native} call with safe error handling —
 * catching {@link UnsatisfiedLinkError} (native library not loaded) and
 * general {@link Exception} (unexpected runtime errors), returning safe
 * defaults instead of propagating the exception.
 * </p>
 *
 * @see FSR3Native
 */
public final class SafeNative {

    private static final float[] EMPTY_STATS = new float[0];

    private SafeNative() {
        // utility class — prevent instantiation
    }

    /**
     * Get FSR3 statistics with safe error handling.
     * @param contextHandle FSR3 context handle
     * @return Statistics array or empty array on error
     */
    public static float[] getStats(long contextHandle) {
        try {
            if (contextHandle == 0) {
                FSR3Logger.warn("Safe.getStats: Invalid context handle (0)");
                return EMPTY_STATS;
            }
            // NOTE: call the 0-arg native directly. Routing through the
            // FSR3Native(handle)/ContextFacade/FSR3NativeCompat.Safe facades
            // loops back into this method (infinite recursion).
            float[] stats = FSR3Native.getStats();
            return stats != null ? stats : EMPTY_STATS;
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("Safe.getStats: Native method not found - {}", e.getMessage());
            return EMPTY_STATS;
        } catch (Exception e) {
            FSR3Logger.error("Safe.getStats(0x{}) failed: {}", Long.toHexString(contextHandle), e.getMessage());
            return EMPTY_STATS;
        }
    }

    /**
     * Get FSR3 statistics without context handle.
     * @return Statistics array or empty array on error
     */
    public static float[] getStats() {
        try {
            float[] stats = FSR3Native.getStats();
            return stats != null ? stats : EMPTY_STATS;
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("Safe.getStats: Native method not found - {}", e.getMessage());
            return EMPTY_STATS;
        } catch (Exception e) {
            FSR3Logger.error("Safe.getStats failed: {}", e.getMessage());
            return EMPTY_STATS;
        }
    }

    /**
     * Get jitter offset with safe error handling.
     * @param contextHandle FSR3 context handle
     * @param frameIndex Current frame index
     * @return Jitter offset array [x, y] or array of zeros on error
     */
    public static float[] getJitterOffset(long contextHandle, int frameIndex) {
        try {
            float[] result = new float[2];
            boolean success = FSR3Native.getJitterOffset(contextHandle, frameIndex, result);
            return success ? result : new float[]{0.0f, 0.0f};
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("Safe.getJitterOffset: Native method not found - {}", e.getMessage());
            return new float[]{0.0f, 0.0f};
        } catch (Exception e) {
            FSR3Logger.error("Safe.getJitterOffset failed: {}", e.getMessage());
            return new float[]{0.0f, 0.0f};
        }
    }

    /**
     * Get last error message with safe error handling.
     * @return Error message string or "Unknown error" on error
     */
    public static String getLastError() {
        try {
            String error = FSR3Native.getLastError();
            return error != null ? error : "Unknown error";
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("Safe.getLastError: Native method not found - {}", e.getMessage());
            return "Native library not loaded";
        } catch (Exception e) {
            FSR3Logger.error("Safe.getLastError failed: {}", e.getMessage());
            return "Error: " + e.getMessage();
        }
    }

    /**
     * Get FSR3 version string with safe error handling.
     * @return Version string or "Unknown" on error
     */
    public static String getVersion() {
        try {
            String version = FSR3Native.getVersion();
            return version != null ? version : "Unknown";
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("Safe.getVersion: Native method not found - {}", e.getMessage());
            return "Native library not loaded";
        } catch (Exception e) {
            FSR3Logger.error("Safe.getVersion failed: {}", e.getMessage());
            return "Error";
        }
    }

    /**
     * Check if native library is loaded with safe error handling.
     * @return true if loaded, false otherwise
     */
    public static boolean isLoaded() {
        try {
            return FSR3Native.isNativeLibraryLoaded();
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("Safe.isLoaded: Native library not found - {}", e.getMessage());
            return false;
        } catch (Exception e) {
            FSR3Logger.error("Safe.isLoaded failed: {}", e.getMessage());
            return false;
        }
    }

    /**
     * Check if FSR4 is supported with safe error handling.
     * @return true if supported, false otherwise
     */
    public static boolean isFSR4Supported() {
        try {
            return FSR3Native.isFSR4Supported();
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("Safe.isFSR4Supported: Native method not found");
            return false;
        } catch (Exception e) {
            FSR3Logger.error("Safe.isFSR4Supported failed: {}", e.getMessage());
            return false;
        }
    }

    /**
     * Check if frame generation is supported with safe error handling.
     * @return true if supported, false otherwise
     */
    public static boolean isFrameGenerationSupported() {
        try {
            return FSR3Native.isFrameGenerationSupported();
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("Safe.isFrameGenerationSupported: Native method not found");
            return false;
        } catch (Exception e) {
            FSR3Logger.error("Safe.isFrameGenerationSupported failed: {}", e.getMessage());
            return false;
        }
    }

    /**
     * Check if upscaling is supported with safe error handling.
     * @return true if supported, false otherwise
     */
    public static boolean isUpscaleSupported() {
        try {
            return FSR3Native.isUpscaleSupported();
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("Safe.isUpscaleSupported: Native method not found");
            return false;
        } catch (Exception e) {
            FSR3Logger.error("Safe.isUpscaleSupported failed: {}", e.getMessage());
            return false;
        }
    }

    /**
     * Dispatch FSR3 upscaling with safe error handling.
     * @param contextHandle FSR3 context handle
     * @param colorTexture Color texture handle
     * @param depthTexture Depth texture handle
     * @param motionTexture Motion vector texture handle
     * @param outputTexture Output texture handle
     * @return true if successful, false otherwise
     */
    public static boolean dispatchFSR3(long contextHandle, long colorTexture, long depthTexture,
                                      long motionTexture, long outputTexture) {
        try {
            if (contextHandle == 0 || colorTexture == 0 || outputTexture == 0) {
                FSR3Logger.warn("Safe.dispatchFSR3: Invalid parameters (ctx=0x{}, color=0x{}, output=0x{})",
                    Long.toHexString(contextHandle), Long.toHexString(colorTexture), Long.toHexString(outputTexture));
                return false;
            }
            return FSR3Native.dispatchFSR3(contextHandle, colorTexture, depthTexture, motionTexture, outputTexture);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("Safe.dispatchFSR3: Native method not found - {}", e.getMessage());
            return false;
        } catch (Exception e) {
            FSR3Logger.error("Safe.dispatchFSR3(0x{}) failed: {}", Long.toHexString(contextHandle), e.getMessage());
            return false;
        }
    }

    /**
     * Dispatch FSR3 upscaling with parameters with safe error handling.
     * @param colorTexture Color texture handle
     * @param depthTexture Depth texture handle
     * @param motionTexture Motion vector texture handle
     * @param outputTexture Output texture handle
     * @param jitterX Jitter X offset
     * @param jitterY Jitter Y offset
     * @param frameIndex Current frame index
     * @return true if successful, false otherwise
     */
    public static boolean dispatchUpscale(long colorTexture, long depthTexture, long motionTexture,
                                          long outputTexture, float jitterX, float jitterY, int frameIndex) {
        try {
            if (colorTexture == 0 || outputTexture == 0) {
                FSR3Logger.error("Safe.dispatchUpscale: Invalid handles (color=0x{}, output=0x{})",
                    Long.toHexString(colorTexture), Long.toHexString(outputTexture));
                return false;
            }
            return FSR3Native.dispatchUpscale(colorTexture, depthTexture, motionTexture,
                                             outputTexture, jitterX, jitterY, frameIndex);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("Safe.dispatchUpscale: Native method not found - {}", e.getMessage());
            return false;
        } catch (Exception e) {
            FSR3Logger.error("Safe.dispatchUpscale failed: {}", e.getMessage());
            return false;
        }
    }

    /**
     * Set sharpness with safe error handling.
     * @param contextHandle FSR3 context handle
     * @param sharpness Sharpness value (0.0 - 2.0)
     */
    public static void setSharpness(long contextHandle, float sharpness) {
        try {
            if (contextHandle == 0) {
                FSR3Logger.warn("Safe.setSharpness: Invalid context handle (0), ignoring");
                return;
            }
            FSR3Native.setSharpness(contextHandle, sharpness);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("Safe.setSharpness: Native method not found - {}", e.getMessage());
        } catch (Exception e) {
            FSR3Logger.error("Safe.setSharpness(0x{}, {}) failed: {}",
                Long.toHexString(contextHandle), sharpness, e.getMessage());
        }
    }

    /**
     * Reset history with safe error handling.
     */
    public static void resetHistory() {
        try {
            FSR3Native.resetHistory();
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("Safe.resetHistory: Native method not found");
        } catch (Exception e) {
            FSR3Logger.error("Safe.resetHistory failed: {}", e.getMessage());
        }
    }

    public static long[] initializeVulkanBackend() {
        try {
            long[] handles = FSR3Native.initializeVulkanBackend();
            return handles != null ? handles : new long[0];
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("Safe.initializeVulkanBackend: Native method not found - {}", e.getMessage());
            return new long[0];
        } catch (Exception e) {
            FSR3Logger.error("Safe.initializeVulkanBackend failed: {}", e.getMessage());
            return new long[0];
        }
    }

    public static long createFSR3Context(long vkInstance, long physicalDevice, long device,
                                          int renderWidth, int renderHeight,
                                          int displayWidth, int displayHeight,
                                          boolean frameGenEnabled) {
        try {
            if (device == 0 || physicalDevice == 0) {
                FSR3Logger.error("Safe.createFSR3Context: Invalid Vulkan handles");
                return 0;
            }
            return FSR3Native.createFSR3Context(vkInstance, physicalDevice, device,
                renderWidth, renderHeight, displayWidth, displayHeight, frameGenEnabled);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("Safe.createFSR3Context: Native method not found - {}", e.getMessage());
            return 0;
        } catch (Exception e) {
            FSR3Logger.error("Safe.createFSR3Context failed: {}", e.getMessage());
            return 0;
        }
    }

    public static void destroyFSR3Context(long contextHandle) {
        if (contextHandle == 0) {
            return;
        }
        try {
            FSR3Native.destroyFSR3Context(contextHandle);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("Safe.destroyFSR3Context: Native method not found - {}", e.getMessage());
        } catch (Exception e) {
            FSR3Logger.error("Safe.destroyFSR3Context(0x{}) failed: {}",
                Long.toHexString(contextHandle), e.getMessage());
        }
    }

    public static boolean dispatchFSR3WithReactive(long contextHandle, long colorTexture,
                                                    long depthTexture, long motionVectorTexture,
                                                    long reactiveMask, long outputTexture) {
        try {
            if (contextHandle == 0 || colorTexture == 0 || outputTexture == 0) {
                FSR3Logger.error("Safe.dispatchFSR3WithReactive: Invalid handles");
                return false;
            }
            return FSR3Native.dispatchFSR3WithReactive(contextHandle, colorTexture,
                depthTexture, motionVectorTexture, reactiveMask, outputTexture);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("Safe.dispatchFSR3WithReactive: Native method not found - {}", e.getMessage());
            return false;
        } catch (Exception e) {
            FSR3Logger.error("Safe.dispatchFSR3WithReactive failed: {}", e.getMessage());
            return false;
        }
    }

    public static boolean waitDeviceIdle(long device) {
        try {
            if (device == 0) {
                FSR3Logger.warn("Safe.waitDeviceIdle: Invalid device handle");
                return false;
            }
            return FSR3Native.waitDeviceIdle(device);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("Safe.waitDeviceIdle: Native method not found - {}", e.getMessage());
            return false;
        } catch (Exception e) {
            FSR3Logger.error("Safe.waitDeviceIdle failed: {}", e.getMessage());
            return false;
        }
    }

    public static boolean initializeSwapChain(long windowHandle, int width, int height, boolean vsync) {
        try {
            if (windowHandle == 0) {
                FSR3Logger.error("Safe.initializeSwapChain: Invalid window handle");
                return false;
            }
            if (width <= 0 || height <= 0) {
                FSR3Logger.error("Safe.initializeSwapChain: Invalid dimensions {}x{}", width, height);
                return false;
            }
            return FSR3Native.initializeSwapChain(windowHandle, width, height, vsync);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("Safe.initializeSwapChain: Native method not found - {}", e.getMessage());
            return false;
        } catch (Exception e) {
            FSR3Logger.error("Safe.initializeSwapChain failed: {}", e.getMessage());
            return false;
        }
    }

    public static boolean recreateSwapChainWithResult(int width, int height) {
        try {
            if (width <= 0 || height <= 0) {
                FSR3Logger.error("Safe.recreateSwapChainWithResult: Invalid dimensions {}x{}", width, height);
                return false;
            }
            return FSR3Native.recreateSwapChainWithResult(width, height);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("Safe.recreateSwapChainWithResult: Native method not found - {}", e.getMessage());
            return false;
        } catch (Exception e) {
            FSR3Logger.error("Safe.recreateSwapChainWithResult failed: {}", e.getMessage());
            return false;
        }
    }

    public static long importGLTexture(long contextHandle, int glTextureId, int width, int height,
                                        int format, long sharedHandle) {
        try {
            if (glTextureId == 0) {
                FSR3Logger.error("Safe.importGLTexture: Invalid GL texture ID");
                return 0;
            }
            if (width <= 0 || height <= 0) {
                FSR3Logger.error("Safe.importGLTexture: Invalid dimensions {}x{}", width, height);
                return 0;
            }
            return FSR3Native.importGLTexture(contextHandle, glTextureId, width, height, format, sharedHandle);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("Safe.importGLTexture: Native method not found - {}", e.getMessage());
            return 0;
        } catch (Exception e) {
            FSR3Logger.error("Safe.importGLTexture failed: {}", e.getMessage());
            return 0;
        }
    }
}
