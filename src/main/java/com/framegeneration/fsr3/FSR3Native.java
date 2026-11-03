package com.framegeneration.fsr3;

import com.framegeneration.fsr3.backend.VulkanBackend;
import com.framegeneration.fsr3.context.FSR3ContextManager;
import com.framegeneration.fsr3.debug.DebugVisualization;
import com.framegeneration.fsr3.framegen.FrameGenerator;
import com.framegeneration.fsr3.fsr4.FSR4Pipeline;
import com.framegeneration.fsr3.ui.UICompositor;
import com.framegeneration.fsr3.upscale.UpscaleManager;
import com.framegeneration.fsr3.nativeapi.*;

import java.nio.ByteBuffer;
import java.nio.FloatBuffer;
import java.util.concurrent.atomic.AtomicBoolean;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import org.jetbrains.annotations.Nullable;
import org.jetbrains.annotations.NotNull;
import org.jetbrains.annotations.Contract;

public class FSR3Native {

    private static final Logger LOGGER = LogManager.getLogger(FSR3Native.class);

    private static volatile boolean isNativeLoaded = false;

    static {
        try {
            if (SelfContainedNativeLoader.loadNativeLibrary()) {
                isNativeLoaded = true;
                FSR3Manager.setNativeLibraryLoaded(true);
                FSR3Logger.info("[FSR3Native] Native library loaded successfully");
            } else {
                isNativeLoaded = false;
                FSR3Manager.setNativeLibraryLoaded(false);
                FSR3Logger.error("[FSR3Native] Failed to load native library: {}",
                    SelfContainedNativeLoader.getFailureReason());
            }
        } catch (UnsatisfiedLinkError e) {
            isNativeLoaded = false;
            FSR3Manager.setNativeLibraryLoaded(false);
            FSR3Logger.error("[FSR3Native] Failed to load native library: {}", e.getMessage());
        }
    }

    public static boolean isNativeLibraryLoaded() {
        return isNativeLoaded;
    }

    // ==================== Vulkan Backend ====================

    /**
     * Initialize Vulkan backend with device handles.
     * @return [devicePtr, physicalDevicePtr] or empty array on failure
     */
    public static native long[] initializeVulkanBackend();

    /**
     * Shutdown all native resources.
     */
    public static native void shutdown();

    public static native void cleanupVulkanBackend();

    /**
     * Wait for Vulkan device to finish all pending operations.
     * Should be called before destroying Vulkan resources.
     * @param device The Vulkan device handle
     * @return true if successful
     */
    public static native boolean waitDeviceIdle(long device);

    // ==================== Context Management ====================

    public static native long createFSR3Context(long vkInstance, long physicalDevice, long device,
                                                int renderWidth, int renderHeight,
                                                int displayWidth, int displayHeight,
                                                boolean frameGenEnabled);

    public static native void destroyFSR3Context(long contextHandle);

    // ==================== Frame Generation Dispatch ====================

    public static native boolean dispatchFSR3(long contextHandle, long colorTexture,
                                              long depthTexture, long motionVectorTexture,
                                              long outputTexture);

    /**
     * Dispatch FSR3 upscaling with zero-copy.
     * @param colorTexture Color texture handle
     * @param depthTexture Depth texture handle
     * @param motionTexture Motion vector texture handle
     * @param outputTexture Output texture handle
     * @param jitterX Jitter offset X
     * @param jitterY Jitter offset Y
     * @param frameIndex Current frame index
     * @return true if dispatch succeeded
     */
    public static native boolean dispatchUpscale(long colorTexture, long depthTexture,
                                                  long motionTexture, long outputTexture,
                                                  float jitterX, float jitterY, int frameIndex);

    public static native void resetHistory();

    public static native void cleanup();

    /**
     * P1-01 Fix: cleanupFSR3Native() was a redundant delegation to cleanup().
     * Marked deprecated; callers should use {@link #cleanup()} directly.
     *
     * @deprecated Use {@link #cleanup()} instead — this method performs identical native cleanup.
     */
    @Deprecated
    public static void cleanupFSR3Native() {
        cleanup();
    }

    public static native boolean dispatchFSR3WithReactive(long contextHandle, long colorTexture,
                                                          long depthTexture, long motionVectorTexture,
                                                          long reactiveMask, long outputTexture);

    public static native void updateFSR3Context(long contextHandle, int frameIndex, float jitterX, float jitterY);

    public static native void updateFSR3ContextDimensions(int renderWidth, int renderHeight, int displayWidth, int displayHeight);

    /**
     * Update FSR3 context dimensions with handle (wrapper for compatibility).
     * 
     * @note Single-context architecture: Minecraft uses one global FSR3 context.
     *       The handle parameter is reserved for future multi-context support
     *       but currently maps to the global context managed internally.
     * 
     * @param handle FSR3 context handle (maps to global context)
     * @param renderWidth Render width
     * @param renderHeight Render height
     * @param displayWidth Display width
     * @param displayHeight Display height
     */
    public static void updateFSR3ContextDimensions(long handle, int renderWidth, int renderHeight, int displayWidth, int displayHeight) {
        LOGGER.debug("updateFSR3ContextDimensions: handle={} -> global context, {}x{} -> {}x{}", 
                     handle, renderWidth, renderHeight, displayWidth, displayHeight);
        updateFSR3ContextDimensions(renderWidth, renderHeight, displayWidth, displayHeight);
    }

    public static native boolean getJitterOffset(long contextHandle, int frameIndex, float[] outXY);

    /**
     * Set sharpness for FSR3.
     * @param contextHandle FSR3 context handle (0 for global)
     * @param sharpness Sharpness value (0.0 - 2.0, where 0 is max sharpening)
     */
    public static native void setSharpnessForContext(long contextHandle, float sharpness);

    /**
     * Set global sharpness for FSR3 (uses context handle 0).
     * @param sharpness Sharpness value (0.0 - 2.0, where 0 is max sharpening)
     */
    public static void setSharpness(float sharpness) {
        setSharpnessForContext(0L, sharpness);
    }

    /**
     * Set sharpness for FSR3 (backward compatibility - uses context handle 0).
     * @param sharpness Sharpness value (0.0 - 2.0)
     * @deprecated Use {@link FSR3NativeCompat#setSharpness(long, float)} instead
     */
    @Deprecated
    public static void setSharpness(long contextHandle, float sharpness) {
        FSR3NativeCompat.setSharpness(contextHandle, sharpness);
    }

    public static native float getSharpness(long contextHandle);

    // ==================== Global Settings ====================

    public static native void setFSRVersion(int version);

    // P1-01 Fix: Set the directory where native code searches for .spv shader files.
    // Java extracts shaders from the JAR to a temp directory and passes the path here.
    public static native void setShaderResourcePath(String path);

    public static native void setMVPMatrices(float[] viewMatrix, float[] projMatrix);

    public static native void setPreviousMVPMatrices(float[] viewMatrix, float[] projMatrix);

    public static native float[] getStats();

    public static float[] getStats(long contextHandle) {
        return ContextFacade.getStats(contextHandle);
    }

    public static native String getLastError();

    public static native String getVersion();

    public static native void setRenderScale(float scale);

    // ==================== Feature Support Checks ====================

    public static native boolean isFSR4Supported();

    // ==================== SwapChain Management ====================

    public static native long getWindowHandle();

    public static native boolean initializeSwapChain(long windowHandle, int width, int height, boolean vsync);

    public static native void recreateSwapChain(int width, int height);

    public static native boolean recreateSwapChainWithResult(int width, int height);

    public static native void destroySwapChain();

    public static native void setPresentMode(boolean enabled);

    // ==================== Vulkan Shared Semaphore ====================

    public static native long createVulkanSharedSemaphore();

    public static native void destroyVulkanSharedSemaphore(long semaphore);

    public static native long getVulkanSharedSemaphoreHandle(long semaphore);

    // ==================== Timeline Semaphore Sync ====================

    public static native void signalSemaphore(long value, int texture);

    public static native boolean waitSemaphore(long value, int texture, long timeoutNs);

    public static native long getSemaphoreValueSync();


    public static native int getGLTimelineSemaphoreInt();

    public static native long getGLTimelineSemaphore();

    public static native long getVkTimelineSemaphoreHandle();

    // ==================== Frame Timing ====================

    public static native void beginFrameTiming();

    public static native void endFrameTiming();

    // ==================== Frame Sync ====================

    public static native boolean initializeFrameSync(int renderW, int renderH, int displayW, int displayH);

    public static native void cleanupFrameSync();

