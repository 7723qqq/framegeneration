package com.framegeneration.fsr3;

import com.framegeneration.fsr3.backend.VulkanBackend;
import com.framegeneration.fsr3.official.FSR3OfficialFrameGen;

/**
 * Compatibility shim for deprecated FSR3Native methods extracted from
 * {@link FSR3Native}. All methods here were previously declared in FSR3Native
 * as deprecated legacy convenience methods that delegate to Facade classes.
 *
 * <p>Callers should migrate to the appropriate Facade class directly:
 * {@link FSR3Native.BackendFacade}, {@link FSR3Native.ContextFacade},
 * {@link FSR3Native.FrameGenFacade}, {@link FSR3Native.UpscaleFacade},
 * {@link FSR3Native.UIFacade}, {@link FSR3Native.DebugFacade},
 * {@link FSR3Native.DepthFacade}, {@link FSR3Native.FSR4Facade},
 * {@link FSR3Native.GLFacade}, {@link FSR3Native.SyncFacade},
 * {@link FSR3Native.MatrixFacade}, {@link FSR3Native.ResourceFacade}.
 *
 * <p>These shims will be removed in a future version.
 */
public final class FSR3NativeCompat {

    private FSR3NativeCompat() {
        // utility class — prevent instantiation
    }

    // ==================== Standalone deprecated methods ====================

    /**
     * Set sharpness for FSR3 (backward compatibility - uses context handle 0).
     * @param contextHandle FSR3 context handle
     * @param sharpness Sharpness value (0.0 - 2.0)
     * @deprecated Use {@link #setSharpness(float)} instead
     */
    @Deprecated
    public static void setSharpness(long contextHandle, float sharpness) {
        FSR3Native.setSharpnessForContext(contextHandle, sharpness);
    }

    // =============================================================================
    // DEPRECATED: Legacy convenience methods - kept for backward compatibility
    // All methods below delegate to Facade classes. Use Facade classes directly instead.
    // Will be removed in future versions.
    // 88 methods with external callers; 4 removed (no callers) on 2026-06-02.
    // =============================================================================

    @Deprecated(since = "2.0", forRemoval = true)
    public static String getBackendName() {
        return FSR3Native.BackendFacade.getBackendName();
    }

    @Deprecated(since = "2.0", forRemoval = true)
    public static boolean isVulkanBackendInitialized() {
        return VulkanBackend.isInitialized();
    }

    public static boolean isVulkanGLSharingSupported() {
        return FSR3Native.BackendFacade.isGLSharingSupported();
    }

    public static boolean checkDeviceExtensionSupport(String extensionName) {
        return FSR3Native.BackendFacade.checkExtensionSupport(extensionName);
    }

    public static void waitForGPUIdle() {
        FSR3Native.BackendFacade.waitForGPUIdle();
    }

    public static void deviceWaitIdle() {
        FSR3Native.BackendFacade.waitForGPUIdle();
    }

    public static long getCurrentCommandBuffer() {
        return FSR3Native.BackendFacade.getCurrentCommandBuffer();
    }

    public static long nativeGetCurrentCommandBuffer() {
        return FSR3Native.BackendFacade.getCurrentCommandBuffer();
    }

    public static byte[] compileGlslToSpirv(String source, int stage) {
        return FSR3Native.BackendFacade.compileGlslToSpirv(source, stage);
    }

    public static long createShaderModule(java.nio.ByteBuffer spirvCode, int codeSize, int stage) {
        return FSR3Native.BackendFacade.createShaderModule(spirvCode, stage, 0);
    }

    public static void destroyShaderModule(long nativeHandle) {
        FSR3Native.BackendFacade.destroyShaderModule(nativeHandle);
    }

    public static boolean presentGLTextureToScreenWithResult(int glTexture, int width, int height) {
        return FSR3Native.presentGLTextureToScreen(glTexture, width, height);
    }

    public static void setHDRMode(boolean enabled) {
        FSR3Logger.debug("[FSR3NativeCompat] setHDRMode: {}", enabled);
        try {
            FSR3Native.nativeSetHDRMode(enabled);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("[FSR3NativeCompat] setHDRMode: Native method not available - {}", e.getMessage());
        }
    }

