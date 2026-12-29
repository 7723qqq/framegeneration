package com.framegeneration.fsr3.official;

import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3CameraJitter;
import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Native;

/**
 * P1-3: FSR3 Official SDK Optical Flow & Frame Interpolation Integration
 *
 * Wraps the FFX SDK optical flow and frame interpolation JNI functions
 * in fsr3_sdk_official.cpp, providing GPU-accelerated optical flow computation
 * and AMD AFMF-style frame interpolation.
 *
 * Initialization flow:
 *   1. Initialize the shared Vulkan backend and obtain its device handles
 *   2. FSR3OfficialFrameGen.initialize() creates the real OF/FI contexts
 *   3. Per frame: processFrame() records feed → prepare → OF → FI → present-back
 *
 * This replaces the homebrew CPU-based optical flow in FSROpticalFlow.java.
 */
public class FSR3OfficialFrameGen {

    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/OfficialFrameGen");

    private static class Holder {
        private static final FSR3OfficialFrameGen INSTANCE = new FSR3OfficialFrameGen();
    }

    private volatile boolean vkStateSet = false;
    private volatile boolean opticalFlowInitialized = false;
    private volatile boolean frameInterpolationInitialized = false;
    private volatile boolean initialized = false;

    private int renderWidth = 0;
    private int renderHeight = 0;
    private int displayWidth = 0;
    private int displayHeight = 0;

    private FSR3OfficialFrameGen() {}

    public static FSR3OfficialFrameGen getInstance() {
        return Holder.INSTANCE;
    }

    /**
     * Initialize the FFX SDK optical flow and frame interpolation contexts.
     * Must be called AFTER VulkanBackend.initialize() has succeeded.
     *
     * @param renderW Render resolution width (low-res)
     * @param renderH Render resolution height (low-res)
     * @param displayW Display resolution width (output)
     * @param displayH Display resolution height (output)
     * @return true if both optical flow and frame interpolation were initialized successfully
     */
    public synchronized boolean initialize(int renderW, int renderH, int displayW, int displayH) {
        long[] handles = FSR3Native.getVulkanBackendHandles();
        if (handles == null || handles.length < 4
                || handles[0] == 0 || handles[1] == 0 || handles[2] == 0) {
            LOGGER.error("Cannot initialize official frame generation: backend handles not ready");
            return false;
        }
        return initializeFromHandles(handles[0], handles[1], handles[2], (int) handles[3],
            renderW, renderH, displayW, displayH);
    }