    public static native boolean dispatchFSRWithSync(long colorTex, long depthTex, int width, int height,
                                                      int displayW, int displayH, long waitSem, long signalSem);

    // ==================== Vulkan Memory Management ====================

    public static native long nativeAllocateVulkanMemory(long size, int memoryTypeIndex);

    public static native long nativeCreateVulkanImage(int width, int height, int format, int usage, int[] outMemoryTypeIndex);

    public static native void nativeFreeVulkanMemory(long memoryHandle);

    public static native void nativeDestroyVulkanImage(long imageHandle);

    public static native boolean nativeBindImageMemory(long imageHandle, long memoryHandle, long offset);

    // ==================== Command Buffer & Context ====================

    public static native float nativeGetRenderScale();

    static native int nativeGenerateInterpolatedFrame(int colorTex1, int colorTex2, int outputTex, int width, int height, int frameIndex, float blendFactor);


    public static native void nativeDestroyContext();


    public static native void nativeClearReactiveMask();

    public static native void nativeClearUIBuffer();

    public static native void nativeCleanupDepthBufferSystem();

    public static native void nativeCleanupReactiveMaskSystem();

    public static native void nativeCleanupFSR2HistorySystem();

    public static native void nativeCleanupUIComposite();

    public static native void nativeCleanupFSR4System();

    public static native float[] nativeGetStats();

    // ==================== Depth Buffer System ====================

    // ==================== Reactive Mask System ====================

    public static native void setReactiveMaskThresholds(float high, float low);

    // ==================== Motion Vectors ====================

    public static native boolean generateMotionVectors(int width, int height, float[] vertices, int vertexCount, long[] outTexture);

    // ==================== GL/Vulkan Interop ====================

    /**
     * Import a GL texture into Vulkan via the context.
     * @param contextHandle FSR3 context handle (0 for global)
     * @param glTextureId OpenGL texture ID
     * @param width Texture width
     * @param height Texture height
     * @param format Vulkan format integer (e.g. VK_FORMAT_R8G8B8A8_UNORM = 37)
     * @param sharedHandle Win32 handle of the GL texture's exported memory (0 to create image without memory import)
     * @return VkImage handle as jlong, or 0 on failure
     */
    public static native long importGLTexture(long contextHandle, int glTextureId, int width, int height, int format, long sharedHandle);

    /**
     * Import a GL texture into Vulkan without a shared memory handle.
     * Creates a VkImage with external memory create info but does not import memory.
     * @param contextHandle FSR3 context handle (0 for global)
     * @param glTextureId OpenGL texture ID
     * @param width Texture width
     * @param height Texture height
     * @param format Vulkan format integer
     * @return VkImage handle as jlong, or 0 on failure
     */
    public static long importGLTexture(long contextHandle, int glTextureId, int width, int height, int format) {
        return importGLTexture(contextHandle, glTextureId, width, height, format, 0L);
    }

    /**
     * Release a texture associated with a specific FSR3 context.
     * This two-parameter version releases the texture from the given context's resource tracking,
     * allowing the context to properly deregister the texture before destruction.
     * Use this when you have an explicit context handle and need context-aware cleanup.
     *
     * @param contextHandle FSR3 context handle (0 for global)
     * @param texturePtr    Vulkan texture handle to release
     */
    public static native void releaseTexture(long contextHandle, long texturePtr);

    public static native long createVulkanSharedImage(int width, int height, int format, int usage);

    public static native void destroyVulkanSharedImage(long image);

    // ==================== Zero-Copy FSR3 ====================

    public static native boolean initializeFSR3ZeroCopy(int renderW, int renderH, int displayW, int displayH);

    public static native boolean dispatchFSR3ZeroCopy(long colorTex, long depthTex, long motionTex, long outputTex, float jitterX, float jitterY, float sharpness, float deltaTime, boolean reset);

    public static native void cleanupFSR3ZeroCopy();

    /**
     * Returns the native-owned zero-copy input GL texture created by
     * {@link #initializeFSR3ZeroCopy}. The Java layer must adopt this texture
     * (render into it) instead of creating a parallel shared image.
     *
     * @return GL texture id, or 0 when zero-copy is not initialized
     */
    public static native int getZeroCopyInputGLTexture();

    /**
     * Returns the native-owned zero-copy output GL texture. Present this
     * texture after dispatch (GPU ordering is enforced internally).
     *
     * @return GL texture id, or 0 when zero-copy is not initialized
     */
    public static native int getZeroCopyOutputGLTexture();

    /**
     * Returns the native-owned zero-copy input VkImage backing
     * {@link #getZeroCopyInputGLTexture}.
     *
     * @return VkImage handle, or 0 when zero-copy is not initialized
     */
    public static native long getZeroCopyInputVkImage();

    /**
     * Returns the native-owned zero-copy output VkImage backing
     * {@link #getZeroCopyOutputGLTexture}.
     *
     * @return VkImage handle, or 0 when zero-copy is not initialized
     */
    public static native long getZeroCopyOutputVkImage();

    // ==================== FSR4 ====================

    public static native boolean initializeFSR4(int width, int height, boolean useVulkan);

    public static native void cleanupFSR4();

    public static native long dispatchFSR4Pipeline(long pipeline, long colorTex, long outputTex);

    public static native long createLightweightNNPipeline(int srcWidth, int srcHeight, int dstWidth, int dstHeight);

    public static native boolean dispatchLightweightNN(long pipeline, long colorTexture, long outputTexture);

    /**
     * Dispatch lightweight NN pipeline with edge enhancement and color correction flags.
     * @param pipeline Pipeline handle
     * @param colorTexture Color texture handle
     * @param outputTexture Output texture handle
     * @param enableEdgeEnhancement Enable edge enhancement
     * @param enableColorCorrection Enable color correction
     * @return true if dispatch succeeded
     */
    public static native boolean dispatchLightweightNN(long pipeline, long colorTexture, long outputTexture,
                                                       boolean enableEdgeEnhancement, boolean enableColorCorrection);

    public static native void destroyLightweightNNPipeline(long pipeline);

    public static native long blendFSR4Outputs(long colorTexture, long outputTexture, float blendFactor);

    public static native boolean blendFSR4OutputsBoolean(long colorTexture, long outputTexture, float blendFactor);

    // ==================== Minimal JNI Complete Methods ====================


    public static native boolean nativeStoreFrameToHistory(long frameImage, int width, int height);






    public static native boolean nativeCheckFSR4Availability();

    public static native boolean nativeExecuteFSR4AIUpscale(long colorTexture, long outputTexture,
                                                            int srcWidth, int srcHeight, int dstWidth, int dstHeight);

    /**
     * Execute FSR4 AI upscale with edge enhancement and color correction flags.
     * @param colorTexture Color texture handle
     * @param outputTexture Output texture handle
     * @param srcWidth Source width
     * @param srcHeight Source height
     * @param dstWidth Destination width
     * @param dstHeight Destination height
     * @param enableEdgeEnhancement Enable edge enhancement
     * @param enableColorCorrection Enable color correction
     * @return true if upscale succeeded
     */
    public static native boolean nativeExecuteFSR4AIUpscale(long colorTexture, long outputTexture,
                                                            int srcWidth, int srcHeight, int dstWidth, int dstHeight,
                                                            boolean enableEdgeEnhancement, boolean enableColorCorrection);



    public static native FrameTimingStats nativeGetFrameTimingStats();


    public static native void nativeSetMotionVectorVisualization(boolean enable);

    public static native void nativeSetReactiveMaskVisualization(boolean enable);

    public static native void nativeSetDepthVisualization(boolean enable);

    public static native void nativeSetPerformanceOverlay(boolean enable);

    public static native void nativeCleanupFrameGeneration();

    public static native void nativeCleanupDebugVisualization();


    public static native boolean nativeIsFSR3Initialized();


    // ==================== JNI Init Bridge ====================

    public static native void nativeInit(long vulkanDevice, long physicalDevice);




    // ==================== Zero Copy Interop Extended ====================





    public static native long getVkTimelineSemaphore();


    public static native long getSemaphoreValue();



    public static native boolean isZeroCopyInitialized();

    // ==================== FSR3 Context Full ====================

    public static native long nativeCreateFSR3ContextFull(long vkDevice, long vkPhysicalDevice, long vkQueue,
                                                          int queueFamilyIndex, int renderWidth, int renderHeight,
                                                          int displayWidth, int displayHeight, float sharpness,
                                                          boolean enableFrameGeneration);

    public static native void nativeDestroyFSR3ContextFull(long context);