    public static String getLastLoadedPath() {
        return SelfContainedNativeLoader.getLastLoadedPath();
    }

    public static void clearReactiveMask() {
        FSR3Native.UpscaleFacade.clearReactiveMask();
    }

    public static void clearUIBuffer() {
        FSR3Native.UIFacade.clearBuffer();
    }

    public static String getPerformanceStats() {
        return FSR3Native.DebugFacade.getPerformanceStats();
    }

    public static void setAutoDetectTransparency(boolean enabled) {
        FSR3Logger.debug("[FSR3NativeCompat] setAutoDetectTransparency: {}", enabled);
        try {
            FSR3Native.nativeSetAutoDetectTransparency(enabled);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("[FSR3NativeCompat] setAutoDetectTransparency: Native method not available - {}", e.getMessage());
        }
    }

    public static boolean initializeFSR2HistorySystem(int width, int height) {
        return FSR3Native.nativeInitializeFSR2HistorySystem(width, height);
    }

    public static boolean initializeUIComposite(int width, int height) {
        return FSR3Native.UIFacade.initialize(width, height);
    }

    public static void setUIOpacity(float opacity) {
        FSR3Native.UIFacade.setOpacity(opacity);
    }

    public static void setUseAlphaBlend(boolean enabled) {
        FSR3Native.UIFacade.setUseAlphaBlend(enabled);
    }

    public static boolean initializeFrameGeneration(int renderWidth, int renderHeight, int displayWidth, int displayHeight) {
        return FSR3Native.FrameGenFacade.initialize(renderWidth, renderHeight, displayWidth, displayHeight);
    }

    public static void setInterpolationRatio(int ratio) {
        FSR3Native.FrameGenFacade.setInterpolationRatio(ratio);
    }

    public static boolean initializeDebugVisualization(int width, int height) {
        return FSR3Native.DebugFacade.initialize(width, height);
    }

    public static String getFallbackReason() {
        return FSR3Native.FrameGenFacade.getFallbackReason();
    }

    public static boolean initializeFSR4System() {
        return FSR3Native.FSR4Facade.initializeSystem();
    }

    public static void cleanupFSR4System() {
        FSR3Native.FSR4Facade.cleanupSystem();
    }

    public static int getCurrentFSRVersion() {
        try {
            FSRHardwareManager mgr = FSRHardwareManager.getInstance();
            if (mgr == null) {
                FSR3Logger.warn("[FSR3NativeCompat] getCurrentFSRVersion: Hardware manager not available, defaulting to 3");
                return 3;
            }
            FSRHardwareManager.GPUInfo info = mgr.getPrimaryGPU();
            if (info != null && info.recommendedVersion != null) {
                return info.recommendedVersion.ordinal();
            }
        } catch (Exception e) {
            FSR3Logger.warn("[FSR3NativeCompat] getCurrentFSRVersion: Failed to query hardware, defaulting to 3");
        }
        return 3;
    }

    public static boolean isFallbackActive() {
        return FSR3Native.FrameGenFacade.isFallbackActive();
    }

    public static boolean isFP8Supported() {
        try {
            FSRHardwareManager mgr = FSRHardwareManager.getInstance();
            if (mgr == null) {
                FSR3Logger.warn("[FSR3NativeCompat] isFP8Supported: Hardware manager not available");
                return false;
            }
            FSRHardwareManager.GPUInfo info = mgr.getPrimaryGPU();
            if (info == null) {
                FSR3Logger.warn("[FSR3NativeCompat] isFP8Supported: Failed to get GPU info");
                return false;
            }
            boolean supported = info.supportsFP8;
            FSR3Logger.info("[FSR3NativeCompat] isFP8Supported: {} (vendor={}, device=0x{})",
                    supported, info.vendor, Integer.toHexString(info.deviceId));
            return supported;
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("[FSR3NativeCompat] isFP8Supported: Native method error - {}", e.getMessage());
            return false;
        } catch (Exception e) {
            FSR3Logger.warn("[FSR3NativeCompat] isFP8Supported: Error - {}", e.getMessage());
            return false;
        }
    }

    public static void setMotionVectorVisualization(boolean enabled) {
        FSR3Native.DebugFacade.setMotionVectorVisualization(enabled);
    }

