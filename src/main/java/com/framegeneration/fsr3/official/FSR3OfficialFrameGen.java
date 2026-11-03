package com.framegeneration.fsr3.official;

import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Native;
import com.framegeneration.fsr3.backend.VulkanBackend;

/**
 * P1-3: FSR3 Official SDK Optical Flow & Frame Interpolation Integration
 *
 * Wraps the FFX SDK optical flow and frame interpolation JNI functions
 * in fsr3_sdk_official.cpp, providing GPU-accelerated optical flow computation
 * and AMD AFMF-style frame interpolation.
 *
 * Initialization flow:
 *   1. VulkanBackend.initialize() — get device handles
 *   2. FSR3OfficialFrameGen.initialize() — set Vk state + create OF/FI contexts
 *   3. Per frame: computeOpticalFlow() → dispatchFrameInterpolation()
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
        if (initialized) {
            LOGGER.info("FSR3OfficialFrameGen already initialized");
            return true;
        }

        this.renderWidth = renderW;
        this.renderHeight = renderH;
        this.displayWidth = displayW;
        this.displayHeight = displayH;

        LOGGER.info("=== Initializing FSR3 Official SDK Frame Gen ===");
        LOGGER.info("  Render: {}x{}  Display: {}x{}", renderW, renderH, displayW, displayH);

        // Step 1: Get Vulkan handles from VulkanBackend
        long vkDevice = VulkanBackend.getDevice();
        long vkPhysicalDevice = VulkanBackend.getPhysicalDevice();
        long vkCommandBuffer = VulkanBackend.getCurrentCommandBuffer();

        if (vkDevice == 0 || vkPhysicalDevice == 0) {
            LOGGER.error("Invalid Vulkan handles: device={}, physDevice={}",
                vkDevice, vkPhysicalDevice);
            return false;
        }

        // Step 2: Set Vulkan state in JNI (tells fsr3_sdk_official.cpp what device to use)
        if (!setVulkanState(vkDevice, vkPhysicalDevice, vkCommandBuffer)) {
            LOGGER.error("Failed to set Vulkan state");
            return false;
        }

        // Step 3: Create optical flow context
        if (!createOpticalFlowContext(renderW, renderH)) {
            LOGGER.error("Failed to create optical flow context");
            cleanup();
            return false;
        }

        // Step 4: Create frame interpolation context
        boolean depthInverted = FSR3Config.isDepthInverted();
        boolean hdrEnabled = false;
        if (!createFrameInterpolationContext(renderW, renderH, displayW, displayH, depthInverted, hdrEnabled)) {
            LOGGER.error("Failed to create frame interpolation context");
            cleanup();
            return false;
        }

        initialized = true;
        LOGGER.info("=== FSR3 Official SDK Frame Gen Ready ===");
        return true;
    }

    /**
     * Set Vulkan device/physical device/command buffer handles in the JNI layer.
     * This is the entry point for fsr3_sdk_official.cpp to access Minecraft's Vulkan instance.
     */
    private boolean setVulkanState(long device, long physicalDevice, long commandBuffer) {
        try {
            FSR3Native.nativeOfficialSetVkState(device, physicalDevice, commandBuffer);
            vkStateSet = true;
            LOGGER.info("Vulkan state set: device=0x{}, physDevice=0x{}, cmdBuf=0x{}",
                Long.toHexString(device), Long.toHexString(physicalDevice), Long.toHexString(commandBuffer));
            return true;
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("nativeOfficialSetVkState not found: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            LOGGER.error("nativeOfficialSetVkState failed: {}", e.getMessage());
            return false;
        }
    }

    /**
     * Create the FFX SDK optical flow context for GPU-accelerated motion estimation.
     */
    private boolean createOpticalFlowContext(int width, int height) {
        try {
            boolean success = FSR3Native.nativeOpticalFlowCreate(width, height);
            if (success) {
                opticalFlowInitialized = true;
                LOGGER.info("Optical flow context created: {}x{}", width, height);
            } else {
                LOGGER.error("nativeOpticalFlowCreate returned false");
            }
            return success;
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("nativeOpticalFlowCreate not found: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            LOGGER.error("nativeOpticalFlowCreate failed: {}", e.getMessage());
            return false;
        }
    }

    /**
     * Create the FFX SDK frame interpolation context.
     */
    private boolean createFrameInterpolationContext(int renderW, int renderH,
            int displayW, int displayH, boolean depthInverted, boolean hdrEnabled) {
        try {
            boolean success = FSR3Native.nativeFrameInterpolationCreate(
                renderW, renderH, displayW, displayH, depthInverted, hdrEnabled);
            if (success) {
                frameInterpolationInitialized = true;
                LOGGER.info("Frame interpolation context created: render={}x{} display={}x{} depthInverted={} hdr={}",
                    renderW, renderH, displayW, displayH, depthInverted, hdrEnabled);
            } else {
                LOGGER.error("nativeFrameInterpolationCreate returned false");
            }
            return success;
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("nativeFrameInterpolationCreate not found: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            LOGGER.error("nativeFrameInterpolationCreate failed: {}", e.getMessage());
            return false;
        }
    }

    /**
     * Compute optical flow using the FFX SDK GPU pipeline.
     * Should be called once per frame, BEFORE dispatchFrameInterpolation().
     *
     * @param colorImage GL texture ID of the current rendered frame (low-res)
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
     * Dispatch the FFX SDK frame interpolation to generate an interpolated frame.
     * Should be called after computeOpticalFlow().
     *
     * @param commandBuffer Vulkan command buffer handle (0 = use internal)
     * @param currentBackBuffer GL texture ID of the current back buffer (display-res)
     * @param hudlessColor GL texture ID of HUD-less frame (optional, can be 0)
     * @param outputImage GL texture ID for the interpolated output
     * @param frameTimeDelta Time between frames in seconds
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
            long dilatedDepth = 0;
            long dilatedMotion = 0;
            try {
                dilatedDepth = FSR3Native.nativeGetDilatedDepthImage();
                dilatedMotion = FSR3Native.nativeGetDilatedMotionVectorsImage();
                if (dilatedDepth != 0 || dilatedMotion != 0) {
                    FSR3Native.nativeSetDilatedResources(dilatedDepth, dilatedMotion);
                    LOGGER.debug("Dilated resources set: depth=0x{}, motion=0x{}",
                        Long.toHexString(dilatedDepth), Long.toHexString(dilatedMotion));
                } else {
                    LOGGER.debug("No dilated resources available from upscaler — FI will degrade gracefully");
                }
            } catch (UnsatisfiedLinkError e) {
                LOGGER.warn("Dilated resources native not found: {}", e.getMessage());
            } catch (Exception e) {
                LOGGER.warn("Could not get dilated resources: {}", e.getMessage());
            }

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
        return dispatchFrameInterpolation(
            0L, currentBackBuffer, 0L, outputImage,
            frameTimeMs / 1000.0f,  // convert ms to seconds
            System.currentTimeMillis() & 0xFFFF,
            false,
            0.1f, 1000.0f, 1.0472f); // camera defaults
    }

    /**
     * Get the optical flow vector texture handle produced by computeOpticalFlow().
     * The output is at half render resolution (renderW/2 x renderH/2).
     * Format: RG16_SFLOAT (16-bit float per channel).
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
     * Format: R8_UNORM (single byte per pixel).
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
        LOGGER.info("Cleaning up FSR3OfficialFrameGen...");

        try {
            if (frameInterpolationInitialized) {
                FSR3Native.nativeFrameInterpolationDestroy();
                frameInterpolationInitialized = false;
                LOGGER.info("Frame interpolation context destroyed");
            }
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("nativeFrameInterpolationDestroy native not found: {}", e.getMessage());
        } catch (Exception e) {
            LOGGER.error("nativeFrameInterpolationDestroy failed: {}", e.getMessage());
        }

        try {
            if (opticalFlowInitialized) {
                FSR3Native.nativeOpticalFlowDestroy();
                opticalFlowInitialized = false;
                LOGGER.info("Optical flow context destroyed");
            }
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("nativeOpticalFlowDestroy native not found: {}", e.getMessage());
        } catch (Exception e) {
            LOGGER.error("nativeOpticalFlowDestroy failed: {}", e.getMessage());
        }

        vkStateSet = false;
        initialized = false;

        try {
            FSR3Native.nativeCleanupOfficialFrameGeneration();
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("nativeCleanupOfficialFrameGeneration not found: {}", e.getMessage());
        } catch (Exception e) {
            LOGGER.error("nativeCleanupOfficialFrameGeneration failed: {}", e.getMessage());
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
                true, depthInverted, false, false);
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