    public static native boolean nativeDispatchFSR3Full(long context, long colorImage, long depthImage,
                                                        long motionVectorImage, long reactiveMaskImage, long outputImage,
                                                        float jitterX, float jitterY, float deltaTime, boolean reset);

    // ==================== Shared Resources ====================


    public static native long nativeGetDilatedDepthResource(long context);

    public static native long nativeGetDilatedMotionVectorsResource(long context);


    // ==================== Command Manager ====================








    // ==================== Profiler ====================







    // ==================== Vulkan Image ====================

    public static native long nativeCreateVulkanImage(long device, long physicalDevice, int width, int height, int format, int usage);

    public static native void nativeDestroyVulkanImage(long device, long image);



    // ==================== FSR3 SDK Info ====================






    public static native String nativeGetLastError();








    // ==================== FSR3 JNI Bridge Methods ====================

    public static native String nativeGetBackendName();

    public static native String nativeGetFSR3Version();


    public static native long nativeInitialize(int renderWidth, int renderHeight, int displayWidth, int displayHeight, boolean enableFrameGeneration, boolean enableDebug);

    public static native void nativeCleanup();

    public static native void nativeShutdown();

    public static native long nativeCreateContext(int renderWidth, int renderHeight, int displayWidth, int displayHeight, boolean enableFrameGeneration, boolean enableDebug);

    public static native void nativeDestroyFSR3Context(long context);

    public static native void nativeSetSharpness(long context, float sharpness);

    public static native float[] nativeComputeJitterOffset();

    public static native boolean nativeDispatchUpscale(long context, long colorImage, long depthImage, long motionVectorImage, long reactiveMaskImage, long outputImage, float jitterX, float jitterY, float sharpness, float deltaTime, boolean reset);

    public static native boolean nativeUpscale(long inputColor, long inputDepth, long inputMotionVectors, long outputColor, float jitterX, float jitterY, float sharpness);

    public static native boolean nativeGenerateFrame(long currentFrame, long previousFrame, long outputFrame);

    public static native long nativeImportGLTexture(int glTextureId, int width, int height, int format);






    public static native long nativeCreateVulkanSharedImage(int width, int height, int format, int usage);

    public static native long nativeGetVulkanSharedImageHandle(long imageId);

    public static native long nativeGetVulkanSharedImageSize(long imageId);

    public static native void nativeDestroyVulkanSharedImage(long imageId);

    public static native long nativeGetVulkanImageHandle(long imageId);

    public static native long nativeGetVulkanImageViewHandle(long imageId);

    public static native void nativeRegisterGLMemoryObject(int glMemoryObject);

    public static native void nativeRegisterGLSemaphore(int glSemaphore);

    public static native boolean nativeImportSemaphoreWin32Handle(int glSemaphore, long win32Handle);

    public static native boolean[] nativeGetSupportedFSRVersions();


    public static native void nativeSetDebugMode(boolean enable);

    public static native void nativeWaitForGPU();

    public static native long nativeGetWindowHandle();

    public static native boolean nativeIsVulkanGLSharingSupported();

    public static native boolean nativeInitializeSwapChain(long windowHandle, int width, int height, boolean vsync);

    public static native boolean nativeRecreateSwapChain(int width, int height);

    public static native void nativeCleanupSwapChain();

    public static native long nativeCreateVulkanTimelineSemaphore();

    public static native void nativeDestroyVulkanTimelineSemaphore(long semaphore);

    public static native void nativeSignalVulkanTimelineSemaphore(long semaphore, long value);

    public static native void nativeWaitVulkanTimelineSemaphore(long semaphore, long value, long timeoutNanos);

    public static native long nativeGetVulkanTimelineSemaphoreValue(long semaphore);

    public static native long nativeCreateVulkanBinarySemaphore();

    public static native void nativeDestroyVulkanBinarySemaphore(long semaphore);

    public static native boolean nativeExportGLSemaphore(int glSemaphore);


    public static native boolean nativePresentGLTextureToScreen(int glTextureId, int width, int height);




    public static native boolean nativeSetPresentMode(boolean vsync);

    public static native boolean nativeIsVSyncEnabledNative();

    public static native void nativeSetHDRMode(boolean enabled);

    public static native void nativeSetAutoDetectTransparency(boolean enabled);

    public static native long nativeCreateShaderModule(byte[] spirvCode, int codeSize, int stage);

    public static native void nativeDestroyShaderModule(long shaderModule);

    public static native byte[] nativeCompileGlslToSpirv(String glslSource, int stage);

    // ==================== System Initialization ====================

    public static native boolean nativeInitializeDepthBufferSystem(int width, int height, boolean invertedDepth);

    public static native void nativeSetDepthPlanes(float near, float far);

    public static native void nativeSetDepthConfiguration(boolean depthInverted, boolean depthInfinite, float nearPlane, float farPlane);

    public static native boolean nativeInitializeReactiveMaskSystem(int width, int height);

    public static native boolean nativeInitializeFSR2HistorySystem(int width, int height);

    public static native boolean nativeInitializeUIComposite(int width, int height);

    public static native boolean nativeInitializeFrameGeneration(int renderWidth, int renderHeight, int displayWidth, int displayHeight);

    public static native boolean nativeInitializeDebugVisualization(int width, int height);

    public static native boolean nativeInitializeFSR4System();

    public static native boolean nativeInitializeOfficialFrameGeneration(long vkDevice, long vkPhysicalDevice, long vkQueue, int queueFamilyIndex, int renderWidth, int renderHeight, int displayWidth, int displayHeight, boolean enableAsync, boolean depthInverted, boolean hdrEnabled, boolean debugEnabled);



    public static native void nativeSetFSR3SharpnessZeroCopy(float sharpness);

    // ==================== Frame Generation ====================

    public static native boolean nativeCompositeUI(long sceneImage, long outputImage, int width, int height);

    public static native int[] nativeDetectHardware();

    public static native float[] nativeGetFrameGenStats();

    // ==================== GL Fence ====================

    public static native long nativeCreateGLFence(boolean signaled);

    public static native void nativeDestroyGLFence(long fenceHandle);

    public static native boolean nativeWaitForGLFence(long fenceHandle, long timeoutNanos);



    // ==================== Official Frame Generation ====================

    public static native void nativeOfficialSetVkState(long device, long physicalDevice, long commandBuffer);

    public static native boolean nativeOpticalFlowCreate(int renderWidth, int renderHeight);

    public static native void nativeOpticalFlowDestroy();

    public static native boolean nativeComputeOpticalFlowOfficial(long commandBuffer, long currentColorView, boolean reset);

    public static native boolean nativeFrameInterpolationCreate(int renderWidth, int renderHeight,
        int displayWidth, int displayHeight, boolean depthInverted, boolean hdrEnabled);

    public static native void nativeFrameInterpolationDestroy();

    public static native boolean nativePrepareFrameForInterpolation(long colorImage, long depthImage, long motionVectorImage);

    public static native boolean nativeDispatchFrameInterpolationOfficial(long commandBuffer,
        long currentBackBufferView, long hudlessColorView, long outputImageView,
        float frameTimeDelta, long frameId, boolean reset,
        float cameraNear, float cameraFar, float cameraFov);

    public static native long nativeGetOpticalFlowVectorImage();

    public static native long nativeGetOpticalFlowSCDImage();

    public static native long nativeGetDilatedDepthImage();

    public static native long nativeGetDilatedMotionVectorsImage();

    /**
     * P0 FIX: Set dilated resource handles in the FSR3 SDK frame interpolation layer.
     * Must be called BEFORE nativeDispatchFrameInterpolationOfficial().
     * @param dilatedDepthImage Vulkan image handle of dilated depth buffer
     * @param dilatedMotionImage Vulkan image handle of dilated motion vector buffer
     */
    public static native void nativeSetDilatedResources(long dilatedDepthImage, long dilatedMotionImage);

    public static native long nativeGetDisocclusionMaskImage();

    public static native boolean nativeIsOpticalFlowInitialized();

    public static native boolean nativeIsFrameInterpolationInitialized();

    public static native boolean nativeIsOfficialFrameGenerationInitialized();

    public static native void nativeCleanupOfficialFrameGeneration();

    /**
     * Returns the context-manager backend handles so Java layers can target
     * the same device the zero-copy pipeline runs on.
     *
     * @return [device, physicalDevice, queue, queueFamilyIndex], zeros when down
     */
    public static native long[] getVulkanBackendHandles();