    /**
     * Compute optical flow using the FFX SDK GPU pipeline.
     * Should be called once per frame, BEFORE dispatchFrameInterpolation().
     *
     * @param colorImage manager-owned current-frame VkImageView (display resolution)
     * @param reset true on the first frame or after a scene change
     * @return true if optical flow was computed successfully
     */
    public boolean computeOpticalFlow(long colorImage, boolean reset) {
        if (!initialized || !opticalFlowInitialized) {
            return false;
        }

        try {
            return FSR3Native.nativeComputeOpticalFlowOfficial(0L, colorImage, reset);
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("computeOpticalFlow native not found: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            LOGGER.error("computeOpticalFlow failed: {}", e.getMessage());
            return false;
        }
    }

    /**
     * Prepare current-frame depth, motion vectors, camera data, and jitter for FFX.
     * All time values are milliseconds and the vertical FOV is radians.
     */
    public boolean prepareFrame(long depthImage, long motionVectorImage,
            float jitterX, float jitterY, float frameTimeDeltaMs,
            float cameraNear, float cameraFar, float cameraFovVerticalRadians,
            FSR3CameraJitter.CameraTransform cameraTransform, long frameId) {
        if (!initialized || !frameInterpolationInitialized) {
            return false;
        }
        try {
            return FSR3Native.nativePrepareFrameForInterpolation(
                depthImage, motionVectorImage, jitterX, jitterY, frameTimeDeltaMs,
                cameraNear, cameraFar, cameraFovVerticalRadians,
                cameraTransform.position().x, cameraTransform.position().y, cameraTransform.position().z,
                cameraTransform.up().x, cameraTransform.up().y, cameraTransform.up().z,
                cameraTransform.right().x, cameraTransform.right().y, cameraTransform.right().z,
                cameraTransform.forward().x, cameraTransform.forward().y, cameraTransform.forward().z,
                frameId);
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("prepareFrame native not found: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            LOGGER.error("prepareFrame failed: {}", e.getMessage());
            return false;
        }
    }

    /**
     * Executes the complete current-frame chain in one native command buffer.
     */
    public boolean processFrame(long sharedOutput, long depthImage, long motionVectorImage,
            float jitterX, float jitterY, float frameTimeDeltaMs, long frameId, boolean reset,
            float cameraNear, float cameraFar, float cameraFovVerticalRadians,
            FSR3CameraJitter.CameraTransform cameraTransform) {
        if (!initialized || !opticalFlowInitialized || !frameInterpolationInitialized) {
            return false;
        }
        try {
            return FSR3Native.nativeProcessOfficialFrameInterpolation(
                sharedOutput, depthImage, motionVectorImage,
                jitterX, jitterY, frameTimeDeltaMs, frameId, reset,
                cameraNear, cameraFar, cameraFovVerticalRadians,
                cameraTransform.position().x, cameraTransform.position().y, cameraTransform.position().z,
                cameraTransform.up().x, cameraTransform.up().y, cameraTransform.up().z,
                cameraTransform.right().x, cameraTransform.right().y, cameraTransform.right().z,
                cameraTransform.forward().x, cameraTransform.forward().y, cameraTransform.forward().z);
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("processFrame native not found: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            LOGGER.error("processFrame failed: {}", e.getMessage());
            return false;
        }
    }

    /**
     * Dispatch the FFX SDK frame interpolation to generate an interpolated frame.
     * Should be called after computeOpticalFlow().
     *
     * @param commandBuffer Vulkan command buffer handle (0 = use internal)
     * @param currentBackBuffer manager-owned current-frame VkImageView
     * @param hudlessColor optional HUD-less VkImageView (must be 0 in this pipeline)
     * @param outputImage manager-owned interpolated-output VkImageView
     * @param frameTimeDelta Time between frames in milliseconds
     * @param frameId Current frame index
     * @param reset true to reset the interpolation state
     * @return true if frame interpolation was dispatched successfully
     */
    public boolean dispatchFrameInterpolation(long commandBuffer, long currentBackBuffer,
            long hudlessColor, long outputImage, float frameTimeDelta, long frameId, boolean reset,
            float cameraNear, float cameraFar, float cameraFov) {
        if (!initialized || !frameInterpolationInitialized) {
            return false;
        }

        try {
            return FSR3Native.nativeDispatchFrameInterpolationOfficial(
                commandBuffer, currentBackBuffer, hudlessColor, outputImage,
                frameTimeDelta, frameId, reset,
                cameraNear, cameraFar, cameraFov);
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("dispatchFrameInterpolation native not found: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            LOGGER.error("dispatchFrameInterpolation failed: {}", e.getMessage());
            return false;
        }
    }

    /**
     * Convenience: dispatch frame interpolation using default values.
     * Uses 0 for optional parameters and auto-calculates frame time.
     *
     * @param currentBackBuffer Vulkan image handle of current frame
     * @param outputImage Vulkan image handle for output
     * @param frameTimeMs Frame time in milliseconds
     * @return true if dispatched successfully
     */
    public boolean dispatchFrameInterpolationSimple(long currentBackBuffer, long outputImage, float frameTimeMs) {
        var snapshot = com.framegeneration.fsr3.FSR3CameraJitter.getCurrentFrameSnapshot();
        if (snapshot == null || !snapshot.camera().valid()) {
            return false;
        }
        return dispatchFrameInterpolation(
            0L, currentBackBuffer, 0L, outputImage,
            frameTimeMs, snapshot.frameId(), snapshot.reset(),
            snapshot.camera().nearPlane(), snapshot.camera().farPlane(),
            snapshot.camera().verticalFovRadians());
    }

    /**
     * Get the optical flow vector texture handle produced by computeOpticalFlow().
     * The output uses ceil(displayWidth/8) x ceil(displayHeight/8).
     * Format: RG16_SINT (16-bit signed integer per channel).
     *
     * @return Vulkan image handle of the optical flow vector texture, or 0 if not initialized
     */
    public long getOpticalFlowVectorImage() {
        if (!initialized || !opticalFlowInitialized) {
            return 0L;
        }
        try {
            return FSR3Native.nativeGetOpticalFlowVectorImage();
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("nativeGetOpticalFlowVectorImage native not found: {}", e.getMessage());
            return 0L;
        } catch (Exception e) {
            LOGGER.error("nativeGetOpticalFlowVectorImage failed: {}", e.getMessage());
            return 0L;
        }
    }

    /**
     * Get the Scene Change Detection texture from optical flow.
     * Format: 3x1 R32_UINT scene-change data.
     *
     * @return Vulkan image handle of the SCD texture, or 0 if not initialized
     */
    public long getOpticalFlowSCDImage() {
        if (!initialized || !opticalFlowInitialized) {
            return 0L;
        }
        try {
            return FSR3Native.nativeGetOpticalFlowSCDImage();
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("nativeGetOpticalFlowSCDImage native not found: {}", e.getMessage());
            return 0L;
        } catch (Exception e) {
            LOGGER.error("nativeGetOpticalFlowSCDImage failed: {}", e.getMessage());
            return 0L;
        }
    }

    /**
     * Check if the optical flow context is initialized.
     */
    public boolean isOpticalFlowInitialized() {
        if (!initialized) return false;
        try {
            return FSR3Native.nativeIsOpticalFlowInitialized();
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("nativeIsOpticalFlowInitialized native not found: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            return false;
        }
    }

    public boolean isFrameInterpolationInitialized() {
        if (!initialized) return false;
        try {
            return FSR3Native.nativeIsFrameInterpolationInitialized();
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("nativeIsFrameInterpolationInitialized native not found: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            return false;
        }
    }

    public boolean isOfficialFrameGenerationInitialized() {
        if (!initialized) return false;
        try {
            return FSR3Native.nativeIsOfficialFrameGenerationInitialized();
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("nativeIsOfficialFrameGenerationInitialized native not found: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            return false;
        }
    }

    public boolean isInitialized() {
        return initialized;
    }

    /**
     * Clean up all FFX SDK contexts and release resources.
     * Called during shutdown.
     */
    public synchronized void cleanup() {
        if (!initialized && !frameInterpolationInitialized && !opticalFlowInitialized) {
            return;
        }
        LOGGER.info("Cleaning up FSR3OfficialFrameGen...");
        Throwable failure = null;
        boolean fiDestroyed = false;
        boolean ofDestroyed = false;

        try {
            fiDestroyed = FSR3Native.nativeFrameInterpolationDestroy();
            if (!fiDestroyed) {
                failure = new IllegalStateException("nativeFrameInterpolationDestroy returned false");
            }
        } catch (Throwable t) {
            failure = t;
            LOGGER.error("nativeFrameInterpolationDestroy failed: {}", t.getMessage());
        }

        try {
            ofDestroyed = FSR3Native.nativeOpticalFlowDestroy();
            if (!ofDestroyed && failure == null) {
                failure = new IllegalStateException("nativeOpticalFlowDestroy returned false");
            }
        } catch (Throwable t) {
            if (failure == null) failure = t;
            else failure.addSuppressed(t);
            LOGGER.error("nativeOpticalFlowDestroy failed: {}", t.getMessage());
        }

        if (fiDestroyed || ofDestroyed) {
            try {
                frameInterpolationInitialized = FSR3Native.nativeIsFrameInterpolationInitialized();
                opticalFlowInitialized = FSR3Native.nativeIsOpticalFlowInitialized();
                initialized = frameInterpolationInitialized || opticalFlowInitialized;
                vkStateSet = initialized;
            } catch (Throwable t) {
                if (failure == null) failure = t;
                else failure.addSuppressed(t);
            }
        }

        if (failure != null || initialized) {
            throw new IllegalStateException("FSR3OfficialFrameGen cleanup did not complete", failure);
        }
        LOGGER.info("FSR3OfficialFrameGen cleanup completed");
    }

    public int getRenderWidth() { return renderWidth; }
    public int getRenderHeight() { return renderHeight; }
    public int getDisplayWidth() { return displayWidth; }
    public int getDisplayHeight() { return displayHeight; }

    /**
     * @return true when initialized for exactly these dimensions
     */
    public synchronized boolean isInitializedFor(int renderW, int renderH, int displayW, int displayH) {
        return initialized && renderWidth == renderW && renderHeight == renderH
            && displayWidth == displayW && displayHeight == displayH;
    }

    /**
     * Initializes the FFX SDK contexts against explicit Vulkan handles (the
     * device the zero-copy pipeline runs on) instead of the VulkanBackend
     * facade. Safe to call repeatedly: returns true immediately when already
     * initialized for the same dimensions, rebuilds otherwise.
     *
     * @return true when both contexts are ready afterwards
     */
    public synchronized boolean initializeFromHandles(long vkDevice, long vkPhysicalDevice,
            long vkQueue, int queueFamilyIndex,
            int renderW, int renderH, int displayW, int displayH) {
        if (isInitializedFor(renderW, renderH, displayW, displayH)) {
            return true;
        }
        if (initialized) {
            cleanup();
        }
        if (vkDevice == 0 || vkPhysicalDevice == 0 || vkQueue == 0) {
            LOGGER.error("Cannot initialize official frame generation: invalid Vulkan handles");
            return false;
        }

        this.renderWidth = renderW;
        this.renderHeight = renderH;
        this.displayWidth = displayW;
        this.displayHeight = displayH;

        LOGGER.info("=== Initializing official frame generation from backend handles ===");
        LOGGER.info("  Render: {}x{}  Display: {}x{}", renderW, renderH, displayW, displayH);

        boolean depthInverted = FSR3Config.isDepthInverted();
        try {
            boolean success = FSR3Native.nativeInitializeOfficialFrameGeneration(
                vkDevice, vkPhysicalDevice, vkQueue, queueFamilyIndex,
                renderW, renderH, displayW, displayH,
                false, depthInverted, false, false);
            if (!success) {
                LOGGER.error("nativeInitializeOfficialFrameGeneration returned false");
                return false;
            }
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("nativeInitializeOfficialFrameGeneration not found: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            LOGGER.error("nativeInitializeOfficialFrameGeneration failed: {}", e.getMessage());
            return false;
        }

        vkStateSet = true;
        opticalFlowInitialized = true;
        frameInterpolationInitialized = true;
        initialized = true;
        LOGGER.info("=== Official frame generation ready ===");
        return true;
    }
}