    public static void setDepthVisualization(boolean enabled) {
        FSR3Native.DebugFacade.setDepthVisualization(enabled);
    }

    public static void setReactiveMaskVisualization(boolean enabled) {
        FSR3Native.DebugFacade.setReactiveMaskVisualization(enabled);
    }

    public static void setPerformanceOverlay(boolean enabled) {
        FSR3Native.DebugFacade.setPerformanceOverlay(enabled);
    }

    public static void setDebugMode(boolean enabled) {
        FSR3Native.DebugFacade.setDebugMode(enabled);
    }

    public static void setFSR3Debug(boolean enabled) {
        FSR3Native.DebugFacade.setFSR3Debug(enabled);
    }

    public static boolean initializeDepthBufferSystem(int width, int height, boolean useReverseZ) {
        return FSR3Native.DepthFacade.initialize(width, height, useReverseZ);
    }

    public static void cleanupDepthBufferSystem() {
        FSR3Native.DepthFacade.cleanup();
    }

    public static void setDepthPlanes(float near, float far) {
        FSR3Native.DepthFacade.setDepthPlanes(near, far);
    }

    public static void setDepthConfigurationNative(boolean depthInverted, boolean depthInfinite, float nearPlane, float farPlane) {
        FSR3Native.DepthFacade.setDepthConfiguration(depthInverted, depthInfinite, nearPlane, farPlane);
    }

    public static void storeFrameToHistory(long frameImage, int width, int height) {
        FSR3Native.DepthFacade.storeFrameToHistory(frameImage, width, height);
    }

    public static boolean initializeFrameGenerationSimple(int width, int height) {
        return FSR3Native.FrameGenFacade.initializeSimple(width, height) > 0;
    }

    public static void cleanupFrameGeneration() {
        FSR3Native.FrameGenFacade.cleanup();
    }

    @Deprecated(since = "2.0", forRemoval = true)
    public static void setFrameGeneration(boolean enabled) {
        FSR3Native.setFrameGenerationEnabled(enabled);
    }

    /**
     * Delegates to {@link FSR3Native#isFrameGenerationSupported()}.
     * @deprecated Use {@link FSR3Native.FrameGenFacade} instead.
     */
    @Deprecated(since = "2.0", forRemoval = true)
    public static boolean isFrameGenerationSupported() {
        return FSR3Native.isFrameGenerationSupported();
    }

    /**
     * Delegates to {@link FSR3Native#isUpscaleSupported()}.
     * @deprecated Use {@link FSR3Native.UpscaleFacade} instead.
     */
    @Deprecated(since = "2.0", forRemoval = true)
    public static boolean isUpscaleSupported() {
        return FSR3Native.isUpscaleSupported();
    }

    public static long generateFrame(long currFrame, long prevFrame, long depthFrame) {
        return FSR3Native.FrameGenFacade.generateFrame(currFrame, prevFrame, depthFrame);
    }

    public static int generateInterpolatedFrame(int currentColorTexture, int previousColorTexture, int outputTexture, int width, int height, int frameIndex, float blendFactor) {
        return FSR3Native.nativeGenerateInterpolatedFrame(currentColorTexture, previousColorTexture, outputTexture, width, height, frameIndex, blendFactor);
    }

    public static long generateInterpolatedFrame(int colorTex1, int colorTex2, int outputTex, int width, int height) {
        if (width <= 0 || height <= 0 || colorTex1 == 0 || colorTex2 == 0 || outputTex == 0) {
            FSR3Logger.warn("[FSR3NativeCompat] generateInterpolatedFrame: invalid parameters, returning -1");
            return -1;
        }
        return FSR3Native.nativeGenerateInterpolatedFrame(colorTex1, colorTex2, outputTex, width, height, 0, 0.5f);
    }

    public static long generateInterpolatedFrame(int colorTex1, int colorTex2, int outputTex) {
        if (colorTex1 == 0 || colorTex2 == 0 || outputTex == 0) {
            FSR3Logger.warn("[FSR3NativeCompat] generateInterpolatedFrame: missing textures, returning -1");
            return -1;
        }
        return FSR3Native.nativeGenerateInterpolatedFrame(colorTex1, colorTex2, outputTex, 0, 0, 0, 0.5f);
    }