    /**
     * Returns the official frame-interpolation manager's own output view.
     * Pair it only with its own output image (see present/feed below);
     * pairing it with any other image is undefined behavior.
     *
     * @return VkImageView handle, or 0 when frame interpolation is not initialized
     */
    public static native long nativeGetFrameInterpolationOutputView();

    /**
     * Copies a display-size RGBA8 image into the frame-interpolation
     * manager's current-frame slot before dispatch.
     *
     * @param srcVkImage display-size source image (the upscaled frame)
     * @return true when the feed copy completed
     */
    public static native boolean nativeFeedFrameInterpolationInput(long srcVkImage);

    /**
     * Copies the interpolated frame out of the manager into a display-size
     * RGBA8 image. Leaves the destination SHADER_READ_ONLY (same final
     * layout the upscale dispatch produces) for the GL present path.
     *
     * @param dstVkImage display-size destination image (the shared output)
     * @return true when the present copy completed
     */
    public static native boolean nativePresentFrameInterpolationOutput(long dstVkImage);

    // ==================== Zero Copy Dispatch ====================

    public static native boolean nativeDispatchFSR3ZeroCopy(long colorTexture, long depthTexture, long motionTexture, long outputTexture, float jitterX, float jitterY, float sharpness, float deltaTime, boolean reset);

    public static native boolean nativeDispatchFSR3ZeroCopyWithSemaphores(long colorTexture, long depthTexture, long motionTexture, long outputTexture, float jitterX, float jitterY, float sharpness, float deltaTime, boolean reset, long waitSemaphore, long signalSemaphore);

    static native boolean nativeExecuteFSR4AIUpscaleWithPipeline(long pipeline, long colorTexture,
                                                                 int width, int height, int format, int mode);

    public static native void nativeSetPreviousMVPMatrices(float[] prevViewMatrix, float[] prevProjMatrix);

    public static native long importGLTexture(int glTextureId, int width, int height);

    public static long importGLTexture(int glTextureId, int width, int height, int format) {
        return importGLTexture(0L, glTextureId, width, height, format, 0L);
    }

    /**
     * Release a texture from the global (singleton) FSR3 context.
     * This single-parameter version operates on the global context only,
     * without any context-specific resource tracking.
     * Use this when operating in single-context mode (typical Minecraft scenario)
     * or when you don't have an explicit context handle.
     *
     * @param textureHandle Vulkan texture handle to release
     */
    public static native void releaseTexture(long textureHandle);

    public static native void nativeSetDepthConfigurationNative(float nearPlane, float farPlane, boolean inverted);







    public static native float[] getJitterOffset(float frameIndex);

    private static final AtomicBoolean libraryLoadChecked = new AtomicBoolean(false);

    public static boolean checkNativeLibraryLoaded() {
        if (libraryLoadChecked.get()) {
            return isNativeLibraryLoaded();
        }
        synchronized (FSR3Native.class) {
            if (libraryLoadChecked.get()) {
                return isNativeLibraryLoaded();
            }
            try {
                boolean loaded = isNativeLibraryLoaded();
                libraryLoadChecked.set(true);
                if (loaded) {
                    FSR3Logger.info("[FSR3Native] Native library verified as loaded");
                } else {
                    FSR3Logger.warn("[FSR3Native] Native library not loaded");
                }
                return loaded;
            } catch (Exception e) {
                FSR3Logger.error("[FSR3Native] Error checking native library: {}", e.getMessage());
                libraryLoadChecked.set(true);
                return false;
            }
        }
    }

    public static boolean[] getSupportedVersions() {
        try {
            boolean fsr1 = true;
            boolean fsr2 = Safe.isUpscaleSupported();
            boolean fsr3 = Safe.isFrameGenerationSupported();
            boolean fsr4 = Safe.isFSR4Supported();
            FSR3Logger.debug("[FSR3Native] Versions - FSR1: {}, FSR2: {}, FSR3: {}, FSR4: {}", fsr1, fsr2, fsr3, fsr4);
            return new boolean[]{fsr1, fsr2, fsr3, fsr4};
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[FSR3Native] Native library not available for version check: {}", e.getMessage());
            return new boolean[]{true, false, false, false};
        } catch (Exception e) {
            FSR3Logger.error("[FSR3Native] Error checking versions: {}", e.getMessage());
            return new boolean[]{true, false, false, false};
        }
    }

    public static String getSafeVersion() {
        try {
            String version = getVersion();
            if (version != null && !version.isEmpty()) {
                return version;
            }
            FSR3Logger.warn("[FSR3Native] Version returned empty");
            return "Unknown";
        } catch (Exception e) {
            FSR3Logger.error("[FSR3Native] Error getting version: {}", e.getMessage());
            return "Unknown";
        }
    }

    @Nullable
    public static String getLastErrorSafe() {
        try {
            return getLastError();
        } catch (Exception e) {
            FSR3Logger.error("[FSR3Native] Error getting last error: {}", e.getMessage());
            return null;
        }
    }

    @NotNull
    public static float[] getStatsSafe(long contextHandle) {
        try {
            float[] stats = getStats(contextHandle);
            return stats != null ? stats : new float[0];
        } catch (Exception e) {
            FSR3Logger.error("[FSR3Native] Error getting stats: {}", e.getMessage());
            return new float[0];
        }
    }

    @NotNull
    public static float[] getStatsSafe() {
        try {
            float[] stats = getStats();
            return stats != null ? stats : new float[0];
        } catch (Exception e) {
            FSR3Logger.error("[FSR3Native] Error getting stats: {}", e.getMessage());
            return new float[0];
        }
    }

    @NotNull
    public static float[] getJitterOffsetSafe(long contextHandle, int frameIndex) {
        try {
            float[] outXY = new float[2];
            if (getJitterOffset(contextHandle, frameIndex, outXY)) {
                return outXY;
            }
            return new float[]{0.0f, 0.0f};
        } catch (Exception e) {
            FSR3Logger.error("[FSR3Native] Error getting jitter offset: {}", e.getMessage());
            return new float[]{0.0f, 0.0f};
        }
    }

    public static boolean getSafeFSR4Available() {
        try {
            return isFSR4Supported();
        } catch (Exception e) {
            FSR3Logger.error("[FSR3Native] Error checking FSR4: {}", e.getMessage());
            return false;
        }
    }

    public static boolean getSafeFSR3Supported() {
        try {
            return isFrameGenerationSupported() || isUpscaleSupported();
        } catch (Exception e) {
            FSR3Logger.error("[FSR3Native] Error checking FSR3: {}", e.getMessage());
            return false;
        }
    }

    public static class BackendFacade {
        private static final NativeBackend IMPL = new NativeBackend();

        public static boolean initialize() { return IMPL.initialize(); }

        public static void shutdown() { IMPL.shutdown(); }

        public static boolean isInitialized() { return IMPL.isInitialized(); }

        public static long getDevice() { return IMPL.getDevice(); }

        public static long getPhysicalDevice() { return IMPL.getPhysicalDevice(); }

        public static String getBackendName() { return IMPL.getBackendName(); }

        public static boolean isGLSharingSupported() { return IMPL.isGLSharingSupported(); }

        public static boolean checkExtensionSupport(String extensionName) { return IMPL.checkExtensionSupport(extensionName); }

        public static boolean isFeatureSupported(String feature) { return IMPL.isFeatureSupported(feature); }

        public static void cleanup(long device) { IMPL.cleanup(device); }

        public static void waitForGPUIdle() { IMPL.waitForGPUIdle(); }

        public static long getCurrentCommandBuffer() { return IMPL.getCurrentCommandBuffer(); }

        public static long createShaderModule(ByteBuffer spirvCode, int stage, int flags) { return IMPL.createShaderModule(spirvCode, stage, flags); }

        public static void destroyShaderModule(long nativeHandle) { IMPL.destroyShaderModule(nativeHandle); }

        public static byte[] compileGlslToSpirv(String source, int stage) { return IMPL.compileGlslToSpirv(source, stage); }

        public static String getBuildInfo() { return IMPL.getBuildInfo(); }

        public static String getLastError() { return IMPL.getLastError(); }
    }

    public static class ContextFacade {
        private static final NativeContext IMPL = new NativeContext();

        public static long createContext(long vkInstance, long physicalDevice, long device,
                                        int renderWidth, int renderHeight,
                                        int displayWidth, int displayHeight,
                                        boolean frameGenEnabled) {
            return IMPL.createContext(vkInstance, physicalDevice, device, renderWidth, renderHeight, displayWidth, displayHeight, frameGenEnabled);
        }

        public static void destroyContext() { IMPL.destroyContext(); }

