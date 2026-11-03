package com.framegeneration.fsr3;


import java.util.concurrent.atomic.AtomicBoolean;

import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.backend.VulkanBackend;

/**
 * @brief FSR3SDKManager - manager for framegeneration
 * @details Provides functionality for the FSR3SDKManager module.
 */
public class FSR3SDKManager {

    private static volatile FSR3SDKManager instance;
    private static final Object LOCK = new Object();
    private static final AtomicBoolean sdkLibrariesLoaded = new AtomicBoolean(false);

    private int renderWidth = FSR3Constants.RESOLUTION_720P_WIDTH;
    private int renderHeight = FSR3Constants.RESOLUTION_720P_HEIGHT;
    private int displayWidth = FSR3Constants.DEFAULT_DISPLAY_WIDTH;
    private int displayHeight = FSR3Constants.DEFAULT_DISPLAY_HEIGHT;
    private FSR3QualityPreset qualityPreset = FSR3QualityPreset.QUALITY;
    private boolean frameGenerationEnabled = true;
    private boolean depthInverted = true;
    private boolean depthInfinite = true;

    private boolean sdkInitialized = false;
    private boolean contextCreated = false;
    private long contextHandle = 0;

    // Stored texture handles for frame generation after upscale dispatch
    private long lastColorTexture = 0;
    private long lastDepthTexture = 0;
    private long lastMotionVectorTexture = 0;
    private long lastOutputTexture = 0;

    // Last computed jitter values
    private float lastJitterX = 0.0f;
    private float lastJitterY = 0.0f;

    public enum FSR3QualityPreset {
        ULTRA_QUALITY(0),
        QUALITY(1),
        BALANCED(2),
        PERFORMANCE(3);

        private final int value;

        FSR3QualityPreset(int value) {
            this.value = value;
        }

        public int getValue() {
            return value;
        }
    }