    public static long generateInterpolatedFrameWithSize(int colorTex1, int colorTex2, int outputTex, int width, int height, int frameIndex) {
        return FSR3Native.nativeGenerateInterpolatedFrame(colorTex1, colorTex2, outputTex, width, height, frameIndex, 0.5f);
    }

    public static void beginFrameGenTiming() {
        FSR3Native.FrameGenFacade.beginTiming();
    }

    public static void endFrameGenTiming() {
        FSR3Native.FrameGenFacade.endTiming();
    }

    public static float[] getFrameGenStats() {
        return FSR3Native.FrameGenFacade.getStats();
    }

    public static String getFSR3Version() {
        return FSR3Native.ContextFacade.getVersion();
    }

    @Deprecated(since = "2.0", forRemoval = true)
    public static void setResolution(int context, int renderWidth, int renderHeight, int displayWidth, int displayHeight) {
        FSR3Native.ContextFacade.updateResolution(renderWidth, renderHeight, displayWidth, displayHeight);
    }

    public static void cleanupDebugVisualization() {
        FSR3Native.DebugFacade.cleanup();
    }

    public static void cleanupUIComposite() {
        FSR3Native.UIFacade.cleanup();
    }

    public static void cleanupFSR2HistorySystem() {
        FSR3Native.UpscaleFacade.cleanupHistorySystem();
    }

    public static void cleanupFSR3HistorySystem() {
        FSR3Native.UpscaleFacade.cleanupHistorySystem();
    }

    public static void cleanupReactiveMaskSystem() {
        FSR3Native.UpscaleFacade.cleanupReactiveMask();
    }

    public static boolean initializeReactiveMaskSystem(int width, int height) {
        return FSR3Native.UpscaleFacade.initializeReactiveMask(width, height);
    }

    @Deprecated(since = "2.0", forRemoval = true)
    public static boolean isInitialized() {
        return FSR3Native.nativeIsInitialized();
    }

    @Deprecated(since = "2.0", forRemoval = true)
    public static void shutdownFSR3(long handle) {
        if (handle == 0) {
            FSR3Logger.warn("[FSR3NativeCompat] shutdownFSR3 called with null handle");
            return;
        }
        FSR3Native.destroyFSR3Context(handle);
    }

    public static void beginFSR3Timing() {
        FSR3Native.beginFrameTiming();
    }

    public static void endFSR3Timing() {
        FSR3Native.endFrameTiming();
    }

    public static void beginUITiming() {
        FSR3Native.UIFacade.beginTiming();
    }

    public static void endUITiming() {
        FSR3Native.UIFacade.endTiming();
    }

    public static boolean compositeUI(long sceneImage, long outputImage, int width, int height) {
        return FSR3Native.UIFacade.composite(sceneImage, outputImage, width, height);
    }

    public static boolean executeFSR4AIUpscale(long colorTexture, long outputTexture,
                                               int srcWidth, int srcHeight, int dstWidth, int dstHeight) {
        return FSR3Native.FSR4Facade.executeAIUpscale(colorTexture, outputTexture, srcWidth, srcHeight, dstWidth, dstHeight);
    }

    public static boolean executeFSR4AIUpscale(long colorTexture, long outputTexture,
                                               int srcWidth, int srcHeight, int dstWidth, int dstHeight,
                                               boolean enableEdgeEnhancement, boolean enableColorCorrection) {
        return FSR3Native.nativeExecuteFSR4AIUpscale(colorTexture, outputTexture,
            srcWidth, srcHeight, dstWidth, dstHeight,
            enableEdgeEnhancement, enableColorCorrection);
    }

    public static boolean executeFSR4AIUpscaleWithPipeline(long pipeline, long colorTexture,
                                                           int width, int height, int format, int mode) {
        if (pipeline == 0 || colorTexture == 0) {
            FSR3Logger.error("[FSR3NativeCompat] executeFSR4AIUpscaleWithPipeline called with null handles");
            return false;
        }
        if (width <= 0 || height <= 0) {
            FSR3Logger.error("[FSR3NativeCompat] executeFSR4AIUpscaleWithPipeline called with invalid dimensions");
            return false;
        }
        return FSR3Native.nativeExecuteFSR4AIUpscaleWithPipeline(pipeline, colorTexture, width, height, format, mode);
    }

