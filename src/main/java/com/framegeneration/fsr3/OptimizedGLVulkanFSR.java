package com.framegeneration.fsr3;

import com.framegeneration.config.FSR3Config;
import com.framegeneration.fsr3.fallback.FSR3FallbackManager;
import com.framegeneration.fsr3.degradation.DegradationManager;
import com.framegeneration.fsr3.fsr4.FSR4Manager;
import com.framegeneration.mixin.RenderTargetAccessor;
import com.mojang.blaze3d.pipeline.RenderTarget;
import com.mojang.blaze3d.platform.Window;
import com.mojang.blaze3d.systems.RenderSystem;
import net.minecraft.client.Minecraft;

import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL30;

/**
 * Optimized FSR pipeline with Vulkan-GL zero-copy interop and frame generation.
 * <p>
 * This is the main entry point (singleton) that delegates configuration to
 * {@link OptimizedFSRConfig}, frame pacing to {@link OptimizedFSRFramePacing},
 * and the begin/end frame lifecycle to {@link OptimizedFSRRenderLoop}.
 */
public class OptimizedGLVulkanFSR {

    // =========================================================================
    // Singleton
    // =========================================================================
    private static volatile OptimizedGLVulkanFSR instance;
    private static final Object LOCK = new Object();

    public static OptimizedGLVulkanFSR getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new OptimizedGLVulkanFSR();
                }
            }
        }
        return instance;
    }

    // =========================================================================
    // Delegated components
    // =========================================================================
    private final OptimizedFSRConfig config;
    private final OptimizedFSRFramePacing framePacing;
    private final OptimizedFSRRenderLoop renderLoop;

    // =========================================================================
    // Minecraft / rendering state
    // =========================================================================
    private Minecraft cachedMc = null;

    // =========================================================================
    // Degradation
    // =========================================================================
    private final DegradationManager degradationManager;

    // =========================================================================
    // Shader resources (quad VAO/VBO — created lazily)
    // =========================================================================
    private int quadVAO = 0;
    private int quadVBO = 0;

    // =========================================================================
    // Private constructor
    // =========================================================================
    private OptimizedGLVulkanFSR() {
        this.config = new OptimizedFSRConfig();
        this.framePacing = new OptimizedFSRFramePacing();
        this.renderLoop = new OptimizedFSRRenderLoop(config, framePacing);

        this.degradationManager = new DegradationManager(new DegradationManager.Host() {
            @Override public void cleanupZeroCopyResources() { OptimizedGLVulkanFSR.this.cleanupZeroCopyResources(); }
            @Override public void initializeStandardResources() { OptimizedGLVulkanFSR.this.initializeStandardResources(); }
            @Override public void cleanupFrameBuffers() { OptimizedGLVulkanFSR.this.cleanupFrameBuffersOnly(); }
            @Override public void doFullCleanup() { OptimizedGLVulkanFSR.this.cleanup(); }
            @Override public void disableZeroCopy() {
                config.setZeroCopyEnabled(false);
                config.setFsr3ZeroCopyInitialized(false);
            }
            @Override public void handleCriticalError(Exception e, String context) {
                config.getInterop().handleCriticalError(e, context);
            }
            @Override public boolean isHostInitialized() { return config.isInitialized(); }
            @Override public void setHostInitialized(boolean value) { config.setInitialized(value); }
        });

        boolean nativeAvailable = FSR3Native.isNativeLibraryLoaded();
        config.setNativeLibraryAvailable(nativeAvailable);
        FSR3Logger.info("OptimizedGLVulkanFSR: Native library available = {}", nativeAvailable);
    }

    // =========================================================================
    // Public API — initialize
    // =========================================================================
    public boolean initialize(int renderWidth, int renderHeight, int displayWidth, int displayHeight,
                              boolean enableFrameGeneration) {
        if (config.isInitialized()) {
            if (config.getDisplayWidth() == displayWidth && config.getDisplayHeight() == displayHeight
                    && config.getRenderWidth() == renderWidth && config.getRenderHeight() == renderHeight) {
                return true;
            }
            FSR3Logger.info("Reinitializing zero-copy pipeline with new dimensions: render={}x{}, display={}x{}",
                renderWidth, renderHeight, displayWidth, displayHeight);
            framePacing.clearPendingFrames();
            if (config.isZeroCopyEnabled()) {
                cleanupZeroCopyResources();
            } else {
                cleanupFrameBuffersOnly();
            }
            config.setInitialized(false);
        }

        FSR3Logger.info("=== Initializing OptimizedGLVulkanFSR Zero-copy Render Pipeline ===");
        FSR3Logger.info("  Parameters: render={}x{}, display={}x{}, frameGen={}",
            renderWidth, renderHeight, displayWidth, displayHeight, enableFrameGeneration);

        if (!config.isNativeLibraryAvailable()) {
            FSR3Logger.error("[Pre-validation failed] Native library not loaded, cannot initialize");
            FSR3FallbackManager.disableFSR("Native library not loaded");
            return false;
        }

        FSR3Validator.ValidationResult validation = FSR3Validator.validateAll();
        FSR3Logger.info("{}", validation.details);

        if (!validation.success) {
            FSR3Logger.error("Initialization failed: Pre-validation did not pass");
            if (validation.hasErrors()) FSR3Logger.error("Errors:\n  {}", validation.getErrorSummary());
            if (validation.hasWarnings()) FSR3Logger.warn("Warnings:\n  {}", validation.getWarningSummary());
            if (!FSR3Native.isNativeLibraryLoaded()) {
                FSR3FallbackManager.disableFSR("Native library not loaded");
                config.setInitialized(false);
                return false;
            }
            if (!FSR3Validator.validateOpenGLExtensions()) {
                FSR3FallbackManager.fallbackOneLevel("OpenGL extensions not fully supported");
            }
        }

        Minecraft mc = Minecraft.getInstance();
        if (mc != null) {
            cachedMc = mc;
            Window window = mc.getWindow();
            if (window != null) {
                int videoWidth = window.getWidth();
                int videoHeight = window.getHeight();
                boolean fullscreen = window.isFullscreen();
                if (fullscreen) {
                    FSR3Logger.info("Fullscreen mode, using monitor resolution: {}x{}", videoWidth, videoHeight);
                    displayWidth = videoWidth;
                    displayHeight = videoHeight;
                } else {
                    FSR3Logger.info("Windowed mode, using window resolution: {}x{}", videoWidth, videoHeight);
                    displayWidth = videoWidth;
                    displayHeight = videoHeight;
                }
            }
        }

        config.setRenderWidth(renderWidth);
        config.setRenderHeight(renderHeight);
        config.setDisplayWidth(displayWidth);
        config.setDisplayHeight(displayHeight);
        config.setFrameGenerationEnabled(enableFrameGeneration);
        config.setRenderScale((float) FSR3Config.getRenderScale());

        FSR3Logger.info("  After setting: renderWidth={}, displayWidth={}",
            config.getRenderWidth(), config.getDisplayWidth());

        config.getInterop().initialize();
        boolean zeroCopyEnabled = checkZeroCopySupport();
        config.setZeroCopyEnabled(zeroCopyEnabled);

        if (zeroCopyEnabled && config.isNativeLibraryAvailable()) {
            FSR3Logger.info("[OK] Using zero-copy mode (Vulkan shared + semaphore)");
            FSR3FallbackManager.reset(getInitialFallbackLevel(FSR3Config.getFSRVersion()));
            initializeZeroCopyResources();
        } else if (FSR3FallbackManager.supportsFSR1()) {
            FSR3Logger.info("[WARN] Using standard mode (OpenGL FSR1 EASU + RCAS)");
            FSR3FallbackManager.fallbackToFSR1("Zero-copy not supported, degrading to OpenGL FSR1 EASU + RCAS");
            initializeStandardResources();
        } else {
            FSR3Logger.warn("[ERROR] FSR feature disabled: {}", FSR3FallbackManager.getFallbackReason());
            config.setInitialized(false);
            return false;
        }

        renderLoop.initializeAsyncExecutor();
        config.setInitialized(true);
        FSR3Logger.info("OptimizedGLVulkanFSR initialization complete: zeroCopy={}", zeroCopyEnabled);
        return true;
    }

    // =========================================================================
    // Zero-copy support check
    // =========================================================================
    private boolean checkZeroCopySupport() {
        if (!config.isNativeLibraryAvailable()) {
            FSR3Logger.warn("Zero-copy mode unavailable: Native library not loaded");
            return false;
        }

        FSR3Logger.info("=== Zero-copy Support Check ===");
        FSR3GLVulkanInterop interop = config.getInterop();

        if (!interop.isMemoryObjectSupported() || !interop.isSemaphoreSupported() || !interop.isExternalMemorySupported()) {
            FSR3Logger.error("Zero-copy mode unavailable: OpenGL extensions not supported");
            return false;
        }

        FSR3Logger.info("Step 2: Initializing Vulkan...");
        try {
            long[] vkHandles = FSR3Native.initializeVulkanBackend();
            if (vkHandles == null || vkHandles.length < 2 || vkHandles[0] == 0) {
                FSR3Logger.error("[ERROR] Vulkan init failed");
                return false;
            }
            FSR3Logger.info(" [OK] Vulkan initialized");
        } catch (Exception e) {
            FSR3Logger.error("[ERROR] Vulkan error: {}", e.getMessage());
            return false;
        }

        FSR3Logger.info("Step 3: Testing Vulkan-GL interop...");
        try {
            if (!FSR3Native.isVulkanGLSharingSupported()) {
                FSR3Logger.error("[ERROR] Vulkan-GL interop not supported");
                return false;
            }
        } catch (Exception e) {
            FSR3Logger.error("[ERROR] Vulkan-GL error: {}", e.getMessage());
            return false;
        }

        FSR3Logger.info("=== [OK] Vulkan Backend Ready ===");
        return true;
    }

    // =========================================================================
    // Resource initialization
    // =========================================================================
    private void initializeZeroCopyResources() {
        FSR3CameraJitter.requestHistoryReset();
        int displayWidth = config.getDisplayWidth();
        int displayHeight = config.getDisplayHeight();
        float renderScale = config.getRenderScale();
        int lowResWidth = computeLowResDimension(displayWidth, renderScale);
        int lowResHeight = computeLowResDimension(displayHeight, renderScale);

        FSR3Logger.info("=== Initializing Zero-Copy Resources ===");
        try {
            // The native layer owns the complete input/output shared set
            // (exportable images + GL imports + timeline semaphore + FSR3
            // context). Initialize it first, then adopt its handles. Building
            // a parallel Java-side set leaves dispatch reading empty images.
            if (!FSR3Native.initializeFSR3ZeroCopy(lowResWidth, lowResHeight, displayWidth, displayHeight)) {
                throw new RuntimeException("FSR3 zero-copy init failed");
            }
            config.setFsr3ZeroCopyInitialized(true);

            long vkInput = FSR3Native.getZeroCopyInputVkImage();
            long vkOutput = FSR3Native.getZeroCopyOutputVkImage();
            int glInput = FSR3Native.getZeroCopyInputGLTexture();
            int glOutput = FSR3Native.getZeroCopyOutputGLTexture();
            if (vkInput == 0 || vkOutput == 0 || glInput == 0 || glOutput == 0) {
                throw new RuntimeException("Native shared set incomplete");
            }
            config.setVkSharedInputImage(vkInput);
            config.setVkSharedOutputImage(vkOutput);
            config.setGlInputTexture(glInput);
            config.setGlOutputTexture(glOutput);
            config.getInterop().setInputTextureId(glInput);
            config.getInterop().setOutputTextureId(glOutput);

            // Depth + motion have no native-owned counterparts, so they stay
            // Java-driven: Vulkan images consumed directly by the dispatch,
            // GL imports used to write scene depth / motion vectors into them.
            // Cross-queue sync for these two rides on the native timeline
            // semaphore (GL signal before submit, GL wait after submit).
            config.setVkSharedDepthImage(FSR3Native.createVulkanSharedImage(
                lowResWidth, lowResHeight,
                OptimizedFSRConfig.VK_FORMAT_D32_SFLOAT,
                OptimizedFSRConfig.VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT
                    | OptimizedFSRConfig.VK_IMAGE_USAGE_SAMPLED_BIT
                    | OptimizedFSRConfig.VK_IMAGE_USAGE_TRANSFER_SRC_BIT
                    | OptimizedFSRConfig.VK_IMAGE_USAGE_TRANSFER_DST_BIT));
            if (config.getVkSharedDepthImage() == 0) throw new RuntimeException("Failed to create shared depth image");

            config.setVkSharedMotionImage(FSR3Native.createVulkanSharedImage(
                lowResWidth, lowResHeight,
                83, // VK_FORMAT_R16G16_SFLOAT
                OptimizedFSRConfig.VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT
                    | OptimizedFSRConfig.VK_IMAGE_USAGE_SAMPLED_BIT
                    | OptimizedFSRConfig.VK_IMAGE_USAGE_STORAGE_BIT
                    | OptimizedFSRConfig.VK_IMAGE_USAGE_TRANSFER_SRC_BIT
                    | OptimizedFSRConfig.VK_IMAGE_USAGE_TRANSFER_DST_BIT));

            int maskUsage = OptimizedFSRConfig.VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT
                | OptimizedFSRConfig.VK_IMAGE_USAGE_SAMPLED_BIT
                | OptimizedFSRConfig.VK_IMAGE_USAGE_STORAGE_BIT
                | OptimizedFSRConfig.VK_IMAGE_USAGE_TRANSFER_SRC_BIT
                | OptimizedFSRConfig.VK_IMAGE_USAGE_TRANSFER_DST_BIT;
            config.setVkSharedReactiveImage(FSR3Native.createVulkanSharedImage(
                lowResWidth, lowResHeight, OptimizedFSRConfig.VK_FORMAT_R8_UNORM, maskUsage));
            config.setVkSharedTransparencyImage(FSR3Native.createVulkanSharedImage(
                lowResWidth, lowResHeight, OptimizedFSRConfig.VK_FORMAT_R8_UNORM, maskUsage));
            if (config.getVkSharedReactiveImage() == 0 || config.getVkSharedTransparencyImage() == 0) {
                throw new RuntimeException("Failed to create shared reactive/transparency mask images");
            }

            importVulkanResourcesToOpenGL();

            // FSR4 references the shared images and timeline, so its context is
            // created only after the complete zero-copy set is ready.
            initializeFSR4IfConfigured(lowResWidth, lowResHeight, displayWidth, displayHeight);

            if (config.isFrameGenerationEnabled()) {
                initializeOfficialFrameGeneration(lowResWidth, lowResHeight, displayWidth, displayHeight);
            }

            FSR3Logger.info("=== [OK] Zero-Copy {} Ready: {}x{} -> {}x{} ===",
                FSR3FallbackManager.getCurrentLevel().getName(),
                lowResWidth, lowResHeight, displayWidth, displayHeight);
        } catch (Exception e) {
            FSR3Logger.error("Zero-copy init failed: {}", e.getMessage());
            cleanupZeroCopyResources();
            config.setZeroCopyEnabled(false);
            initializeStandardResources();
        }
    }

    private void importVulkanResourcesToOpenGL() {
        float renderScale = config.getRenderScale();
        int dw = config.getDisplayWidth(), dh = config.getDisplayHeight();
        int lw = computeLowResDimension(dw, renderScale);
        int lh = computeLowResDimension(dh, renderScale);

        // Input/output are adopted from the native shared set (already GL
        // textures); only depth/motion are imported here. Sync rides on the
        // native internal timeline semaphore — Java owns no semaphores.
        int glInput = config.getGlInputTexture();
        int glOutput = config.getGlOutputTexture();
        if (glInput == 0 || glOutput == 0) {
            throw new RuntimeException("Adopted shared textures missing");
        }

        int glDepth = config.getInterop().importVulkanImage(config.getVkSharedDepthImage(), lw, lh, GL30.GL_DEPTH_COMPONENT32F);
        if (glDepth == 0) {
            throw new RuntimeException("Failed to import shared depth image to GL");
        }
        config.setGlDepthTexture(glDepth);

        if (config.getVkSharedMotionImage() != 0) {
            int glMotion = config.getInterop().importVulkanImage(
                config.getVkSharedMotionImage(), lw, lh, GL30.GL_RG16F);
            config.setGlMotionTexture(glMotion);
            if (glMotion != 0) {
                FSR3MotionVectorManager.getInstance().setExternalMotionVectorTexture(
                    glMotion, lw, lh);
            } else {
                FSR3Logger.warn("Shared motion image GL import failed, motion vectors disabled this session");
            }
        }

        int glReactive = config.getInterop().importVulkanImage(
            config.getVkSharedReactiveImage(), lw, lh, GL30.GL_R8);
        int glTransparency = config.getInterop().importVulkanImage(
            config.getVkSharedTransparencyImage(), lw, lh, GL30.GL_R8);
        config.setGlReactiveTexture(glReactive);
        config.setGlTransparencyTexture(glTransparency);
        if (glReactive == 0 || glTransparency == 0) {
            throw new RuntimeException("Failed to import shared reactive/transparency masks to GL");
        }
        com.framegeneration.fsr3.reactive.FSR3ReactiveMask.getInstance().initialize(lw, lh);
        com.framegeneration.fsr3.reactive.FSR3ReactiveMaskRenderer.getInstance().initialize(lw, lh);

        config.getLowResBuffer().initializeWithTexture(glInput, lw, lh);
        config.getDepthBuffer().initializeWithDepthTexture(glDepth, lw, lh);
        config.getOutputBuffer().initializeWithTexture(glOutput, dw, dh);

        if (!config.getLowResBuffer().isInitialized()
                || !config.getDepthBuffer().isInitialized()
                || !config.getOutputBuffer().isInitialized()) {
            throw new RuntimeException("Shared framebuffers incomplete after GL import");
        }
    }

    /**
     * Brings up official frame interpolation against the backend device.
     * Failure only disables frame generation; upscaling keeps working.
     */
    private void initializeOfficialFrameGeneration(int lowResWidth, int lowResHeight,
            int displayWidth, int displayHeight) {
        try {
            var officialFG = com.framegeneration.fsr3.official.FSR3OfficialFrameGen.getInstance();
            if (officialFG.isInitializedFor(lowResWidth, lowResHeight, displayWidth, displayHeight)) {
                return;
            }
            long[] handles;
            try {
                handles = FSR3Native.getVulkanBackendHandles();
            } catch (UnsatisfiedLinkError e) {
                FSR3Logger.warn("Official frame generation unavailable (native accessor missing): {}", e.getMessage());
                return;
            }
            if (handles == null || handles.length < 4 || handles[0] == 0 || handles[1] == 0 || handles[2] == 0) {
                FSR3Logger.warn("Official frame generation unavailable: backend handles not ready");
                return;
            }
            boolean ok = officialFG.initializeFromHandles(
                handles[0], handles[1], handles[2], (int) handles[3],
                lowResWidth, lowResHeight, displayWidth, displayHeight);
            if (!ok) {
                FSR3Logger.warn("Official frame generation init failed, continuing with upscaling only");
            }
        } catch (Exception e) {
            FSR3Logger.warn("Official frame generation init error (upscaling unaffected): {}", e.getMessage());
        }
    }

    private void initializeFSR4IfConfigured(int renderWidth, int renderHeight,
            int displayWidth, int displayHeight) {
        int version = FSR3Config.getFSRVersion();
        if (version != 4 && version != 9) {
            return;
        }

        FSR4Manager manager = FSR4Manager.getInstance();
        if (manager.initialize(version, renderWidth, renderHeight, displayWidth, displayHeight)) {
            FSR3Logger.info("FSR4 main chain active: version={}, mode={}",
                manager.getRequestedVersion(), manager.getCurrentMode().getName());
            return;
        }

        String reason = manager.getFallbackReason();
        if (!FSR3FallbackManager.fallback(
                FSR3FallbackManager.FallbackLevel.FSR3, reason,
                FSR3FallbackManager.ErrorType.FSR_CONTEXT_ERROR)) {
            throw new IllegalStateException(reason + "; automatic fallback to FSR3 was rejected");
        }
        FSR3Logger.warn("FSR4 initialization degraded to FSR3: {}", reason);
    }

    private void initializeStandardResources() {
        int dw = config.getDisplayWidth(), dh = config.getDisplayHeight();
        float rs = config.getRenderScale();
        int lw = Math.max(1, (int)(dw * rs)), lh = Math.max(1, (int)(dh * rs));

        com.framegeneration.render.FSRShaderManager.getInstance().initialize();
        config.getLowResBuffer().initialize(lw, lh);
        config.getDepthBuffer().initialize(dw, dh);
        config.getOutputBuffer().initialize(dw, dh);
        config.getHistoryBuffer().initialize(dw, dh);
        FSR3Logger.info("Standard mode initialized: render={}x{}, display={}x{}", lw, lh, dw, dh);
    }

    // =========================================================================
    // Public API — frame lifecycle
    // =========================================================================

    /**
     * Derives the low-res render dimension from the display dimension and the
     * active render scale. Pure function, unit-testable.
     */
    public static int computeLowResDimension(int displayDimension, float renderScale) {
        if (displayDimension <= 0 || renderScale <= 0) {
            return 1;
        }
        return Math.max(1, (int) (displayDimension * renderScale));
    }

    public static FSR3FallbackManager.FallbackLevel getInitialFallbackLevel(int configuredVersion) {
        return configuredVersion == 4 || configuredVersion == 9
            ? FSR3FallbackManager.FallbackLevel.FSR4
            : FSR3FallbackManager.FallbackLevel.FSR3;
    }

    /**
     * Rebuilds the zero-copy chain when the display size or derived low-res
     * size changed (window resize, fullscreen toggle, F1-F4 quality hotkeys).
     * Without this, the shared Vulkan images and GL FBO wrappers keep stale
     * dimensions after any resolution change. Must run on the render thread
     * (creates/destroys GL resources).
     *
     * @return true when the zero-copy chain matches the requested size afterwards
     */
    public synchronized boolean ensureResolution(int displayWidth, int displayHeight, float renderScale) {
        if (!config.isInitialized() || !config.isZeroCopyEnabled() || !config.isFsr3ZeroCopyInitialized()) {
            return false;
        }
        if (displayWidth <= 0 || displayHeight <= 0 || renderScale <= 0 || renderScale > 1.0f) {
            return false;
        }
        int wantLowW = computeLowResDimension(displayWidth, renderScale);
        int wantLowH = computeLowResDimension(displayHeight, renderScale);

        com.framegeneration.render.FSRFrameBuffer lowRes = config.getLowResBuffer();
        com.framegeneration.render.FSRFrameBuffer output = config.getOutputBuffer();
        boolean sameDisplay = config.getDisplayWidth() == displayWidth
            && config.getDisplayHeight() == displayHeight;
        boolean sameLow = lowRes != null && lowRes.isInitialized()
            && lowRes.getWidth() == wantLowW && lowRes.getHeight() == wantLowH;
        boolean sameOut = output != null && output.isInitialized()
            && output.getWidth() == displayWidth && output.getHeight() == displayHeight;
        if (sameDisplay && sameLow && sameOut) {
            return true;
        }

        FSR3Logger.info("Zero-copy resolution changed: display {}x{} -> {}x{}, low-res {}x{} -> {}x{}; rebuilding shared resources",
            config.getDisplayWidth(), config.getDisplayHeight(), displayWidth, displayHeight,
            lowRes != null ? lowRes.getWidth() : -1, lowRes != null ? lowRes.getHeight() : -1,
            wantLowW, wantLowH);

        framePacing.clearPendingFrames();
        cleanupZeroCopyResources();
        config.setDisplayWidth(displayWidth);
        config.setDisplayHeight(displayHeight);
        config.setRenderWidth(wantLowW);
        config.setRenderHeight(wantLowH);
        config.setRenderScale(renderScale);
        initializeZeroCopyResources();
        return config.isFsr3ZeroCopyInitialized();
    }

    public void beginFrame() {
        try {
            if (RenderSystem.isOnRenderThread()) {
                if (cachedMc == null) {
                    cachedMc = Minecraft.getInstance();
                }
                if (cachedMc != null && cachedMc.getWindow() != null) {
                    Window window = cachedMc.getWindow();
                    ensureResolution(window.getWidth(), window.getHeight(),
                        (float) FSR3Config.getRenderScale());
                }
            }
        } catch (Exception e) {
            FSR3Logger.debug("ensureResolution check failed: {}", e.getMessage());
        }
        renderLoop.beginFrame(
            this::validatePreconditions,
            () -> getMainRenderTarget(cachedMc),
            this::handleRenderException,
            () -> framePacing.processCompletedFrames(config, this::blitToScreen),
            this::restoreOriginalRenderTarget);
    }

    public void endFrame() {
        renderLoop.endFrame(
            this::validatePreconditions,
            this::handleRenderException,
            this::performZeroCopyFSR,
            this::performStandardFSR,
            this::performZeroCopyFSRAsyncForFrame,
            this::blitToScreen);
    }

    public void abortFrame() {
        renderLoop.abortFrame();
    }

    private void restoreOriginalRenderTarget() {
        if (cachedMc != null) {
            RenderTarget target = getMainRenderTarget(cachedMc);
            if (target != null) {
                target.bindWrite(false);
            }
        }
    }

    // =========================================================================
    // FSR dispatch — zero-copy path
    //
    // colorTex/outputTex and the two mask GL ids participate in the internal
    // timeline signal/wait. depth/motion/mask VkImages are consumed directly
    // by FSR3. Camera planes and vertical FOV radians come from the same frame
    // snapshot as jitter and reset; Java owns no semaphores.
    // Must run on the render thread (issues GL semaphore commands).
    // =========================================================================
    private boolean performZeroCopyFSR() {
        if (!RenderSystem.isOnRenderThread()) return false;
        try {
            FSR3CameraJitter.FrameSnapshot snapshot = FSR3CameraJitter.getCurrentFrameSnapshot();
            if (snapshot == null || !snapshot.isValidFor(renderLoop.getCurrentFrameId())) {
                FSR3Logger.error("Zero-copy FSR skipped: current camera snapshot is incomplete");
                return false;
            }
            if (!prepareMasksForDispatch()) {
                return false;
            }

            boolean ok = dispatchZeroCopyUpscale(snapshot, framePacing.getLastFrameDeltaMs());
            if (!ok) {
                FSR3Logger.error("Zero-copy FSR dispatch reported failure");
            }
            return ok;
        } catch (Exception e) {
            FSR3Logger.error("Zero-copy FSR error: {}", e.getMessage());
            return false;
        }
    }

    private boolean dispatchZeroCopyUpscale(
            FSR3CameraJitter.FrameSnapshot snapshot, float deltaTimeMs) {
        if (FSR3FallbackManager.supportsFSR4()) {
            int renderWidth = config.getLowResBuffer().getWidth();
            int renderHeight = config.getLowResBuffer().getHeight();
            FSR4Manager.TextureSet textures = new FSR4Manager.TextureSet(
                config.getGlInputTexture(), config.getVkSharedDepthImage(), config.getVkSharedMotionImage(),
                0, config.getVkSharedReactiveImage(), config.getVkSharedTransparencyImage(),
                config.getGlOutputTexture(), config.getGlReactiveTexture(), config.getGlTransparencyTexture(),
                renderWidth, renderHeight, config.getDisplayWidth(), config.getDisplayHeight());
            FSR4Manager.FrameDescription description = FSR4Manager.FrameDescription.fromSnapshot(
                textures, snapshot, renderWidth, renderHeight, deltaTimeMs, 1.0f,
                config.getSharpness(), true, true);
            return FSR4Manager.getInstance().dispatchUpscale(description);
        }

        return FSR3Native.dispatchFSR3ZeroCopy(
            config.getGlInputTexture(), config.getVkSharedDepthImage(), config.getVkSharedMotionImage(),
            config.getVkSharedReactiveImage(), config.getVkSharedTransparencyImage(),
            config.getGlOutputTexture(), config.getGlReactiveTexture(), config.getGlTransparencyTexture(),
            snapshot.jitterX(), snapshot.jitterY(), config.getSharpness(), deltaTimeMs, snapshot.reset(),
            snapshot.camera().nearPlane(), snapshot.camera().farPlane(),
            snapshot.camera().verticalFovRadians());
    }

    private boolean prepareMasksForDispatch() {
        var renderer = com.framegeneration.fsr3.reactive.FSR3ReactiveMaskRenderer.getInstance();
        var reactive = com.framegeneration.fsr3.reactive.FSR3ReactiveMask.getInstance();
        if (!renderer.isInitialized() || !reactive.isInitialized()) {
            FSR3Logger.error("FSR mask dispatch inputs are not initialized");
            return false;
        }

        renderer.generateMaskFromTextures(
            config.getGlInputTexture(), config.getGlDepthTexture(), config.getGlMotionTexture());
        int reactiveSource = reactive.getReactiveMaskTexture();
        int transparencySource = renderer.getReactiveMaskTexture();
        int width = config.getLowResBuffer().getWidth();
        int height = config.getLowResBuffer().getHeight();
        if (!copyMaskToSharedTexture(reactiveSource, config.getGlReactiveTexture(), width, height, "reactive")
                || !copyMaskToSharedTexture(transparencySource, config.getGlTransparencyTexture(), width, height,
                    "transparencyAndComposition")) {
            return false;
        }

        org.lwjgl.opengl.GL42.glMemoryBarrier(
            org.lwjgl.opengl.GL42.GL_SHADER_IMAGE_ACCESS_BARRIER_BIT
                | org.lwjgl.opengl.GL42.GL_TEXTURE_FETCH_BARRIER_BIT
                | org.lwjgl.opengl.GL42.GL_TEXTURE_UPDATE_BARRIER_BIT);
        return true;
    }

    private static boolean copyMaskToSharedTexture(
            int source, int destination, int width, int height, String name) {
        if (source <= 0 || destination <= 0) {
            FSR3Logger.error("{} mask source/destination is invalid: {} -> {}", name, source, destination);
            return false;
        }
        org.lwjgl.opengl.GL43.glCopyImageSubData(
            source, GL11.GL_TEXTURE_2D, 0, 0, 0, 0,
            destination, GL11.GL_TEXTURE_2D, 0, 0, 0, 0,
            width, height, 1);
        int error = GL11.glGetError();
        if (error != GL11.GL_NO_ERROR) {
            FSR3Logger.error("{} mask copy failed with GL error 0x{}", name, Integer.toHexString(error));
            return false;
        }
        return true;
    }

    // =========================================================================
    // FSR dispatch — per-frame path (same synchronous dispatch; the native
    // pipeline is internally pipelined and must run on the render thread, so
    // offloading it to a worker thread would break GL context affinity).
    // =========================================================================
    private boolean performZeroCopyFSRAsyncForFrame(OptimizedFSRConfig.PendingFrame frame) {
        try {
            FSR3CameraJitter.FrameSnapshot snapshot = FSR3CameraJitter.getCurrentFrameSnapshot();
            if (snapshot == null || !snapshot.isValidFor((int) frame.frameId) || !prepareMasksForDispatch()) {
                frame.completed.set(false);
                return false;
            }

            boolean ok = dispatchZeroCopyUpscale(snapshot, frame.deltaTime);
            frame.completed.set(ok);
            return ok;
        } catch (Exception e) {
            FSR3Logger.error("Frame {} async FSR error: {}", frame.frameId, e.getMessage());
            frame.completed.set(false);
            return false;
        }
    }

    // =========================================================================
    // FSR dispatch — standard (OpenGL shader) path
    // =========================================================================
    private boolean performStandardFSR() {
        if (!config.isInitialized() || !RenderSystem.isOnRenderThread()) return false;
        int[] savedVp = new int[4];
        boolean savedDepth = false, savedBlend = false, savedCull = false;
        try {
            GL30.glGetIntegerv(GL30.GL_VIEWPORT, savedVp);
            savedDepth = GL11.glIsEnabled(GL11.GL_DEPTH_TEST);
            savedBlend = GL11.glIsEnabled(GL11.GL_BLEND);
            savedCull = GL11.glIsEnabled(GL11.GL_CULL_FACE);

            RenderTarget mainTarget = getMainRenderTarget(cachedMc);
            if (mainTarget == null) return false;
            int mfbo = getFrameBufferId(mainTarget), mw = getRenderTargetWidth(mainTarget), mh = getRenderTargetHeight(mainTarget);
            if (mfbo <= 0 || mw <= 1 || mh <= 1) return false;

            int lw = config.getLowResBuffer().getWidth(), lh = config.getLowResBuffer().getHeight();
            if (lw <= 0 || lh <= 0 || !config.getLowResBuffer().isInitialized()) return false;
            int lfbo = config.getLowResBuffer().getFrameBufferId();
            if (lfbo <= 0) return false;

            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, mfbo);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, lfbo);
            GL11.glDisable(GL11.GL_SCISSOR_TEST);
            GL30.glBlitFramebuffer(0, 0, mw, mh, 0, 0, lw, lh, GL30.GL_COLOR_BUFFER_BIT, GL30.GL_LINEAR);
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);

            int ow = config.getOutputBuffer().getWidth(), oh = config.getOutputBuffer().getHeight();
            config.getOutputBuffer().bindWrite(true);
            GL30.glViewport(0, 0, ow, oh);

            var shaderMgr = com.framegeneration.render.FSRShaderManager.getInstance();
            config.getLowResBuffer().bindTexture(0);
            shaderMgr.useShader("fsr_easu");
            shaderMgr.setUniform("u_InputColor", 0);
            shaderMgr.setUniform("u_InputSize", (float)lw, (float)lh);
            shaderMgr.setUniform("u_OutputSize", (float)ow, (float)oh);
            if (!drawFullscreenQuad()) return false;
            config.getOutputBuffer().unbindWrite();

            config.getHistoryBuffer().bindWrite(true);
            GL30.glViewport(0, 0, ow, oh);
            shaderMgr.useShader("fsr_rcas");
            shaderMgr.setUniform("u_InputTexture", 0);
            shaderMgr.setUniform("u_InputSize", (float)ow, (float)oh);
            shaderMgr.setUniform("u_OutputSize", (float)ow, (float)oh);
            shaderMgr.setUniform("u_Sharpness", config.getSharpness() * 2.0f);
            config.getOutputBuffer().bindTexture(0);
            if (!drawFullscreenQuad()) return false;
            config.getHistoryBuffer().unbindWrite();

            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, config.getHistoryBuffer().getFrameBufferId());
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, config.getOutputBuffer().getFrameBufferId());
            GL30.glBlitFramebuffer(0, 0, ow, oh, 0, 0, ow, oh, GL30.GL_COLOR_BUFFER_BIT, GL30.GL_NEAREST);
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);
            return true;
        } catch (Exception e) {
            FSR3Logger.error("performStandardFSR error: {}", e.getMessage());
            return false;
        } finally {
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);
            GL30.glViewport(savedVp[0], savedVp[1], savedVp[2], savedVp[3]);
            if (savedDepth) GL11.glEnable(GL11.GL_DEPTH_TEST);
            if (savedBlend) GL11.glEnable(GL11.GL_BLEND); else GL11.glDisable(GL11.GL_BLEND);
            if (savedCull) GL11.glEnable(GL11.GL_CULL_FACE); else GL11.glDisable(GL11.GL_CULL_FACE);
            try { com.framegeneration.render.FSRShaderManager.getInstance().stopShader(); } catch (Exception ignored) {}
        }
    }

    // =========================================================================
    // Blit to screen
    // =========================================================================
    private boolean blitToScreen() {
        if (cachedMc == null) return false;
        RenderTarget mainTarget = getMainRenderTarget(cachedMc);
        if (mainTarget == null) return false;
        int tfbo = getFrameBufferId(mainTarget), tw = getRenderTargetWidth(mainTarget), th = getRenderTargetHeight(mainTarget);
        int ofbo = config.getOutputBuffer().getFrameBufferId(), ow = config.getOutputBuffer().getWidth(), oh = config.getOutputBuffer().getHeight();
        if (ofbo <= 0 || ow <= 0 || oh <= 0) return false;
        boolean success = false;
        try {
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, ofbo);
            if (tfbo > 0) {
                GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, tfbo);
                GL30.glBlitFramebuffer(0, 0, ow, oh, 0, 0, tw, th, GL30.GL_COLOR_BUFFER_BIT, GL30.GL_LINEAR);
            } else {
                mainTarget.bindWrite(false);
                GL30.glBlitFramebuffer(0, 0, ow, oh, 0, 0, tw <= 1 ? ow : tw, th <= 1 ? oh : th, GL30.GL_COLOR_BUFFER_BIT, GL30.GL_LINEAR);
            }
            success = true;
        } catch (Exception e) {
            FSR3Logger.error("blitToScreen error: {}", e.getMessage(), e);
        } finally {
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);
        }
        return success;
    }

    // =========================================================================
    // Fullscreen quad
    // =========================================================================
    private boolean drawFullscreenQuad() {
        try {
            if (quadVAO == 0) {
                float[] verts = {-1f,-1f,0f,0f, 1f,-1f,1f,0f, 1f,1f,1f,1f, -1f,1f,0f,1f};
                int[] vao = new int[1], vbo = new int[1];
                GL30.glGenVertexArrays(vao); GL30.glGenBuffers(vbo);
                quadVAO = vao[0]; quadVBO = vbo[0];
                GL30.glBindVertexArray(quadVAO);
                GL30.glBindBuffer(GL30.GL_ARRAY_BUFFER, quadVBO);
                var vb = java.nio.ByteBuffer.allocateDirect(verts.length * 4).order(java.nio.ByteOrder.nativeOrder()).asFloatBuffer();
                vb.put(verts).flip();
                GL30.glBufferData(GL30.GL_ARRAY_BUFFER, vb, GL30.GL_STATIC_DRAW);
                GL30.glEnableVertexAttribArray(0); GL30.glVertexAttribPointer(0, 2, GL30.GL_FLOAT, false, 16, 0);
                GL30.glEnableVertexAttribArray(1); GL30.glVertexAttribPointer(1, 2, GL30.GL_FLOAT, false, 16, 8);
                GL30.glBindVertexArray(0);
            }
            GL11.glDisable(GL11.GL_DEPTH_TEST); GL11.glDisable(GL11.GL_CULL_FACE);
            GL30.glBindVertexArray(quadVAO); GL30.glDrawArrays(GL30.GL_TRIANGLE_FAN, 0, 4); GL30.glBindVertexArray(0);
            return true;
        } catch (Exception e) {
            FSR3Logger.error("drawFullscreenQuad error: {}", e.getMessage(), e);
            return false;
        }
    }

    // =========================================================================
    // Validation
    // =========================================================================
    public boolean validatePreconditions() {
        StringBuilder errors = new StringBuilder();
        boolean valid = true;
        if (!config.isInitialized()) { errors.append("  - Not initialized\n"); valid = false; }
        if (!config.isNativeLibraryAvailable()) { errors.append("  - Native library not available\n"); valid = false; }
        if (!FSR3FallbackManager.isFSREnabled()) { errors.append("  - FSR disabled: ").append(FSR3FallbackManager.getFallbackReason()).append("\n"); valid = false; }
        if (cachedMc == null) cachedMc = Minecraft.getInstance();
        if (cachedMc == null) return false;
        if (config.getDisplayWidth() <= 0 || config.getDisplayHeight() <= 0) { errors.append("  - Invalid display size\n"); valid = false; }
        if (config.getRenderWidth() <= 0 || config.getRenderHeight() <= 0) { errors.append("  - Invalid render size\n"); valid = false; }
        if (!valid) { FSR3Logger.error("[FAILED] Preconditions:\n{}", errors); return false; }
        return true;
    }

    public boolean validateVulkanBackend() {
        if (!config.isZeroCopyEnabled()) return true;
        if (!config.isFsr3ZeroCopyInitialized() || config.getVkSharedInputImage() == 0
            || config.getVkSharedOutputImage() == 0 || config.getVkSharedDepthImage() == 0) {
            FSR3Logger.error("[FAILED] Vulkan backend validation");
            return false;
        }
        return true;
    }

    public boolean validateZeroCopyResources() {
        if (!config.isZeroCopyEnabled()) return true;
        if (config.getGlInputTexture() == 0 || config.getGlOutputTexture() == 0
            || config.getGlDepthTexture() == 0
            || config.getLowResBuffer() == null || !config.getLowResBuffer().isInitialized()
            || config.getDepthBuffer() == null || !config.getDepthBuffer().isInitialized()
            || config.getOutputBuffer() == null || !config.getOutputBuffer().isInitialized()
            || config.getInterop() == null || !config.getInterop().isInitialized()) {
            FSR3Logger.error("[FAILED] Zero-copy resource validation");
            return false;
        }
        return true;
    }

    public boolean validateAllRuntimePreconditions() {
        return validatePreconditions() && validateVulkanBackend() && validateZeroCopyResources();
    }

    // =========================================================================
    // Fence helpers
    // =========================================================================
    public boolean waitForGLFence(long fenceHandle, long timeoutNanos) {
        if (!config.isZeroCopyEnabled() || !config.isFsr3ZeroCopyInitialized() || fenceHandle == 0) return false;
        try { return FSR3Native.nativeWaitForGLFence(fenceHandle, timeoutNanos); }
        catch (Exception e) { FSR3Logger.error("waitForGLFence error: {}", e.getMessage()); return false; }
    }

    public long createGLFence(boolean signaled) {
        if (!config.isZeroCopyEnabled() || !config.isFsr3ZeroCopyInitialized()) return 0;
        try { return FSR3Native.nativeCreateGLFence(signaled); }
        catch (Exception e) { FSR3Logger.error("createGLFence error: {}", e.getMessage()); return 0; }
    }

    public void destroyGLFence(long fenceHandle) {
        if (fenceHandle == 0) return;
        try { FSR3Native.nativeDestroyGLFence(fenceHandle); }
        catch (Exception e) { FSR3Logger.error("destroyGLFence error: {}", e.getMessage()); }
    }

    // =========================================================================
    // Public accessors
    // =========================================================================
    public boolean isInitialized() { return config.isInitialized(); }
    public boolean isZeroCopyEnabled() { return config.isZeroCopyEnabled(); }
    public int getRenderWidth() { return config.getRenderWidth(); }
    public int getRenderHeight() { return config.getRenderHeight(); }
    public int getDisplayWidth() { return config.getDisplayWidth(); }
    public int getDisplayHeight() { return config.getDisplayHeight(); }
    public int getColorTexture() { return config.getLowResBuffer() != null ? config.getLowResBuffer().getColorTextureId() : 0; }
    public int getDepthTexture() { return config.getDepthBuffer() != null ? config.getDepthBuffer().getDepthTextureId() : 0; }
    public int getOutputTexture() { return config.getOutputBuffer() != null ? config.getOutputBuffer().getColorTextureId() : 0; }
    public float getAvgFrameTimeMs() { return framePacing.getAvgFrameTimeMs(); }
    public int getFramesProcessed() { return framePacing.getFramesProcessed(); }
    public int getCurrentFrameId() { return renderLoop.getCurrentFrameId(); }

    // =========================================================================
    // Cleanup
    // =========================================================================
    public void cleanup() {
        if (!RenderSystem.isOnRenderThread()) {
            throw new IllegalStateException("OptimizedGLVulkanFSR cleanup requires the render thread");
        }
        FSR3Logger.info("Starting OptimizedGLVulkanFSR cleanup...");
        Throwable failure = null;
        try {
            failure = runCleanupStep("pending frames", framePacing::clearPendingFrames, failure);
            failure = runCleanupStep("render loop", renderLoop::cleanup, failure);
            failure = runCleanupStep("official frame generation",
                () -> com.framegeneration.fsr3.official.FSR3OfficialFrameGen.getInstance().cleanup(), failure);
            if (config.isZeroCopyEnabled()) {
                failure = runCleanupStep("GPU idle wait", FSR3Native.BackendFacade::waitForGPUIdle, failure);
                failure = runCleanupStep("zero-copy resources", this::cleanupZeroCopyResources, failure);
            }
            failure = runCleanupStep("quad VAO", () -> {
                int handle = quadVAO;
                quadVAO = 0;
                if (handle != 0) GL30.glDeleteVertexArrays(handle);
            }, failure);
            failure = runCleanupStep("quad VBO", () -> {
                int handle = quadVBO;
                quadVBO = 0;
                if (handle != 0) GL30.glDeleteBuffers(handle);
            }, failure);
            failure = runCleanupStep("low-res buffer", () -> config.getLowResBuffer().cleanup(), failure);
            failure = runCleanupStep("depth buffer", () -> config.getDepthBuffer().cleanup(), failure);
            failure = runCleanupStep("output buffer", () -> config.getOutputBuffer().cleanup(), failure);
            failure = runCleanupStep("history buffer", () -> config.getHistoryBuffer().cleanup(), failure);
            failure = runCleanupStep("reactive mask generator",
                () -> com.framegeneration.fsr3.reactive.FSR3ReactiveMask.getInstance().cleanup(), failure);
            failure = runCleanupStep("transparency mask renderer",
                () -> com.framegeneration.fsr3.reactive.FSR3ReactiveMaskRenderer.getInstance().cleanup(), failure);
            failure = runCleanupStep("camera frame state", () -> {
                config.getCameraJitter().shutdown();
                framePacing.reset();
            }, failure);
        } finally {
            config.setInitialized(false);
            config.setZeroCopyEnabled(false);
        }
        if (failure == null) {
            FSR3Logger.info("OptimizedGLVulkanFSR cleanup completed");
        } else {
            throw new RuntimeException("OptimizedGLVulkanFSR cleanup failed", failure);
        }
    }

    private static Throwable runCleanupStep(String name, Runnable cleanup, Throwable failure) {
        try {
            cleanup.run();
        } catch (Throwable t) {
            FSR3Logger.error("Cleanup step '{}' failed: {}", name, t.getMessage(), t);
            if (failure == null) {
                return t;
            }
            failure.addSuppressed(t);
        }
        return failure;
    }

    private void cleanupZeroCopyResources() {
        // Official FI references the shared output and timeline. Drain and
        // destroy it before tearing down the zero-copy resource set.
        Throwable failure = null;
        failure = runCleanupStep("zero-copy frame generation",
            () -> com.framegeneration.fsr3.official.FSR3OfficialFrameGen.getInstance().cleanup(), failure);
        failure = runCleanupStep("FSR4 Vulkan context", () -> {
            FSR4Manager manager = FSR4Manager.getInstance();
            if (!manager.cleanup()) {
                throw new IllegalStateException(manager.getFallbackReason());
            }
        }, failure);
        if (FSR4Manager.getInstance().isInitialized()) {
            throw new IllegalStateException("Zero-copy teardown blocked because FSR4 cleanup failed", failure);
        }
        try {
            failure = runCleanupStep("native zero-copy teardown", FSR3Native::cleanupFSR3ZeroCopy, failure);
        } finally {
            config.setFsr3ZeroCopyInitialized(false);
            config.setGlInputTexture(0);
            config.setGlOutputTexture(0);
            config.setVkSharedInputImage(0);
            config.setVkSharedOutputImage(0);
            config.setVkRenderCompleteSemaphore(0);
            config.setVkFSRCompleteSemaphore(0);
            config.setGlRenderCompleteSemaphore(0);
            config.setGlFSRCompleteSemaphore(0);
        }
        // Java-owned depth/motion: release the GL import bookkeeping (+ GL
        // objects) first, then destroy the Vulkan side from its registry.
        failure = runCleanupStep("imported GL depth", () -> {
            int handle = config.getGlDepthTexture();
            config.setGlDepthTexture(0);
            if (handle != 0) config.getInterop().releaseImportedTexture(handle, true);
        }, failure);
        failure = runCleanupStep("imported GL motion", () -> {
            int handle = config.getGlMotionTexture();
            config.setGlMotionTexture(0);
            if (handle != 0) config.getInterop().releaseImportedTexture(handle, true);
        }, failure);
        failure = runCleanupStep("Vulkan depth", () -> {
            long handle = config.getVkSharedDepthImage();
            config.setVkSharedDepthImage(0);
            if (handle != 0) FSR3Native.destroyVulkanSharedImage(handle);
        }, failure);
        failure = runCleanupStep("Vulkan motion", () -> {
            long handle = config.getVkSharedMotionImage();
            config.setVkSharedMotionImage(0);
            if (handle != 0) FSR3Native.destroyVulkanSharedImage(handle);
        }, failure);
        failure = runCleanupStep("imported GL reactive mask", () -> {
            int handle = config.getGlReactiveTexture();
            config.setGlReactiveTexture(0);
            if (handle != 0) config.getInterop().releaseImportedTexture(handle, true);
        }, failure);
        failure = runCleanupStep("imported GL transparency mask", () -> {
            int handle = config.getGlTransparencyTexture();
            config.setGlTransparencyTexture(0);
            if (handle != 0) config.getInterop().releaseImportedTexture(handle, true);
        }, failure);
        failure = runCleanupStep("Vulkan reactive mask", () -> {
            long handle = config.getVkSharedReactiveImage();
            config.setVkSharedReactiveImage(0);
            if (handle != 0) FSR3Native.destroyVulkanSharedImage(handle);
        }, failure);
        failure = runCleanupStep("Vulkan transparency mask", () -> {
            long handle = config.getVkSharedTransparencyImage();
            config.setVkSharedTransparencyImage(0);
            if (handle != 0) FSR3Native.destroyVulkanSharedImage(handle);
        }, failure);
        if (failure != null) {
            throw new RuntimeException("Zero-copy resource cleanup failed", failure);
        }
    }

    private void cleanupFrameBuffersOnly() {
        if (config.getLowResBuffer() != null) config.getLowResBuffer().cleanup();
        if (config.getDepthBuffer() != null) config.getDepthBuffer().cleanup();
        if (config.getOutputBuffer() != null) config.getOutputBuffer().cleanup();
        if (config.getHistoryBuffer() != null) config.getHistoryBuffer().cleanup();
    }

    // =========================================================================
    // Degradation delegation
    // =========================================================================
    public DegradationManager.RenderMode getCurrentRenderMode() { return degradationManager.getCurrentRenderMode(); }
    public DegradationManager.DegradationStatus getDegradationStatus() { return degradationManager.getDegradationStatus(); }
    public boolean isDegraded() { return degradationManager.isDegraded(); }
    public String getDegradationHistory() { return degradationManager.getDegradationHistory(); }
    public void resetDegradationState() { degradationManager.resetDegradationState(); }
    public boolean degradeToStandardMode(String reason) { return degradationManager.degradeToStandardMode(reason); }
    public boolean degradeToMinimalMode(String reason) { return degradationManager.degradeToMinimalMode(reason); }
    public boolean disableFSR(String reason) { return degradationManager.disableFSR(reason); }
    public void handleRenderException(Exception e, String context) {
        if (FSR3FallbackManager.supportsFSR4() && "endFrame-zeroCopy-dispatch".equals(context)
                && degradeFSR4ToFSR3(e)) {
            return;
        }
        degradationManager.handleRenderException(e, context);
    }

    private boolean degradeFSR4ToFSR3(Exception error) {
        FSR4Manager manager = FSR4Manager.getInstance();
        String reason = manager.getFallbackReason().isEmpty()
            ? "FSR4 dispatch failed: " + error.getMessage()
            : manager.getFallbackReason();
        if (!manager.cleanup()) {
            FSR3Logger.error("FSR4 fallback could not release its context: {}", manager.getFallbackReason());
            return false;
        }
        if (!FSR3FallbackManager.fallback(
                FSR3FallbackManager.FallbackLevel.FSR3, reason,
                FSR3FallbackManager.ErrorType.FSR_DISPATCH_ERROR)) {
            return false;
        }
        FSR3CameraJitter.requestHistoryReset();
        FSR3Logger.warn("FSR4 dispatch degraded to FSR3 on the existing zero-copy resources: {}", reason);
        return true;
    }

    // =========================================================================
    // RenderTarget accessor helpers
    // =========================================================================
    private static int getRenderTargetWidth(RenderTarget t) {
        return t != null ? ((RenderTargetAccessor) t).getWidth() : 0;
    }
    private static int getRenderTargetHeight(RenderTarget t) {
        return t != null ? ((RenderTargetAccessor) t).getHeight() : 0;
    }
    private static int getFrameBufferId(RenderTarget t) {
        return t != null ? ((RenderTargetAccessor) t).getFrameBufferId() : 0;
    }
    private static RenderTarget getMainRenderTarget(Minecraft mc) {
        return mc != null ? mc.getMainRenderTarget() : null;
    }
}