    public static FSR3SDKManager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3SDKManager();
                }
            }
        }
        return instance;
    }

    public boolean initialize() {
        FSR3Logger.info("Initializing FSR3 SDK...");

        if (sdkInitialized) {
            FSR3Logger.warn("FSR3 SDK already initialized");
            return true;
        }

        if (!checkSDKAvailability()) {
            FSR3Logger.error("FSR3 SDK not available");
            FSR3Logger.error("Requirements:");
            FSR3Logger.error("  1. AMD FidelityFX SDK 2.1.1+");
            FSR3Logger.error("  2. ffx_fsr3_api.lib");
            FSR3Logger.error("  3. ffx_fsr3_api_vk.dll");
            return false;
        }

        boolean result = nativeInitialize();

        if (result) {
            sdkInitialized = true;
            FSR3Logger.info("[OK] FSR3 SDK initialized");
            FSR3Logger.info("   Render: {}x{}", renderWidth, renderHeight);
            FSR3Logger.info("   Display: {}x{}", displayWidth, displayHeight);
            FSR3Logger.info("   Quality: {}", qualityPreset);
            FSR3Logger.info("   FrameGen: {}", frameGenerationEnabled ? "enabled" : "disabled");
        } else {
            FSR3Logger.error("[FAIL] FSR3 SDK initialization failed");
        }

        return result;
    }

    /**
     * @deprecated This class is dead code — no other file in the codebase imports or
     *             references FSR3SDKManager. The DLLs it attempts to load
     *             ({@code ffx_fsr3_api} and {@code ffx_fsr3_api_vk}) do not exist
     *             anywhere in the project resources. The real FSR3 SDK integration
     *             goes through {@link com.framegeneration.fsr3.FSR3Native} and
     *             {@link com.framegeneration.fsr3.VulkanBackend} instead.
     *             <p>
     *             If this class is ever revived, the {@code checkSDKAvailability()}
     *             method must be updated to use
     *             {@link com.framegeneration.fsr3.SelfContainedNativeLoader#extractAndLoadLibrary(String)}
     *             instead of {@code System.loadLibrary()}.
     */
    private boolean checkSDKAvailability() {
        if (sdkLibrariesLoaded.get()) {
            return true;
        }
        synchronized (LOCK) {
            if (sdkLibrariesLoaded.get()) {
                return true;
            }
            // DEAD CODE: ffx_fsr3_api.dll and ffx_fsr3_api_vk.dll do not exist.
            // The original code called System.loadLibrary() which searches
            // java.library.path — these DLLs are not bundled in the JAR either.
            // Marking as permanently unavailable.
            FSR3Logger.error("FSR3SDKManager is dead code — ffx_fsr3_api.dll / ffx_fsr3_api_vk.dll do not exist");
            return false;
        }
    }

    public boolean createFSR3Context(
        long vulkanDevice,
        long vulkanPhysicalDevice,
        long vulkanInstance
    ) {
        if (!sdkInitialized) {
            FSR3Logger.error("FSR3 SDK not initialized");
            return false;
        }

        if (contextCreated) {
            FSR3Logger.warn("FSR3 context already created");
            return true;
        }

        FSR3Logger.info("Creating FSR3 context...");

        boolean result = nativeCreateContext(
            vulkanDevice,
            vulkanPhysicalDevice,
            vulkanInstance,
            renderWidth,
            renderHeight,
            displayWidth,
            displayHeight,
            qualityPreset.getValue(),
            frameGenerationEnabled,
            depthInverted,
            depthInfinite
        );

        if (result) {
            contextCreated = true;
            FSR3Logger.info("✅ FSR3 context created successfully");
        } else {
            FSR3Logger.error("❌ FSR3 context creation failed");
        }

        return result;
    }

    public boolean dispatchFSR3Frame(
        int colorTextureId,
        int depthTextureId,
        int motionVectorTextureId,
        int outputTextureId,
        float frameTimeDelta,
        long frameIndex,
        float jitterX,
        float jitterY
    ) {
        if (!contextCreated) {
            FSR3Logger.error("FSR3 context not created, cannot dispatch frame");
            return false;
        }

        return nativeDispatchFrame(
            colorTextureId,
            depthTextureId,
            motionVectorTextureId,
            outputTextureId,
            frameTimeDelta,
            frameIndex,
            jitterX,
            jitterY
        );
    }

    public boolean generateFrame(long frameIndex) {
        if (!contextCreated) {
            FSR3Logger.error("FSR3 context not created, cannot generate frame");
            return false;
        }

        if (!frameGenerationEnabled) {
            return true;
        }

        return nativeGenerateFrame(frameIndex);
    }

    public void setQualityPreset(FSR3QualityPreset preset) {
        FSR3QualityPreset old = this.qualityPreset;
        this.qualityPreset = preset;

        FSR3Logger.info("FSR3 quality preset changed: {} -> {}", old, preset);

        if (contextCreated) {
            FSR3Logger.info("Quality preset changed, recreating FSR3 context");
            destroyContext();
            recreateContextAfterChange();
        }
    }

    public void setFrameGenerationEnabled(boolean enabled) {
        boolean old = this.frameGenerationEnabled;
        this.frameGenerationEnabled = enabled;

        FSR3Logger.info("FSR3 frame generation changed: {} -> {}", old ? "enabled" : "disabled", enabled ? "enabled" : "disabled");

        if (contextCreated) {
            FSR3Logger.info("Frame generation changed, recreating FSR3 context");
            destroyContext();
            recreateContextAfterChange();
        }
    }

    public void setRenderSize(int width, int height) {
        this.renderWidth = width;
        this.renderHeight = height;

        FSR3Logger.info("FSR3 render size changed: {}x{}", width, height);

        if (contextCreated) {
            FSR3Logger.info("Render size changed, recreating FSR3 context");
            destroyContext();
            recreateContextAfterChange();
        }
    }

    public void setDisplaySize(int width, int height) {
        this.displayWidth = width;
        this.displayHeight = height;

        FSR3Logger.info("FSR3 display size changed: {}x{}", width, height);

        if (contextCreated) {
            FSR3Logger.info("Display size changed, recreating FSR3 context");
            destroyContext();
            recreateContextAfterChange();
        }
    }

    public void destroyContext() {
        if (!contextCreated) {
            return;
        }

        FSR3Logger.info("Destroying FSR3 context...");

        nativeDestroyContext();

        contextCreated = false;
        FSR3Logger.info("FSR3 context destroyed");
    }

    /**
     * Re-create the FSR3 context after a settings change destroyed it.
     * Uses the current saved state (render size, display size, quality, etc.)
     * and the VulkanBackend handles to recreate the context.
     */
    private void recreateContextAfterChange() {
        FSR3Logger.info("Recreating FSR3 context after settings change");

        // Verify VulkanBackend is still available
        if (!VulkanBackend.isInitialized()) {
            FSR3Logger.warn("Cannot recreate context: VulkanBackend not initialized");
            contextHandle = 0;
            contextCreated = false;
            return;
        }

        // Re-initialize native layer if needed
        if (!sdkInitialized) {
            FSR3Logger.info("Re-initializing SDK native layer");
            if (!nativeInitialize()) {
                FSR3Logger.error("Failed to re-initialize SDK native layer");
                contextHandle = 0;
                contextCreated = false;
                return;
            }
            sdkInitialized = true;
        }

        // Re-create the context with current saved state
        boolean result = nativeCreateContext(
            0, 0, 0, // VulkanBackend handles are fetched internally by nativeCreateContext
            renderWidth,
            renderHeight,
            displayWidth,
            displayHeight,
            qualityPreset.getValue(),
            frameGenerationEnabled,
            depthInverted,
            depthInfinite
        );

        if (result) {
            FSR3Logger.info("FSR3 context recreated successfully after settings change");
            FSR3Logger.info("   Render: {}x{}", renderWidth, renderHeight);
            FSR3Logger.info("   Display: {}x{}", displayWidth, displayHeight);
            FSR3Logger.info("   Quality: {}", qualityPreset);
            FSR3Logger.info("   FrameGen: {}", frameGenerationEnabled ? "enabled" : "disabled");
        } else {
            FSR3Logger.error("Failed to recreate FSR3 context after settings change");
        }
    }

    public void cleanup() {
        FSR3Logger.info("Cleaning up FSR3 SDK...");

        if (contextCreated) {
            destroyContext();
        }

        if (sdkInitialized) {
            nativeCleanup();
            sdkInitialized = false;
        }

        FSR3Logger.info("FSR3 SDK cleaned up");

        if (instance != null) {
            instance = null;
        }
    }

    public String getStatusInfo() {
        StringBuilder sb = new StringBuilder();
        sb.append("FSR3 Status:\n");
        sb.append("  SDK Initialized: ").append(sdkInitialized ? "✅" : "❌").append("\n");
        sb.append("  Context Created: ").append(contextCreated ? "✅" : "❌").append("\n");
        sb.append("  Render Size: ").append(renderWidth).append("x").append(renderHeight).append("\n");
        sb.append("  Display Size: ").append(displayWidth).append("x").append(displayHeight).append("\n");
        sb.append("  Quality Preset: ").append(qualityPreset).append("\n");
        sb.append("  Frame Generation: ").append(frameGenerationEnabled ? "enabled" : "disabled").append("\n");
        sb.append("  Depth Inverted: ").append(depthInverted).append("\n");
        sb.append("  Depth Infinite: ").append(depthInfinite);
        return sb.toString();
    }

    private boolean nativeInitialize() {
        try {
            return VulkanBackend.initialize();
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("FSR3SDKManager native initialize failed: {}", e.getMessage());
            return false;
        }
    }

    private boolean nativeCreateContext(
        long vulkanDevice,
        long vulkanPhysicalDevice,
        long vulkanInstance,
        int renderWidth,
        int renderHeight,
        int displayWidth,
        int displayHeight,
        int qualityPreset,
        boolean frameGenerationEnabled,
        boolean depthInverted,
        boolean depthInfinite
    ) {
        try {
            if (!VulkanBackend.isInitialized()) {
                FSR3Logger.error("FSR3SDKManager: VulkanBackend not initialized before context creation");
                return false;
            }
            long instance = VulkanBackend.getInstance();
            long physicalDevice = VulkanBackend.getPhysicalDevice();
            long device = VulkanBackend.getDevice();
            contextHandle = FSR3Native.createFSR3Context(
                instance, physicalDevice, device,
                renderWidth, renderHeight,
                displayWidth, displayHeight,
                frameGenerationEnabled
            );
            return contextHandle != 0;
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("FSR3SDKManager native createContext failed: {}", e.getMessage());
            contextHandle = 0;
            return false;
        }
    }

    private boolean nativeDispatchFrame(
        int colorTextureId,
        int depthTextureId,
        int motionVectorTextureId,
        int outputTextureId,
        float frameTimeDelta,
        long frameIndex,
        float jitterX,
        float jitterY
    ) {
        if (contextHandle == 0) {
            FSR3Logger.warn("FSR3 context handle is zero, using fallback dispatch");
            return dispatchFrameFallback(colorTextureId, depthTextureId, motionVectorTextureId,
                outputTextureId, frameTimeDelta, frameIndex, jitterX, jitterY);
        }
        try {
            // Store texture handles for subsequent generateFrame calls
            lastColorTexture = colorTextureId;
            lastDepthTexture = depthTextureId;
            lastMotionVectorTexture = motionVectorTextureId;
            lastOutputTexture = outputTextureId;

            // Compute actual jitter from native context
            float[] jitter = FSR3Native.getJitterOffsetSafe(contextHandle, (int) frameIndex);
            lastJitterX = jitter[0];
            lastJitterY = jitter[1];

            FSR3Native.updateFSR3Context(contextHandle, (int) frameIndex, jitter[0], jitter[1]);
            boolean result = FSR3Native.dispatchFSR3(
                contextHandle, colorTextureId, depthTextureId,
                motionVectorTextureId, outputTextureId);
            if (!result) {
                FSR3Logger.warn("FSR3 dispatch returned false");
            }
            return result;
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("FSR3SDKManager native dispatchFrame failed: {}", e.getMessage());
            return dispatchFrameFallback(colorTextureId, depthTextureId, motionVectorTextureId,
                outputTextureId, frameTimeDelta, frameIndex, jitterX, jitterY);
        } catch (Exception e) {
            FSR3Logger.warn("FSR3SDKManager dispatchFrame error: {}", e.getMessage());
            return dispatchFrameFallback(colorTextureId, depthTextureId, motionVectorTextureId,
                outputTextureId, frameTimeDelta, frameIndex, jitterX, jitterY);
        }
    }

    private boolean dispatchFrameFallback(
        int colorTextureId,
        int depthTextureId,
        int motionVectorTextureId,
        int outputTextureId,
        float frameTimeDelta,
        long frameIndex,
        float jitterX,
        float jitterY
    ) {
        FSR3Logger.debug("Using Java FSR1 fallback dispatch (EASU+RCAS)");
        return performJavaFallbackUpscale(colorTextureId, outputTextureId);
    }

    private boolean performJavaFallbackUpscale(int colorTextureId, int outputTextureId) {
        try {
            FSR3Logger.info("Performing Java fallback upscale");
            // Try FSR1OfficialAPI first (real EASU+RCAS upscale)
            try {
                FSR1OfficialAPI fsr1 = new FSR1OfficialAPI();
                boolean inited = fsr1.initialize(renderWidth, renderHeight, displayWidth, displayHeight);
                if (inited) {
                    boolean result = fsr1.dispatch(colorTextureId, outputTextureId);
                    fsr1.cleanup();
                    if (result) {
                        FSR3Logger.info("FSR1 fallback upscale succeeded");
                        return true;
                    }
                    FSR3Logger.warn("FSR1 fallback dispatch returned false, falling back to GL blit");
                } else {
                    FSR3Logger.warn("FSR1 fallback init failed, falling back to GL blit");
                }
            } catch (Exception fsr1Ex) {
                FSR3Logger.warn("FSR1 fallback error: {}, falling back to GL blit", fsr1Ex.getMessage());
            }

            // Absolute last resort: GL blit (copy, no real upscaling)
            FSR3Logger.info("Using GL blit as last-resort fallback");
            int tempFBO = org.lwjgl.opengl.GL30.glGenFramebuffers();
            org.lwjgl.opengl.GL30.glBindFramebuffer(org.lwjgl.opengl.GL30.GL_READ_FRAMEBUFFER, tempFBO);
            org.lwjgl.opengl.GL32.glFramebufferTexture(org.lwjgl.opengl.GL30.GL_READ_FRAMEBUFFER,
                org.lwjgl.opengl.GL30.GL_COLOR_ATTACHMENT0, colorTextureId, 0);

            int tempOutFBO = org.lwjgl.opengl.GL30.glGenFramebuffers();
            org.lwjgl.opengl.GL30.glBindFramebuffer(org.lwjgl.opengl.GL30.GL_DRAW_FRAMEBUFFER, tempOutFBO);
            org.lwjgl.opengl.GL32.glFramebufferTexture(org.lwjgl.opengl.GL30.GL_DRAW_FRAMEBUFFER,
                org.lwjgl.opengl.GL30.GL_COLOR_ATTACHMENT0, outputTextureId, 0);

            org.lwjgl.opengl.GL30.glBlitFramebuffer(
                0, 0, renderWidth, renderHeight,
                0, 0, displayWidth, displayHeight,
                org.lwjgl.opengl.GL11.GL_COLOR_BUFFER_BIT, org.lwjgl.opengl.GL11.GL_LINEAR);

            org.lwjgl.opengl.GL30.glDeleteFramebuffers(tempFBO);
            org.lwjgl.opengl.GL30.glDeleteFramebuffers(tempOutFBO);
            org.lwjgl.opengl.GL30.glBindFramebuffer(org.lwjgl.opengl.GL30.GL_FRAMEBUFFER, 0);

            return true;
        } catch (Exception e) {
            FSR3Logger.warn("Java fallback upscale error: {}", e.getMessage());
            return false;
        }
    }

    private boolean nativeGenerateFrame(long frameIndex) {
        if (contextHandle == 0) {
            FSR3Logger.warn("FSR3 context handle is zero, using fallback generateFrame");
            return generateFrameFallback(frameIndex);
        }
        try {
            // Compute actual jitter values from native context
            float[] jitter = FSR3Native.getJitterOffsetSafe(contextHandle, (int) frameIndex);
            lastJitterX = jitter[0];
            lastJitterY = jitter[1];

            FSR3Native.updateFSR3Context(contextHandle, (int) frameIndex, jitter[0], jitter[1]);

            // Call actual native frame generation if texture handles are available
            if (lastColorTexture != 0 && lastOutputTexture != 0) {
                long result = FSR3Native.generateFrame(
                    lastColorTexture, lastDepthTexture, lastOutputTexture);
                if (result != 0) {
                    FSR3Logger.debug("Native generateFrame succeeded for frame {}", frameIndex);
                    return true;
                } else {
                    FSR3Logger.warn("Native generateFrame returned 0 for frame {}", frameIndex);
                    return generateFrameFallback(frameIndex);
                }
            } else {
                FSR3Logger.debug("No texture handles available for generateFrame (frame {}), " +
                    "dispatchFSR3Frame must be called first", frameIndex);
                return generateFrameFallback(frameIndex);
            }
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("FSR3SDKManager native generateFrame failed: {}", e.getMessage());
            return generateFrameFallback(frameIndex);
        } catch (Exception e) {
            FSR3Logger.warn("FSR3SDKManager generateFrame error: {}", e.getMessage());
            return generateFrameFallback(frameIndex);
        }
    }

    private boolean generateFrameFallback(long frameIndex) {
        FSR3Logger.warn("Frame generation fallback for frame {} - native generation unavailable, skipping", frameIndex);
        // Frame generation requires native SDK - cannot be done in pure Java
        // Return false to indicate the frame was NOT generated
        return false;
    }

    private void nativeDestroyContext() {
        if (contextHandle == 0) {
            return;
        }
        try {
            FSR3Native.destroyFSR3Context(contextHandle);
            contextHandle = 0;
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("FSR3SDKManager native destroyContext error: {}", e.getMessage());
        }
    }

    private void nativeCleanup() {
        try {
            FSR3Native.shutdown();
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("FSR3SDKManager native cleanup error: {}", e.getMessage());
        }
    }
}
