package com.framegeneration.fsr3;

import org.jetbrains.annotations.Contract;
import org.jetbrains.annotations.NotNull;
import org.jetbrains.annotations.Nullable;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import com.framegeneration.fsr3.backend.VulkanBackend;

/**
 * @brief Bridge between Java and native FSR3 implementation
 */

public final class FSR3NativeBridge {
    private static final Logger LOGGER = LoggerFactory.getLogger("FSR3NativeBridge");
    private static volatile long bridgeContextHandle = 0;

    private FSR3NativeBridge() {
    }

    public static boolean isNativeLibraryLoaded() {
        return SelfContainedNativeLoader.isNativeLoaded();
    }

    @Nullable
    @Contract(value = " -> null", pure = true)
    private static long[] ensureVulkanHandles() {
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

    @Contract(value = "_, _, _, _ -> 0", pure = false)
    public static long createContext(int renderWidth, int renderHeight, int displayWidth, int displayHeight) {
        try {
            long[] handles = ensureVulkanHandles();
            if (handles == null) return 0;
            return FSR3Native.createFSR3Context(handles[0], handles[1], handles[2],
                renderWidth, renderHeight, displayWidth, displayHeight, true);
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("createContext: Native method not found - {}", e.getMessage(), e);
            return 0;
        } catch (Exception e) {
            LOGGER.error("createContext failed: {} (render={}x{}, display={}x{})",
                e.getMessage(), renderWidth, renderHeight, displayWidth, displayHeight, e);
            return 0;
        }
    }

    @Contract(pure = false)
    public static void destroyContext(long contextHandle) {
        try {
            if (contextHandle != 0) FSR3Native.destroyFSR3Context(contextHandle);
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("destroyContext: Native method not found - {}", e.getMessage(), e);
        } catch (Exception e) {
            LOGGER.error("destroyContext(0x{}) failed: {}", Long.toHexString(contextHandle), e.getMessage(), e);
        }
    }

    public static void setSharpness(long contextHandle, float sharpness) {
        try {
            FSR3Native.setSharpnessForContext(contextHandle, sharpness);
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("setSharpness: Native method not found - {}", e.getMessage(), e);
        } catch (Exception e) {
            LOGGER.error("setSharpness(0x{}, {}) failed: {}", Long.toHexString(contextHandle), sharpness, e.getMessage(), e);
        }
    }

    public static void setSharpnessGlobal(float sharpness) {
        try {
            FSR3Native.setSharpness(sharpness);
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("setSharpnessGlobal: Native method not found - {}", e.getMessage(), e);
        } catch (Exception e) {
            LOGGER.error("setSharpnessGlobal({}) failed: {}", sharpness, e.getMessage(), e);
        }
    }

    public static boolean dispatchUpscale(long contextHandle, long colorTex, long depthTex,
                                          long motionTex, long outputTex, float jitterX,
                                          float jitterY, int frameIndex) {
        try {
            FSR3Native.updateFSR3Context(contextHandle, frameIndex, jitterX, jitterY);
            return FSR3Native.dispatchFSR3(contextHandle, colorTex, depthTex, motionTex, outputTex);
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("dispatchUpscale: Native method not found - {}", e.getMessage(), e);
            return false;
        } catch (Exception e) {
            LOGGER.error("dispatchUpscale(0x{}, frame={}) failed: {}", Long.toHexString(contextHandle), frameIndex, e.getMessage(), e);
            return false;
        }
    }

    public static boolean initialize(long renderWidth, long renderHeight, long displayWidth,
                                     long displayHeight, boolean enableFrameGen, boolean enableDebug) {
        try {
            long[] handles = ensureVulkanHandles();
            if (handles == null) return false;
            long ctx = FSR3Native.createFSR3Context(handles[0], handles[1], handles[2],
                (int) renderWidth, (int) renderHeight, (int) displayWidth, (int) displayHeight, enableFrameGen);
            if (ctx != 0) {
                bridgeContextHandle = ctx;
                LOGGER.info("initialize: Context created and saved, handle=0x{}", Long.toHexString(ctx));
                return true;
            }
            return false;
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("initialize: Native method not found - {}", e.getMessage(), e);
            return false;
        } catch (Exception e) {
            LOGGER.error("initialize({}x{}, fg={}) failed: {}", renderWidth, renderHeight, enableFrameGen, e.getMessage(), e);
            return false;
        }
    }

    public static void cleanupBridgeContext() {
        // Use loop to atomically claim the handle, preventing double-free from concurrent calls
        long ctx;
        do {
            ctx = bridgeContextHandle;
            if (ctx == 0) return;
        } while (!compareAndSetBridgeContext(ctx, 0));

        try {
            FSR3Native.destroyFSR3Context(ctx);
            LOGGER.info("cleanupBridgeContext: Context destroyed, handle=0x{}", Long.toHexString(ctx));
        } catch (Exception e) {
            LOGGER.error("cleanupBridgeContext failed: {}", e.getMessage(), e);
        }
    }

    private static boolean compareAndSetBridgeContext(long expected, long newValue) {
        // Volatile long CAS via synchronized since Java does not guarantee atomic long writes
        synchronized (FSR3NativeBridge.class) {
            if (bridgeContextHandle == expected) {
                bridgeContextHandle = newValue;
                return true;
            }
            return false;
        }
    }

    public static long getBridgeContextHandle() {
        return bridgeContextHandle;
    }

    public static boolean isInitialized() {
        try {
            return FSR3Native.isNativeLibraryLoaded();
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("isInitialized: Native method not found - {}", e.getMessage(), e);
            return false;
        } catch (Exception e) {
            LOGGER.error("isInitialized failed: {}", e.getMessage(), e);
            return false;
        }
    }

    public static void resetHistory(long contextHandle) {
        try {
            FSR3Native.resetHistory();
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("resetHistory(0x{}): Native method not found - {}", Long.toHexString(contextHandle), e.getMessage(), e);
        } catch (Exception e) {
            LOGGER.error("resetHistory(0x{}) failed: {}", Long.toHexString(contextHandle), e.getMessage(), e);
        }
    }

    public static float[] getStats(long contextHandle) {
        try {
            return FSR3Native.getStatsSafe(contextHandle);
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("getStats(0x{}): Native method not found - {}", Long.toHexString(contextHandle), e.getMessage(), e);
            return new float[0];
        } catch (Exception e) {
            LOGGER.error("getStats(0x{}) failed: {}", Long.toHexString(contextHandle), e.getMessage(), e);
            return new float[0];
        }
    }

    public static void setResolution(long contextHandle, int renderWidth, int renderHeight,
                                     int displayWidth, int displayHeight) {
        try {
            FSR3Native.updateFSR3ContextDimensions(contextHandle, renderWidth, renderHeight, displayWidth, displayHeight);
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("setResolution(0x{}): Native method not found - {}", Long.toHexString(contextHandle), e.getMessage(), e);
        } catch (Exception e) {
            LOGGER.error("setResolution(0x{}, {}x{}->{}x{}) failed: {}",
                Long.toHexString(contextHandle), renderWidth, renderHeight, displayWidth, displayHeight, e.getMessage(), e);
        }
    }

    public static boolean initializeSwapChain(long windowHandle, int width, int height, boolean vsync) {
        try {
            return FSR3Native.initializeSwapChain(windowHandle, width, height, vsync);
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("initializeSwapChain: Native method not found - {}", e.getMessage(), e);
            return false;
        } catch (Exception e) {
            LOGGER.error("initializeSwapChain({}x{}, vsync={}) failed: {}", width, height, vsync, e.getMessage(), e);
            return false;
        }
    }

    public static void recreateSwapChain(int width, int height) {
        try {
            FSR3Native.recreateSwapChain(width, height);
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("recreateSwapChain : {}", e.getMessage());
        }
    }

    public static void cleanup() {
        try {
            FSR3Native.shutdown();
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("cleanup : {}", e.getMessage());
        }
    }

    public static String getVersion() {
        try {
            return FSR3Native.getSafeVersion();
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("getVersion : {}", e.getMessage());
            return "Unknown";
        }
    }

    public static boolean isFrameGenerationSupported() {
        try {
            return FSR3Native.isFrameGenerationSupported();
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("isFrameGenerationSupported : {}", e.getMessage());
            return false;
        }
    }

    public static boolean isUpscaleSupported() {
        try {
            return FSR3Native.isUpscaleSupported();
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("isUpscaleSupported : {}", e.getMessage());
            return false;
        }
    }

    public static boolean isFSR4Supported() {
        try {
            return FSR3Native.isFSR4Supported();
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("isFSR4Supported : {}", e.getMessage());
            return false;
        }
    }

    public static long importGLTexture(int glTextureId, int width, int height, int type) {
        try {
            return FSR3Native.importGLTexture(0, glTextureId, width, height, type);
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("importGLTexture : {}", e.getMessage());
            return 0;
        }
    }

    public static void presentGLTextureToScreen(int glTexture, int width, int height) {
        try {
            FSR3Native.presentGLTextureToScreen(glTexture, width, height);
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("presentGLTextureToScreen : {}", e.getMessage());
        }
    }

    public static float[] computeJitterOffset() {
        try {
            return FSR3Native.getJitterOffsetSafe(0, 0);
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("computeJitterOffset : {}", e.getMessage());
            return new float[]{0.0f, 0.0f};
        }
    }

    public static boolean initializeFSR3ZeroCopy(int renderW, int renderH, int displayW, int displayH) {
        try {
            return FSR3Native.initializeFSR3ZeroCopy(renderW, renderH, displayW, displayH);
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("initializeFSR3ZeroCopy : {}", e.getMessage());
            return false;
        }
    }

    public static boolean dispatchFSR3ZeroCopy(long colorTex, long depthTex, long motionTex,
                                               long outputTex, float jitterX, float jitterY,
                                               float sharpness, float deltaTime, boolean reset) {
        try {
            return FSR3Native.dispatchFSR3ZeroCopy(colorTex, depthTex, motionTex, outputTex,
                jitterX, jitterY, sharpness, deltaTime, reset);
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("dispatchFSR3ZeroCopy : {}", e.getMessage());
            return false;
        }
    }

    public static void cleanupFSR3ZeroCopy() {
        try {
            FSR3Native.cleanupFSR3ZeroCopy();
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("cleanupFSR3ZeroCopy : {}", e.getMessage());
        }
    }

    public static long createVulkanSharedSemaphore() {
        try {
            return FSR3Native.createVulkanSharedSemaphore();
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("createVulkanSharedSemaphore : {}", e.getMessage());
            return 0;
        }
    }

    public static void destroyVulkanSharedSemaphore(long semaphore) {
        try {
            if (semaphore != 0) FSR3Native.destroyVulkanSharedSemaphore(semaphore);
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("destroyVulkanSharedSemaphore : {}", e.getMessage());
        }
    }

    public static long getVulkanSharedSemaphoreHandle(long semaphore) {
        try {
            return FSR3Native.getVulkanSharedSemaphoreHandle(semaphore);
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("getVulkanSharedSemaphoreHandle : {}", e.getMessage());
            return 0;
        }
    }

    public static long getCurrentCommandBuffer() {
        try {
            return FSR3Native.getCurrentCommandBuffer();
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("getCurrentCommandBuffer : {}", e.getMessage());
            return 0;
        }
    }

    public static void setFSR3SharpnessZeroCopy(float sharpness) {
        try {
            FSR3Native.setSharpnessForContext(0L, sharpness);
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("setFSR3SharpnessZeroCopy : {}", e.getMessage());
        }
    }

    public static void updateFSR3ResolutionZeroCopy(int renderWidth, int renderHeight,
                                                    int displayWidth, int displayHeight) {
        try {
            FSR3Native.updateFSR3ContextDimensions(0, renderWidth, renderHeight, displayWidth, displayHeight);
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("updateFSR3ResolutionZeroCopy : {}", e.getMessage());
        }
    }

    public static long getVulkanImageHandle(long image) {
        try {
            return FSR3Native.getVulkanImageHandle(image);
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("getVulkanImageHandle : {}", e.getMessage());
            return 0;
        }
    }

    public static boolean dispatchFSR3ZeroCopyWithSemaphoresEx(long colorTex, long depthTex,
                                                               long motionTex, long outputTex,
                                                               float jitterX, float jitterY,
                                                               float sharpness, float deltaTime,
                                                               boolean reset, long renderCompleteSem,
                                                               long fsrCompleteSem) {
        try {
            return FSR3Native.dispatchFSR3ZeroCopyWithSemaphoresEx(colorTex, depthTex, motionTex,
                outputTex, jitterX, jitterY, sharpness, deltaTime, reset, renderCompleteSem, fsrCompleteSem);
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("dispatchFSR3ZeroCopyWithSemaphoresEx : {}", e.getMessage());
            return false;
        }
    }

    public static long getWindowHandle() {
        try {
            return FSR3Native.getWindowHandle();
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("getWindowHandle : {}", e.getMessage());
            return 0;
        }
    }
}