        public static void destroyContext(long handle) { IMPL.destroyContext(handle); }

        public static long getCurrentContext() { return IMPL.getCurrentContext(); }

        public static boolean isContextInitialized() { return IMPL.isContextInitialized(); }

        public static void updateContext(int frameIndex, float jitterX, float jitterY) { IMPL.updateContext(frameIndex, jitterX, jitterY); }

        public static void updateContext(long handle, int frameIndex, float jitterX, float jitterY) { IMPL.updateContext(handle, frameIndex, jitterX, jitterY); }

        public static float[] getJitterOffset(long handle, int frameIndex) { return IMPL.getJitterOffset(handle, frameIndex); }

        public static void updateResolution(int renderWidth, int renderHeight, int displayWidth, int displayHeight) { IMPL.updateResolution(renderWidth, renderHeight, displayWidth, displayHeight); }

        public static void setSharpness(float sharpness) { IMPL.setSharpness(sharpness); }

        public static float getSharpness() { return IMPL.getSharpness(); }

        public static void resetHistory() { IMPL.resetHistory(); }

        public static void shutdown() { IMPL.shutdown(); }

        public static String getVersion() { return IMPL.getVersion(); }

        @NotNull
        public static float[] getStats() { return IMPL.getStats(); }

        @NotNull
        public static float[] getStats(long contextHandle) { return IMPL.getStats(contextHandle); }
    }

    public static class FSR4Facade {
        private static final NativeFSR4 IMPL = new NativeFSR4();

        public static boolean initializeSystem() { return IMPL.initializeSystem(); }

        public static void cleanupSystem() { IMPL.cleanupSystem(); }

        public static boolean isSupported() { return IMPL.isSupported(); }

        public static boolean isAvailable() { return IMPL.isAvailable(); }

        public static long initialize(int width, int height, boolean useVulkan) { return IMPL.initialize(width, height, useVulkan); }

        public static void cleanup() { IMPL.cleanup(); }

        public static boolean executeAIUpscale(long colorTexture, long outputTexture,
                                              int srcWidth, int srcHeight,
                                              int dstWidth, int dstHeight) {
            return IMPL.executeAIUpscale(colorTexture, outputTexture, srcWidth, srcHeight, dstWidth, dstHeight);
        }

        public static boolean executeAIUpscale(long colorTexture, long outputTexture,
                                              int srcWidth, int srcHeight,
                                              int dstWidth, int dstHeight,
                                              boolean enableEdgeEnhancement, boolean enableColorCorrection) {
            return FSR3Native.nativeExecuteFSR4AIUpscale(colorTexture, outputTexture,
                                                         srcWidth, srcHeight,
                                                         dstWidth, dstHeight,
                                                         enableEdgeEnhancement, enableColorCorrection);
        }

        public static long dispatchPipeline(long pipeline, long colorTexture, long outputTexture) { return IMPL.dispatchPipeline(pipeline, colorTexture, outputTexture); }

        public static long createLightweightNNPipeline(int srcWidth, int srcHeight, int dstWidth, int dstHeight) { return IMPL.createLightweightNNPipeline(srcWidth, srcHeight, dstWidth, dstHeight); }

        public static boolean dispatchLightweightNN(long pipeline, long colorTexture, long outputTexture) { return IMPL.dispatchLightweightNN(pipeline, colorTexture, outputTexture); }

        public static boolean dispatchLightweightNN(long pipeline, long colorTexture, long outputTexture,
                                                      boolean enableEdgeEnhancement, boolean enableColorCorrection) {
            return FSR3Native.dispatchLightweightNN(pipeline, colorTexture, outputTexture,
                                                    enableEdgeEnhancement, enableColorCorrection);
        }

        public static void destroyLightweightNNPipeline(long pipeline) { IMPL.destroyLightweightNNPipeline(pipeline); }

        public static long blendOutputs(long colorTexture, long outputTexture, float blendFactor) { return IMPL.blendOutputs(colorTexture, outputTexture, blendFactor); }
    }

    public static class FrameGenFacade {
        private static final NativeFrameGen IMPL = new NativeFrameGen();

        public static boolean initialize(int renderWidth, int renderHeight, int displayWidth, int displayHeight) { return IMPL.initialize(renderWidth, renderHeight, displayWidth, displayHeight); }

        public static int initializeSimple(int width, int height) { return IMPL.initializeSimple(width, height); }

        public static void cleanup() { IMPL.cleanup(); }

        public static void setEnabled(boolean enabled) { IMPL.setEnabled(enabled); }

        public static boolean isEnabled() { return IMPL.isEnabled(); }

        public static void setInterpolationRatio(int ratio) { IMPL.setInterpolationRatio(ratio); }

        public static int getInterpolationRatio() { return IMPL.getInterpolationRatio(); }

        public static boolean isSupported() { return IMPL.isSupported(); }

        public static boolean isFallbackActive() { return IMPL.isFallbackActive(); }

        public static String getFallbackReason() { return IMPL.getFallbackReason(); }

        public static long generateFrame(long currFrame, long prevFrame, long depthFrame) { return IMPL.generateFrame(currFrame, prevFrame, depthFrame); }

        public static void beginTiming() { IMPL.beginTiming(); }

        public static void endTiming() { IMPL.endTiming(); }

        @NotNull
        public static float[] getStats() { return IMPL.getStats(); }
    }

    public static class UpscaleFacade {
        private static final NativeUpscale IMPL = new NativeUpscale();

        public static boolean upscale(long colorTex, long depthTex, long motionTex, long outputTex,
                                     float jitterX, float jitterY, float sharpness) {
            return IMPL.upscale(colorTex, depthTex, motionTex, outputTex, jitterX, jitterY, sharpness);
        }

        public static boolean dispatch(long contextHandle, long colorTexture, long depthTexture,
                                       long motionVectorTexture, long outputTexture) {
            return IMPL.dispatch(contextHandle, colorTexture, depthTexture, motionVectorTexture, outputTexture);
        }

        public static boolean dispatchWithReactive(long contextHandle, long colorTexture,
                                                   long depthTexture, long motionVectorTexture,
                                                   long reactiveMask, long outputTexture) {
            return IMPL.dispatchWithReactive(contextHandle, colorTexture, depthTexture, motionVectorTexture, reactiveMask, outputTexture);
        }

        public static boolean initializeReactiveMaskSystem(int width, int height) { return IMPL.initializeReactiveMaskSystem(width, height); }

        public static void setReactiveMaskThresholds(float high, float low) { IMPL.setReactiveMaskThresholds(high, low); }

        public static void clearReactiveMask() { IMPL.clearReactiveMask(); }

        public static void setSharpnessZeroCopy(float sharpness) { IMPL.setSharpnessZeroCopy(sharpness); }

        public static float getSharpness() { return IMPL.getSharpness(); }

        public static boolean isSupported() { return IMPL.isSupported(); }

        public static void cleanupHistorySystem() { IMPL.cleanupHistorySystem(); }

        public static void cleanupReactiveMask() { IMPL.cleanupReactiveMask(); }

        public static boolean initializeReactiveMask(int width, int height) { return IMPL.initializeReactiveMask(width, height); }
    }

    public static class UIFacade {
        private static final NativeUI IMPL = new NativeUI();

        public static boolean initialize(int width, int height) { return IMPL.initialize(width, height); }

        public static void cleanup() { IMPL.cleanup(); }

        public static boolean composite(long sceneImage, long outputImage, int width, int height) { return IMPL.composite(sceneImage, outputImage, width, height); }

        public static void setOpacity(float opacity) { IMPL.setOpacity(opacity); }

        public static float getOpacity() { return IMPL.getOpacity(); }

        public static void setUseAlphaBlend(boolean enabled) { IMPL.setUseAlphaBlend(enabled); }

        public static boolean isUsingAlphaBlend() { return IMPL.isUsingAlphaBlend(); }

        public static void clearBuffer() { IMPL.clearBuffer(); }

        public static void beginTiming() { IMPL.beginTiming(); }

        public static void endTiming() { IMPL.endTiming(); }
    }

    public static class DepthFacade {
        private static final NativeDepth IMPL = new NativeDepth();

        public static boolean initialize(int width, int height, boolean useReverseZParam) { return IMPL.initialize(width, height, useReverseZParam); }

        public static void cleanup() { IMPL.cleanup(); }

        public static synchronized void setDepthPlanes(float near, float far) { IMPL.setDepthPlanes(near, far); }