    public static boolean dispatchLightweightNN(long pipeline, long colorTexture, long outputTexture,
                                                boolean enableEdgeEnhancement, boolean enableColorCorrection) {
        return FSR3Native.dispatchLightweightNN(pipeline, colorTexture, outputTexture,
            enableEdgeEnhancement, enableColorCorrection);
    }

    @Deprecated(since = "2.0", forRemoval = true)
    public static long initialize(int renderWidth, int renderHeight, int displayWidth, int displayHeight,
                                  boolean enableFrameGeneration) {
        return initialize(renderWidth, renderHeight, displayWidth, displayHeight, enableFrameGeneration, false);
    }

    @Deprecated(since = "2.0", forRemoval = true)
    public static long initialize(int renderWidth, int renderHeight, int displayWidth, int displayHeight,
                                  boolean enableFrameGeneration, boolean enableDebug) {
        if (renderWidth <= 0 || renderHeight <= 0 || displayWidth <= 0 || displayHeight <= 0) {
            FSR3Logger.error("[FSR3NativeCompat] initialize called with invalid dimensions");
            return 0;
        }

        if (!FSR3Native.BackendFacade.initialize()) {
            FSR3Logger.error("[FSR3NativeCompat] Failed to initialize Vulkan backend");
            return 0;
        }

        long device = FSR3Native.BackendFacade.getDevice();
        long physicalDevice = FSR3Native.BackendFacade.getPhysicalDevice();

        if (device == 0 || physicalDevice == 0) {
            FSR3Logger.error("[FSR3NativeCompat] Failed to get Vulkan device handles");
            return 0;
        }

        // P1-3: Initialize FFX SDK optical flow + frame interpolation contexts
        FSR3OfficialFrameGen frameGen = FSR3OfficialFrameGen.getInstance();
        if (!frameGen.isInitialized() && enableFrameGeneration) {
            FSR3Logger.info("[FSR3NativeCompat] Initializing FFX SDK OF+FI contexts: {}x{} -> {}x{}",
                renderWidth, renderHeight, displayWidth, displayHeight);
            long cmdBuf = FSR3Native.BackendFacade.getCurrentCommandBuffer();
            FSR3Native.nativeOfficialSetVkState(device, physicalDevice, cmdBuf);
            boolean fgInit = frameGen.initialize(renderWidth, renderHeight, displayWidth, displayHeight);
            if (fgInit) {
                FSR3Logger.info("[FSR3NativeCompat] FFX SDK OF+FI initialized successfully");
            } else {
                FSR3Logger.warn("[FSR3NativeCompat] FFX SDK OF+FI init failed — frame interpolation unavailable");
            }
        }

        return FSR3Native.ContextFacade.createContext(0, physicalDevice, device,
                                                       renderWidth, renderHeight,
                                                       displayWidth, displayHeight,
                                                       enableFrameGeneration);
    }

    public static float getSharpness() {
        return FSR3Native.ContextFacade.getSharpness();
    }

    public static void registerGLMemoryObject(int glMemoryObject) {
        FSR3Native.ResourceFacade.registerGLMemoryObject(glMemoryObject);
    }

    public static void registerGLSemaphore(int glSemaphore) {
        FSR3Native.ResourceFacade.registerGLSemaphore(glSemaphore);
    }

    public static boolean importSemaphoreWin32Handle(int glSemaphore, long vkSemaphoreHandle) {
        return FSR3Native.ResourceFacade.importSemaphoreWin32Handle(glSemaphore, vkSemaphoreHandle);
    }

    public static long getVulkanSharedImageHandle(long imageId) {
        if (imageId == 0) {
            return 0;
        }
        try {
            return FSR3Native.nativeGetVulkanSharedImageHandle(imageId);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("[FSR3NativeCompat] nativeGetVulkanSharedImageHandle not available, returning imageId as handle");
            return imageId;
        }
    }

    public static boolean presentGLTextureToScreen(int glTexture, int width, int height) {
        return FSR3Native.GLFacade.presentToScreenWithResult(glTexture, width, height);
    }

    @Deprecated(since = "2.0", forRemoval = true)
    public static boolean isFSR4Available() {
        return FSR3Native.FSR4Facade.isAvailable();
    }

