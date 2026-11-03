package com.framegeneration.fsr3;

import java.util.concurrent.atomic.AtomicBoolean;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import com.framegeneration.fsr3.backend.VulkanBackend;


/**
 * @brief FSR3OfficialBackend component for framegeneration
 * @details Provides functionality for the FSR3OfficialBackend module.
 */
public class FSR3OfficialBackend {
    private static final Logger LOGGER = LoggerFactory.getLogger("FSR3Official");

    private static final AtomicBoolean nativeAvailable = new AtomicBoolean(false);

    static {
        try {
            SelfContainedNativeLoader.loadNativeLibrary();
            nativeAvailable.set(true);
            LOGGER.info("FSR3 native library loaded");
        } catch (UnsatisfiedLinkError e) {
            nativeAvailable.set(false);
            LOGGER.warn("FSR3 native library load failed: {}", e.getMessage());
        } catch (Exception e) {
            nativeAvailable.set(false);
            LOGGER.error("FSR3 native load error: {}", e.getMessage());
        }
    }

    private long nativeContextPtr = 0;

    private final AtomicBoolean initialized = new AtomicBoolean(false);
    private final AtomicBoolean processing = new AtomicBoolean(false);
    private final AtomicBoolean degradedMode = new AtomicBoolean(false);

    private final int width;
    private final int height;
    private final int outputWidth;
    private final int outputHeight;
    private final int qualityMode;
    private final float sharpness;
    private final boolean enableAutoExposure;

    public FSR3OfficialBackend(int width, int height, int outputWidth, int outputHeight,
                               int qualityMode, float sharpness, boolean enableAutoExposure) {
        this.width = width;
        this.height = height;
        this.outputWidth = outputWidth;
        this.outputHeight = outputHeight;
        this.qualityMode = qualityMode;
        this.sharpness = sharpness;
        this.enableAutoExposure = enableAutoExposure;

        LOGGER.info("Initializing FSR3: {}x{} -> {}x{}", width, height, outputWidth, outputHeight);
        LOGGER.info("Quality: {}, Sharpness: {}, AutoExposure: {}", qualityMode, sharpness, enableAutoExposure);
    }

    public synchronized boolean initialize(long devicePtr) {
        if (initialized.get()) {
            LOGGER.warn("FSR3 already initialized");
            return true;
        }

        if (devicePtr == 0) {
            LOGGER.error("Invalid Vulkan device");
            return false;
        }

        if (!nativeAvailable.get()) {
            LOGGER.warn("Native backend not available");
            degradedMode.set(true);
            initialized.set(true);
            LOGGER.info("FSR3 fallback (using FSR1)");
            return true;
        }

        try {
            nativeContextPtr = nativeInitialize(
                devicePtr,
                width, height,
                outputWidth, outputHeight,
                qualityMode,
                sharpness,
                enableAutoExposure
            );

            if (nativeContextPtr == 0) {
                LOGGER.error("FSR3 init failed: context is 0");
                return false;
            }

            initialized.set(true);
            LOGGER.info("FSR3 initialized");
            LOGGER.info("SDK Version: {}", nativeGetSDKVersion());

            return true;

        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("FSR3 init failed: {}", e.getMessage());
            nativeAvailable.set(false);
            degradedMode.set(true);
            initialized.set(true);
            return true;
        } catch (Exception e) {
            LOGGER.error("FSR3 init error: {}", e.getMessage(), e);
            return false;
        }
    }

    public void processFrame(long cmdBuffer, long inputTexture, long outputTexture,
                            long inputView, long outputView,
                            int frameIndex, float jitterX, float jitterY,
                            boolean depthInverted, boolean depthInfinite) {
        if (!initialized.get()) {
            LOGGER.warn("FSR3 not initialized");
            return;
        }

        if (degradedMode.get()) {
            processFrameDegraded(cmdBuffer, inputTexture, outputTexture,
                               inputView, outputView, frameIndex,
                               jitterX, jitterY, depthInverted, depthInfinite);
            return;
        }

        if (processing.getAndSet(true)) {
            LOGGER.warn("FSR3 already processing");
            return;
        }

        try {
            nativeProcess(
                nativeContextPtr,
                cmdBuffer,
                inputTexture, outputTexture,
                inputView, outputView,
                frameIndex, jitterX, jitterY,
                depthInverted, depthInfinite
            );
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("FSR3 process error: {}", e.getMessage());
            nativeAvailable.set(false);
            degradedMode.set(true);
            processFrameDegraded(cmdBuffer, inputTexture, outputTexture,
                               inputView, outputView, frameIndex,
                               jitterX, jitterY, depthInverted, depthInfinite);
        } catch (Exception e) {
            LOGGER.error("FSR3 process exception: {}", e.getMessage(), e);
        } finally {
            processing.set(false);
        }
    }

    public boolean dispatch(long colorTexture, long depthTexture, long motionVectorTexture, long outputTexture,
                           float sharpness, float deltaTime, int frameId) {
        if (!initialized.get()) {
            LOGGER.warn("FSR3 not initialized, cannot dispatch");
            return false;
        }

        if (degradedMode.get()) {
            processFrameDegraded(0, colorTexture, outputTexture, 0, 0, frameId, 0, 0, false, false);
            return true;
        }

        if (processing.getAndSet(true)) {
            LOGGER.warn("FSR3 already processing, skipping dispatch");
            return false;
        }

        try {
            nativeProcess(
                nativeContextPtr,
                0,
                colorTexture, outputTexture,
                0, 0,
                frameId, 0, 0,
                false, false
            );
            return true;
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("FSR3 dispatch native error: {}", e.getMessage());
            nativeAvailable.set(false);
            degradedMode.set(true);
            return false;
        } catch (Exception e) {
            LOGGER.error("FSR3 dispatch error: {}", e.getMessage(), e);
            return false;
        } finally {
            processing.set(false);
        }
    }