        public static synchronized void setDepthConfiguration(boolean depthInvertedParam, boolean depthInfiniteParam,
                                                  float nearPlaneParam, float farPlaneParam) {
            IMPL.setDepthConfiguration(depthInvertedParam, depthInfiniteParam, nearPlaneParam, farPlaneParam);
        }

        public static void setDepthVisualization(boolean enabled) { IMPL.setDepthVisualization(enabled); }

        public static void storeFrameToHistory(long frameImage, int width, int height) { IMPL.storeFrameToHistory(frameImage, width, height); }

        public static boolean isInitialized() { return IMPL.isInitialized(); }

        public static boolean isDepthInverted() { return IMPL.isDepthInverted(); }

        public static boolean isDepthInfinite() { return IMPL.isDepthInfinite(); }

        public static float getNearPlane() { return IMPL.getNearPlane(); }

        public static float getFarPlane() { return IMPL.getFarPlane(); }
    }

    public static class GLFacade {
        private static final NativeGL IMPL = new NativeGL();

        public static long importTexture(long contextHandle, int glTextureId, int width, int height, int format) { return IMPL.importTexture(contextHandle, glTextureId, width, height, format); }

        public static long importTexture(int glTextureId, int width, int height, int type) { return IMPL.importTexture(glTextureId, width, height, type); }

        public static void releaseTexture(long contextHandle, long texturePtr) { IMPL.releaseTexture(contextHandle, texturePtr); }

        public static void presentToScreen(int glTexture, int width, int height) { IMPL.presentToScreen(glTexture, width, height); }

        public static boolean presentToScreenWithResult(int glTexture, int width, int height) { return IMPL.presentToScreenWithResult(glTexture, width, height); }

        public static void registerMemoryObject(int glMemoryObject) { IMPL.registerMemoryObject(glMemoryObject); }

        public static void registerSemaphore(int glSemaphore) { IMPL.registerSemaphore(glSemaphore); }

        public static boolean importSemaphore(int glSemaphore, long win32Handle) { return IMPL.importSemaphore(glSemaphore, win32Handle); }

        public static long createGLFence(boolean signaled) { return IMPL.createGLFence(signaled); }

        public static void destroyGLFence(long fenceHandle) { IMPL.destroyGLFence(fenceHandle); }

        public static boolean waitForFence(long fenceHandle, long timeoutNanos) { return IMPL.waitForFence(fenceHandle, timeoutNanos); }

        public static boolean isSharingSupported() { return IMPL.isSharingSupported(); }
    }

    public static class SyncFacade {
        private static final NativeSync IMPL = new NativeSync();

        public static boolean initializeSwapChain(long windowHandle, int width, int height, boolean vsync) { return IMPL.initializeSwapChain(windowHandle, width, height, vsync); }

        public static void recreateSwapChain(int width, int height) { IMPL.recreateSwapChain(width, height); }

        public static boolean recreateSwapChainWithResult(int width, int height) { return IMPL.recreateSwapChainWithResult(width, height); }

        public static void destroySwapChain() { IMPL.destroySwapChain(); }

        public static void setPresentMode(boolean enabled) { IMPL.setPresentMode(enabled); }

        public static boolean isVSyncEnabled() { return IMPL.isVSyncEnabled(); }

        public static long getWindowHandle() { return IMPL.getWindowHandle(); }

        public static long createSharedSemaphore() { return IMPL.createSharedSemaphore(); }

        public static void destroySharedSemaphore(long semaphore) { IMPL.destroySharedSemaphore(semaphore); }

        public static long getSharedSemaphoreHandle(long semaphore) { return IMPL.getSharedSemaphoreHandle(semaphore); }

        public static void signalSemaphore(long semaphore, long signalValue) { IMPL.signalSemaphore(semaphore, signalValue); }

        public static void waitSemaphore(long semaphore, long waitValue, long timeoutNs) { IMPL.waitSemaphore(semaphore, waitValue, timeoutNs); }

        public static long getGLTimelineSemaphore() { return IMPL.getGLTimelineSemaphore(); }

        public static long getVkTimelineSemaphoreHandle() { return IMPL.getVkTimelineSemaphoreHandle(); }

        public static void beginFrameTiming() { IMPL.beginFrameTiming(); }

        public static void endFrameTiming() { IMPL.endFrameTiming(); }

        public static boolean dispatchWithSync(long colorTex, long depthTex, int width, int height,
                                                int displayW, int displayH, long waitSem, long signalSem) {
            return IMPL.dispatchWithSync(colorTex, depthTex, width, height, displayW, displayH, waitSem, signalSem);
        }

        public static boolean waitDeviceIdle() { return IMPL.waitDeviceIdle(); }
    }

    public static class DebugFacade {
        private static final NativeDebug IMPL = new NativeDebug();

        public static boolean initialize(int width, int height) { return IMPL.initialize(width, height); }

        public static void cleanup() { IMPL.cleanup(); }

        public static void setMotionVectorVisualization(boolean enabled) { IMPL.setMotionVectorVisualization(enabled); }

        public static void setDepthVisualization(boolean enabled) { IMPL.setDepthVisualization(enabled); }

        public static void setReactiveMaskVisualization(boolean enabled) { IMPL.setReactiveMaskVisualization(enabled); }

        public static void setPerformanceOverlay(boolean enabled) { IMPL.setPerformanceOverlay(enabled); }

        public static void setDebugMode(boolean enabled) { IMPL.setDebugMode(enabled); }

        public static void setFSR3Debug(boolean enabled) { IMPL.setFSR3Debug(enabled); }

        public static String getPerformanceStats() { return IMPL.getPerformanceStats(); }
    }

    public static class MatrixFacade {
        private static final NativeMatrix IMPL = new NativeMatrix();

        public static void setCurrentViewMatrix(FloatBuffer viewMatrix) { IMPL.setCurrentViewMatrix(viewMatrix); }

        public static void setCurrentProjectionMatrix(FloatBuffer projMatrix) { IMPL.setCurrentProjectionMatrix(projMatrix); }

        public static void setPreviousViewMatrix(FloatBuffer viewMatrix) { IMPL.setPreviousViewMatrix(viewMatrix); }

        public static void setPreviousProjectionMatrix(FloatBuffer projMatrix) { IMPL.setPreviousProjectionMatrix(projMatrix); }

        public static float[] getCurrentViewMatrix() { return IMPL.getCurrentViewMatrix(); }

        public static float[] getCurrentProjectionMatrix() { return IMPL.getCurrentProjectionMatrix(); }

        public static float[] getPreviousViewMatrix() { return IMPL.getPreviousViewMatrix(); }

        public static float[] getPreviousProjectionMatrix() { return IMPL.getPreviousProjectionMatrix(); }
    }

    public static class ResourceFacade {
        private static final NativeResource IMPL = new NativeResource();

        public static long createSharedImage(int width, int height, int format, int usage) { return IMPL.createSharedImage(width, height, format, usage); }

        public static void destroySharedImage(long image) { IMPL.destroySharedImage(image); }

        public static long getSharedImageHandle(long vkImageId) { return IMPL.getSharedImageHandle(vkImageId); }

        public static long[] getSharedImageSize(long vkImageId) { return IMPL.getSharedImageSize(vkImageId); }

        public static long getVulkanImageHandle(long image) { return IMPL.getVulkanImageHandle(image); }

        public static long createSharedSemaphore() { return IMPL.createSharedSemaphore(); }

        public static void destroySharedSemaphore(long semaphore) { IMPL.destroySharedSemaphore(semaphore); }

        public static long getSharedSemaphoreHandle(long semaphore) { return IMPL.getSharedSemaphoreHandle(semaphore); }

        public static long createShaderModule(ByteBuffer spirvCode, int stage, int flags) { return IMPL.createShaderModule(spirvCode, stage, flags); }

        public static void destroyShaderModule(long nativeHandle) { IMPL.destroyShaderModule(nativeHandle); }

        public static byte[] compileGlslToSpirv(String source, int stage) { return IMPL.compileGlslToSpirv(source, stage); }

        public static void registerGLMemoryObject(int glMemoryObject) { IMPL.registerGLMemoryObject(glMemoryObject); }

        public static void registerGLSemaphore(int glSemaphore) { IMPL.registerGLSemaphore(glSemaphore); }

        public static boolean importSemaphoreWin32Handle(int glSemaphore, long vkSemaphoreHandle) { return IMPL.importSemaphoreWin32Handle(glSemaphore, vkSemaphoreHandle); }
    }