    public static boolean[] getSupportedFSRVersions() {
        try {
            FSRHardwareManager mgr = FSRHardwareManager.getInstance();
            if (mgr == null) {
                FSR3Logger.warn("[FSR3NativeCompat] getSupportedFSRVersions: FSRHardwareManager not available");
                return new boolean[]{true, true, true, FSR3Native.FSR4Facade.isSupported()};
            }
            FSRHardwareManager.GPUInfo info = mgr.getPrimaryGPU();
            if (info != null) {
                return new boolean[]{info.recommendedFSR1, info.recommendedFSR2, info.recommendedFSR3, info.recommendedFSR4};
            }
        } catch (Exception e) {
            FSR3Logger.warn("[FSR3NativeCompat] getSupportedFSRVersions: Failed to query hardware");
        }
        // Fallback: assume FSR1/2/3 supported, check FSR4
        return new boolean[]{true, true, true, FSR3Native.FSR4Facade.isSupported()};
    }

    @Deprecated(since = "2.0", forRemoval = true)
    public static boolean upscale(long inputTexture, long depthTexture, long motionTexture, long outputTexture, float jitterX, float jitterY, float sharpness) {
        return FSR3Native.UpscaleFacade.upscale(inputTexture, depthTexture, motionTexture, outputTexture, jitterX, jitterY, sharpness);
    }

    @Deprecated(since = "2.0", forRemoval = true)
    public static long getVulkanImageHandle(long image) {
        return FSR3Native.ResourceFacade.getVulkanImageHandle(image);
    }

    public static boolean dispatchFSR3ZeroCopyWithSemaphoresEx(long colorTex, long depthTex, long motionTex, long outputTex, float jitterX, float jitterY, float sharpness, float deltaTime, boolean reset, long waitSem, long signalSem) {
        return FSR3Native.nativeDispatchFSR3ZeroCopyWithSemaphores(colorTex, depthTex, motionTex, outputTex, jitterX, jitterY, sharpness, deltaTime, reset, waitSem, signalSem);
    }

    public static boolean dispatchFSR3UpscaleWithParams(long colorTexture, long outputTexture, int srcWidth, int srcHeight, int dstWidth, int dstHeight) {
        return FSR3Native.UpscaleFacade.dispatch(0, colorTexture, 0, 0, outputTexture);
    }

    public static boolean dispatchFSR3UpscaleCompleteWithMatrices(long colorTexture, long depthTexture, long motionTexture, long outputTexture, int srcWidth, int srcHeight, int dstWidth, int dstHeight, float jitterX, float jitterY, java.nio.FloatBuffer viewMatrix, java.nio.FloatBuffer projMatrix, java.nio.FloatBuffer prevViewMatrix, java.nio.FloatBuffer prevProjMatrix) {
        if (viewMatrix != null) {
            FSR3Native.MatrixFacade.setCurrentViewMatrix(viewMatrix);
        }
        if (projMatrix != null) {
            FSR3Native.MatrixFacade.setCurrentProjectionMatrix(projMatrix);
        }
        if (prevViewMatrix != null) {
            FSR3Native.MatrixFacade.setPreviousViewMatrix(prevViewMatrix);
        }
        if (prevProjMatrix != null) {
            FSR3Native.MatrixFacade.setPreviousProjectionMatrix(prevProjMatrix);
        }
        return FSR3Native.UpscaleFacade.upscale(colorTexture, depthTexture, motionTexture, outputTexture, jitterX, jitterY, 0.8f);
    }

    public static boolean dispatchFSR3UpscaleComplete() {
        try {
            if (!FSR3Native.ContextFacade.isContextInitialized()) {
                FSR3Logger.warn("[FSR3NativeCompat] dispatchFSR3UpscaleComplete: Context not initialized");
                return false;
            }
            // Wait for the GPU to complete the upscale operation
            return FSR3Native.SyncFacade.waitDeviceIdle();
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("[FSR3NativeCompat] dispatchFSR3UpscaleComplete: Native method error - {}", e.getMessage());
            return false;
        } catch (Exception e) {
            FSR3Logger.warn("[FSR3NativeCompat] dispatchFSR3UpscaleComplete: Error - {}", e.getMessage());
            return false;
        }
    }