    public void shutdown() {
        cleanup();
    }

    public void resetHistory() {
        try {
            FSR3Native.resetHistory();
            LOGGER.info("FSR3 history reset successfully");
        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("Native history reset unavailable: {}", e.getMessage());
        } catch (Exception e) {
            LOGGER.warn("History reset error: {}", e.getMessage());
        }
    }

    private void processFrameDegraded(long cmdBuffer, long inputTexture, long outputTexture,
                                      long inputView, long outputView, int frameIndex,
                                      float jitterX, float jitterY,
                                      boolean depthInverted, boolean depthInfinite) {
        LOGGER.debug("FSR3 degraded mode (FSR1 fallback) #{}", frameIndex);

        if (inputTexture == 0 || outputTexture == 0) {
            LOGGER.error("Invalid textures");
            return;
        }

        if (cmdBuffer == 0) {
            LOGGER.error("Invalid command buffer");
            return;
        }

        try {
            boolean success = FSR1Native.upscaleBilinear(
                    inputTexture, outputTexture,
                    width, height, outputWidth, outputHeight
                );

            if (!success) {
                LOGGER.warn("FSR1 upscale failed, fallback to copy");
                FSR1Native.copyTexture(
                    inputTexture, outputTexture,
                    width, height
                );
            }
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("FSR1Native error: {}", e.getMessage());
        } catch (Exception e) {
            LOGGER.error("FSR1Native error: {}", e.getMessage());
        }
    }

    public synchronized void cleanup() {
        if (!initialized.get()) {
            return;
        }

        if (degradedMode.get()) {
            initialized.set(false);
            degradedMode.set(false);
            LOGGER.info("FSR3 cleaned up (degraded mode)");
            return;
        }

        try {
            if (nativeContextPtr != 0) {
                nativeCleanup(nativeContextPtr);
                nativeContextPtr = 0;
            }

            initialized.set(false);
            LOGGER.info("FSR3 cleaned up");

        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("FSR3 cleanup error: {}", e.getMessage());
            nativeAvailable.set(false);
            nativeContextPtr = 0;
            initialized.set(false);
        } catch (Exception e) {
            LOGGER.error("FSR3 cleanup error: {}", e.getMessage(), e);
        }
    }

    public boolean isInitialized() {
        return initialized.get();
    }

    public boolean isDegradedMode() {
        return degradedMode.get();
    }

    public static boolean isNativeAvailable() {
        return nativeAvailable.get();
    }

    public String getSDKVersion() {
        if (degradedMode.get() || !nativeAvailable.get()) {
            return "Degraded Mode (Custom Implementation)";
        }
        try {
            return nativeGetSDKVersion();
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("SDK error: {}", e.getMessage());
            return "Unknown (Native Error)";
        }
    }

    public int getQualityMode() {
        return qualityMode;
    }

    public float getSharpness() {
        return sharpness;
    }

    private long nativeInitialize(long devicePtr, int width, int height,
                                         int outputWidth, int outputHeight,
                                         int qualityMode, float sharpness,
                                         boolean enableAutoExposure) {
        try {
            if (!VulkanBackend.initialize()) {
                LOGGER.warn("nativeInitialize: VulkanBackend init failed: {}", VulkanBackend.getLastError());
                return 0;
            }
            long instance = VulkanBackend.getInstance();
            long physicalDevice = VulkanBackend.getPhysicalDevice();
            long device = VulkanBackend.getDevice();
            long ctx = FSR3Native.createFSR3Context(instance, physicalDevice, device,
                width, height, outputWidth, outputHeight, true);
            return ctx;
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("nativeInitialize error: {}", e.getMessage());
            return 0;
        }
    }

    private void nativeProcess(long contextPtr, long cmdBuffer,
                                      long inputTexture, long outputTexture,
                                      long inputView, long outputView,
                                      int frameIndex, float jitterX, float jitterY,
                                      boolean depthInverted, boolean depthInfinite) {
        try {
            FSR3Native.updateFSR3Context(contextPtr, frameIndex, jitterX, jitterY);
            FSR3Native.dispatchFSR3(contextPtr, inputTexture, inputView, outputView, outputTexture);
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("nativeProcess error: {}", e.getMessage());
        }
    }

    private void nativeCleanup(long contextPtr) {
        try {
            FSR3Native.destroyFSR3Context(contextPtr);
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("nativeCleanup error: {}", e.getMessage());
        }
    }

    private boolean nativeIsInitialized() {
        try {
            return FSR3Native.isNativeLibraryLoaded();
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("nativeIsInitialized error: {}", e.getMessage());
            return false;
        }
    }

    private String nativeGetSDKVersion() {
        try {
            return FSR3Native.getSafeVersion();
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("nativeGetSDKVersion error: {}", e.getMessage());
            return "Unknown";
        }
    }
}