    public static void shutdownAll() {
        FSR3Logger.info("[FSR3Native] Shutting down all subsystems...");

        FrameGenerator.cleanup();
        UICompositor.cleanup();
        FSR4Pipeline.cleanup();
        FSR4Pipeline.cleanupSystem();
        UpscaleManager.cleanupHistorySystem();
        UpscaleManager.cleanupReactiveMask();
        DepthFacade.cleanup();
        DebugVisualization.cleanup();

        try { FSR3ResourceManager.getInstance().cleanup(); } catch (Exception e) {
            FSR3Logger.warn("[FSR3Native] FSR3ResourceManager cleanup failed: {}", e.getMessage());
        }
        try { FSR3GLVulkanInterop.getInstance().cleanup(); } catch (Exception e) {
            FSR3Logger.warn("[FSR3Native] FSR3GLVulkanInterop cleanup failed: {}", e.getMessage());
        }

        FSR3ContextManager.shutdown();
        FSR3ContextManager.destroyContext();
        nativeCleanupSwapChain();
        VulkanBackend.shutdown();

        FSR3Logger.info("[FSR3Native] All subsystems shutdown complete");
    }



    // =============================================================================
    // DEPRECATED: Legacy convenience methods - kept for backward compatibility.
    // All methods below delegate to FSR3NativeCompat. Use Facade classes directly instead.
    // Will be removed in future versions.
    // =============================================================================

    @Deprecated(since = "2.0", forRemoval = true)
    public static String getBackendName() { return FSR3NativeCompat.getBackendName(); }
    @Deprecated(since = "2.0", forRemoval = true)
    public static boolean isVulkanBackendInitialized() { return FSR3NativeCompat.isVulkanBackendInitialized(); }
    public static boolean isVulkanGLSharingSupported() { return FSR3NativeCompat.isVulkanGLSharingSupported(); }
    public static boolean checkDeviceExtensionSupport(String e) { return FSR3NativeCompat.checkDeviceExtensionSupport(e); }
    public static void waitForGPUIdle() { FSR3NativeCompat.waitForGPUIdle(); }
    public static void deviceWaitIdle() { FSR3NativeCompat.deviceWaitIdle(); }
    public static long getCurrentCommandBuffer() { return FSR3NativeCompat.getCurrentCommandBuffer(); }
    public static long nativeGetCurrentCommandBuffer() { return FSR3NativeCompat.nativeGetCurrentCommandBuffer(); }
    public static byte[] compileGlslToSpirv(String s, int stg) { return FSR3NativeCompat.compileGlslToSpirv(s, stg); }
    public static long createShaderModule(java.nio.ByteBuffer sc, int sz, int stg) { return FSR3NativeCompat.createShaderModule(sc, sz, stg); }
    public static void destroyShaderModule(long h) { FSR3NativeCompat.destroyShaderModule(h); }
    public static boolean presentGLTextureToScreenWithResult(int t, int w, int h) { return FSR3NativeCompat.presentGLTextureToScreenWithResult(t, w, h); }
    public static void setHDRMode(boolean e) { FSR3NativeCompat.setHDRMode(e); }
    public static String getLastLoadedPath() { return FSR3NativeCompat.getLastLoadedPath(); }
    public static void clearReactiveMask() { FSR3NativeCompat.clearReactiveMask(); }
    public static void clearUIBuffer() { FSR3NativeCompat.clearUIBuffer(); }
    public static String getPerformanceStats() { return FSR3NativeCompat.getPerformanceStats(); }
    public static void setAutoDetectTransparency(boolean e) { FSR3NativeCompat.setAutoDetectTransparency(e); }
    public static boolean initializeFSR2HistorySystem(int w, int h) { return FSR3NativeCompat.initializeFSR2HistorySystem(w, h); }
    public static boolean initializeUIComposite(int w, int h) { return FSR3NativeCompat.initializeUIComposite(w, h); }
    public static void setUIOpacity(float o) { FSR3NativeCompat.setUIOpacity(o); }
    public static void setUseAlphaBlend(boolean e) { FSR3NativeCompat.setUseAlphaBlend(e); }
    public static boolean initializeFrameGeneration(int rw, int rh, int dw, int dh) { return FSR3NativeCompat.initializeFrameGeneration(rw, rh, dw, dh); }
    public static void setInterpolationRatio(int r) { FSR3NativeCompat.setInterpolationRatio(r); }
    public static boolean initializeDebugVisualization(int w, int h) { return FSR3NativeCompat.initializeDebugVisualization(w, h); }
    public static String getFallbackReason() { return FSR3NativeCompat.getFallbackReason(); }
    public static boolean initializeFSR4System() { return FSR3NativeCompat.initializeFSR4System(); }
    public static void cleanupFSR4System() { FSR3NativeCompat.cleanupFSR4System(); }
    public static int getCurrentFSRVersion() { return FSR3NativeCompat.getCurrentFSRVersion(); }
    public static boolean isFallbackActive() { return FSR3NativeCompat.isFallbackActive(); }
    public static boolean isFP8Supported() { return FSR3NativeCompat.isFP8Supported(); }
    public static void setMotionVectorVisualization(boolean e) { FSR3NativeCompat.setMotionVectorVisualization(e); }
    public static void setDepthVisualization(boolean e) { FSR3NativeCompat.setDepthVisualization(e); }
    public static void setReactiveMaskVisualization(boolean e) { FSR3NativeCompat.setReactiveMaskVisualization(e); }
    public static void setPerformanceOverlay(boolean e) { FSR3NativeCompat.setPerformanceOverlay(e); }
    public static void setDebugMode(boolean e) { FSR3NativeCompat.setDebugMode(e); }
    public static void setFSR3Debug(boolean e) { FSR3NativeCompat.setFSR3Debug(e); }
    public static boolean initializeDepthBufferSystem(int w, int h, boolean r) { return FSR3NativeCompat.initializeDepthBufferSystem(w, h, r); }
    public static void cleanupDepthBufferSystem() { FSR3NativeCompat.cleanupDepthBufferSystem(); }
    public static void setDepthPlanes(float n, float f) { FSR3NativeCompat.setDepthPlanes(n, f); }
    public static void setDepthConfigurationNative(boolean di, boolean df, float np, float fp) { FSR3NativeCompat.setDepthConfigurationNative(di, df, np, fp); }
    public static void storeFrameToHistory(long fi, int w, int h) { FSR3NativeCompat.storeFrameToHistory(fi, w, h); }
    public static boolean initializeFrameGenerationSimple(int w, int h) { return FSR3NativeCompat.initializeFrameGenerationSimple(w, h); }
    public static void cleanupFrameGeneration() { FSR3NativeCompat.cleanupFrameGeneration(); }
    @Deprecated(since = "2.0", forRemoval = true)
    public static void setFrameGeneration(boolean e) { FSR3NativeCompat.setFrameGeneration(e); }
    public static native void setFrameGenerationEnabled(boolean enabled);
    @Deprecated(since = "2.0", forRemoval = true)
    public static native boolean isFrameGenerationSupported();
    @Deprecated(since = "2.0", forRemoval = true)
    public static native boolean isUpscaleSupported();
    public static long generateFrame(long c, long p, long d) { return FSR3NativeCompat.generateFrame(c, p, d); }
    public static int generateInterpolatedFrame(int c1, int c2, int o, int w, int h, int fi, float bf) { return FSR3NativeCompat.generateInterpolatedFrame(c1, c2, o, w, h, fi, bf); }
    public static long generateInterpolatedFrame(int c1, int c2, int o, int w, int h) { return FSR3NativeCompat.generateInterpolatedFrame(c1, c2, o, w, h); }
    public static long generateInterpolatedFrame(int c1, int c2, int o) { return FSR3NativeCompat.generateInterpolatedFrame(c1, c2, o); }
    public static long generateInterpolatedFrameWithSize(int c1, int c2, int o, int w, int h, int fi) { return FSR3NativeCompat.generateInterpolatedFrameWithSize(c1, c2, o, w, h, fi); }
    public static void beginFrameGenTiming() { FSR3NativeCompat.beginFrameGenTiming(); }
    public static void endFrameGenTiming() { FSR3NativeCompat.endFrameGenTiming(); }
    public static float[] getFrameGenStats() { return FSR3NativeCompat.getFrameGenStats(); }
    public static String getFSR3Version() { return FSR3NativeCompat.getFSR3Version(); }
    @Deprecated(since = "2.0", forRemoval = true)
    public static void setResolution(int c, int rw, int rh, int dw, int dh) { FSR3NativeCompat.setResolution(c, rw, rh, dw, dh); }
    public static void cleanupDebugVisualization() { FSR3NativeCompat.cleanupDebugVisualization(); }
    public static void cleanupUIComposite() { FSR3NativeCompat.cleanupUIComposite(); }
    public static void cleanupFSR2HistorySystem() { FSR3NativeCompat.cleanupFSR2HistorySystem(); }
    public static void cleanupFSR3HistorySystem() { FSR3NativeCompat.cleanupFSR3HistorySystem(); }
    public static void cleanupReactiveMaskSystem() { FSR3NativeCompat.cleanupReactiveMaskSystem(); }
    public static boolean initializeReactiveMaskSystem(int w, int h) { return FSR3NativeCompat.initializeReactiveMaskSystem(w, h); }
    @Deprecated(since = "2.0", forRemoval = true)
    public static boolean isInitialized() { return FSR3NativeCompat.isInitialized(); }
    @Deprecated(since = "2.0", forRemoval = true)
    public static void shutdownFSR3(long handle) { FSR3NativeCompat.shutdownFSR3(handle); }
    public static void beginFSR3Timing() { FSR3NativeCompat.beginFSR3Timing(); }
    public static void endFSR3Timing() { FSR3NativeCompat.endFSR3Timing(); }
    public static void beginUITiming() { FSR3NativeCompat.beginUITiming(); }
    public static void endUITiming() { FSR3NativeCompat.endUITiming(); }
    public static boolean compositeUI(long s, long o, int w, int h) { return FSR3NativeCompat.compositeUI(s, o, w, h); }
    public static boolean executeFSR4AIUpscale(long c, long o, int sw, int sh, int dw, int dh) { return FSR3NativeCompat.executeFSR4AIUpscale(c, o, sw, sh, dw, dh); }
    public static boolean executeFSR4AIUpscaleWithPipeline(long p, long c, int w, int h, int f, int m) { return FSR3NativeCompat.executeFSR4AIUpscaleWithPipeline(p, c, w, h, f, m); }
    @Deprecated(since = "2.0", forRemoval = true)
    public static long initialize(int rw, int rh, int dw, int dh, boolean fg) { return FSR3NativeCompat.initialize(rw, rh, dw, dh, fg); }
    @Deprecated(since = "2.0", forRemoval = true)
    public static long initialize(int rw, int rh, int dw, int dh, boolean fg, boolean dbg) { return FSR3NativeCompat.initialize(rw, rh, dw, dh, fg, dbg); }
    public static float getSharpness() { return FSR3NativeCompat.getSharpness(); }
    public static void registerGLMemoryObject(int o) { FSR3NativeCompat.registerGLMemoryObject(o); }
    public static void registerGLSemaphore(int s) { FSR3NativeCompat.registerGLSemaphore(s); }
    public static boolean importSemaphoreWin32Handle(int g, long v) { return FSR3NativeCompat.importSemaphoreWin32Handle(g, v); }
    public static long getVulkanSharedImageHandle(long i) { return FSR3NativeCompat.getVulkanSharedImageHandle(i); }
    public static boolean presentGLTextureToScreen(int t, int w, int h) { return FSR3NativeCompat.presentGLTextureToScreen(t, w, h); }
    @Deprecated(since = "2.0", forRemoval = true)
    public static boolean isFSR4Available() { return FSR3NativeCompat.isFSR4Available(); }
    public static boolean[] getSupportedFSRVersions() { return FSR3NativeCompat.getSupportedFSRVersions(); }
    @Deprecated(since = "2.0", forRemoval = true)
    public static boolean upscale(long i, long d, long m, long o, float jx, float jy, float s) { return FSR3NativeCompat.upscale(i, d, m, o, jx, jy, s); }
    @Deprecated(since = "2.0", forRemoval = true)
    public static long getVulkanImageHandle(long i) { return FSR3NativeCompat.getVulkanImageHandle(i); }
    public static boolean dispatchFSR3ZeroCopyWithSemaphoresEx(long ct, long dt, long mt, long ot, float jx, float jy, float s, float delta, boolean r, long ws, long ss) { return FSR3NativeCompat.dispatchFSR3ZeroCopyWithSemaphoresEx(ct, dt, mt, ot, jx, jy, s, delta, r, ws, ss); }
    public static boolean dispatchFSR3UpscaleWithParams(long ct, long ot, int sw, int sh, int dw, int dh) { return FSR3NativeCompat.dispatchFSR3UpscaleWithParams(ct, ot, sw, sh, dw, dh); }
    public static boolean dispatchFSR3UpscaleCompleteWithMatrices(long ct, long dt, long mt, long ot, int sw, int sh, int dw, int dh, float jx, float jy, java.nio.FloatBuffer vm, java.nio.FloatBuffer pm, java.nio.FloatBuffer pvm, java.nio.FloatBuffer ppm) { return FSR3NativeCompat.dispatchFSR3UpscaleCompleteWithMatrices(ct, dt, mt, ot, sw, sh, dw, dh, jx, jy, vm, pm, pvm, ppm); }
    public static boolean dispatchFSR3UpscaleComplete() { return FSR3NativeCompat.dispatchFSR3UpscaleComplete(); }
    public static boolean dispatchFSR3Upscale(long ct, long dt, long mt, long ot) { return FSR3NativeCompat.dispatchFSR3Upscale(ct, dt, mt, ot); }
    public static void setFSR3SharpnessZeroCopy(float s) { FSR3NativeCompat.setFSR3SharpnessZeroCopy(s); }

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