    public static boolean dispatchFSR3Upscale(long colorTex, long depthTex, long motionTex, long outputTex) {
        return FSR3Native.UpscaleFacade.upscale(colorTex, depthTex, motionTex, outputTex, 0.0f, 0.0f, 0.8f);
    }

    public static void setFSR3SharpnessZeroCopy(float sharpness) {
        FSR3Native.UpscaleFacade.setSharpnessZeroCopy(sharpness);
    }

    // ==================== Safe inner class (deprecated) ====================

    /**
     * Delegation stubs — all logic lives in {@link SafeNative}.
     * @deprecated Call {@link SafeNative} directly instead. This inner
     *             class is kept for binary compatibility with callers that
     *             have not yet migrated.
     */
    @Deprecated
    public static final class Safe {

        private Safe() {
            // utility class — prevent instantiation
        }

        public static float[] getStats(long contextHandle) {
            return SafeNative.getStats(contextHandle);
        }

        public static float[] getStats() {
            return SafeNative.getStats();
        }

        public static float[] getJitterOffset(long contextHandle, int frameIndex) {
            return SafeNative.getJitterOffset(contextHandle, frameIndex);
        }

        public static String getLastError() {
            return SafeNative.getLastError();
        }

        public static String getVersion() {
            return SafeNative.getVersion();
        }

        public static boolean isLoaded() {
            return SafeNative.isLoaded();
        }

        public static boolean isFSR4Supported() {
            return SafeNative.isFSR4Supported();
        }

        public static boolean isFrameGenerationSupported() {
            return SafeNative.isFrameGenerationSupported();
        }

        public static boolean isUpscaleSupported() {
            return SafeNative.isUpscaleSupported();
        }

        public static boolean dispatchFSR3(long contextHandle, long colorTexture, long depthTexture,
                                           long motionTexture, long outputTexture) {
            return SafeNative.dispatchFSR3(contextHandle, colorTexture, depthTexture, motionTexture, outputTexture);
        }

        public static boolean dispatchUpscale(long colorTexture, long depthTexture, long motionTexture,
                                              long outputTexture, float jitterX, float jitterY, int frameIndex) {
            return SafeNative.dispatchUpscale(colorTexture, depthTexture, motionTexture,
                outputTexture, jitterX, jitterY, frameIndex);
        }

        public static void setSharpness(long contextHandle, float sharpness) {
            SafeNative.setSharpness(contextHandle, sharpness);
        }

        public static void resetHistory() {
            SafeNative.resetHistory();
        }

        public static long[] initializeVulkanBackend() {
            return SafeNative.initializeVulkanBackend();
        }

        public static long createFSR3Context(long vkInstance, long physicalDevice, long device,
                                              int renderWidth, int renderHeight,
                                              int displayWidth, int displayHeight,
                                              boolean frameGenEnabled) {
            return SafeNative.createFSR3Context(vkInstance, physicalDevice, device,
                renderWidth, renderHeight, displayWidth, displayHeight, frameGenEnabled);
        }

        public static void destroyFSR3Context(long contextHandle) {
            SafeNative.destroyFSR3Context(contextHandle);
        }

        public static boolean dispatchFSR3WithReactive(long contextHandle, long colorTexture,
                                                        long depthTexture, long motionVectorTexture,
                                                        long reactiveMask, long outputTexture) {
            return SafeNative.dispatchFSR3WithReactive(contextHandle, colorTexture,
                depthTexture, motionVectorTexture, reactiveMask, outputTexture);
        }

        public static boolean waitDeviceIdle(long device) {
            return SafeNative.waitDeviceIdle(device);
        }

        public static boolean initializeSwapChain(long windowHandle, int width, int height, boolean vsync) {
            return SafeNative.initializeSwapChain(windowHandle, width, height, vsync);
        }

        public static boolean recreateSwapChainWithResult(int width, int height) {
            return SafeNative.recreateSwapChainWithResult(width, height);
        }

        public static long importGLTexture(long contextHandle, int glTextureId, int width, int height,
                                            int format, long sharedHandle) {
            return SafeNative.importGLTexture(contextHandle, glTextureId, width, height, format, sharedHandle);
        }
    }
}