        public static float[] getStats(long h) { return FSR3NativeCompat.Safe.getStats(h); }
        public static float[] getStats() { return FSR3NativeCompat.Safe.getStats(); }
        public static float[] getJitterOffset(long h, int fi) { return FSR3NativeCompat.Safe.getJitterOffset(h, fi); }
        public static String getLastError() { return FSR3NativeCompat.Safe.getLastError(); }
        public static String getVersion() { return FSR3NativeCompat.Safe.getVersion(); }
        public static boolean isLoaded() { return FSR3NativeCompat.Safe.isLoaded(); }
        public static boolean isFSR4Supported() { return FSR3NativeCompat.Safe.isFSR4Supported(); }
        public static boolean isFrameGenerationSupported() { return FSR3NativeCompat.Safe.isFrameGenerationSupported(); }
        public static boolean isUpscaleSupported() { return FSR3NativeCompat.Safe.isUpscaleSupported(); }
        public static boolean dispatchFSR3(long h, long c, long d, long m, long o) { return FSR3NativeCompat.Safe.dispatchFSR3(h, c, d, m, o); }
        public static boolean dispatchUpscale(long c, long d, long m, long o, float jx, float jy, int fi) { return FSR3NativeCompat.Safe.dispatchUpscale(c, d, m, o, jx, jy, fi); }
        public static void setSharpness(long h, float s) { FSR3NativeCompat.Safe.setSharpness(h, s); }
        public static void resetHistory() { FSR3NativeCompat.Safe.resetHistory(); }
        public static long[] initializeVulkanBackend() { return FSR3NativeCompat.Safe.initializeVulkanBackend(); }
        public static long createFSR3Context(long vi, long pd, long dv, int rw, int rh, int dw, int dh, boolean fg) { return FSR3NativeCompat.Safe.createFSR3Context(vi, pd, dv, rw, rh, dw, dh, fg); }
        public static void destroyFSR3Context(long h) { FSR3NativeCompat.Safe.destroyFSR3Context(h); }
        public static boolean dispatchFSR3WithReactive(long h, long c, long d, long mv, long rm, long o) { return FSR3NativeCompat.Safe.dispatchFSR3WithReactive(h, c, d, mv, rm, o); }
        public static boolean waitDeviceIdle(long d) { return FSR3NativeCompat.Safe.waitDeviceIdle(d); }
        public static boolean initializeSwapChain(long wh, int w, int h, boolean vs) { return FSR3NativeCompat.Safe.initializeSwapChain(wh, w, h, vs); }
        public static boolean recreateSwapChainWithResult(int w, int h) { return FSR3NativeCompat.Safe.recreateSwapChainWithResult(w, h); }
        public static long importGLTexture(long h, int tid, int w, int hgt, int fmt, long sh) { return FSR3NativeCompat.Safe.importGLTexture(h, tid, w, hgt, fmt, sh); }
    }

    private static native float[] nativeGetStats(long contextHandle);

    public static native void registerGLMemoryObjectNative(int glMemoryObject);

    public static native void registerGLSemaphoreNative(int glSemaphore);

    public static native boolean importSemaphoreWin32HandleNative(int glSemaphore, long vkSemaphoreHandle);

    private static native boolean nativeIsLoaded();
    static native boolean nativeIsInitialized();

}
