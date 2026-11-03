package com.framegeneration.fsr3;

import com.framegeneration.config.FSR3Config;
import com.framegeneration.fsr3.fallback.FSR3FallbackManager;
import com.framegeneration.fsr3.degradation.DegradationManager;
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
            FSR3FallbackManager.reset();
            initializeZeroCopyResources();
        } else if (FSR3FallbackManager.supportsFSR2()) {
            FSR3Logger.info("[WARN] Using standard mode (OpenGL shader)");
            FSR3FallbackManager.fallbackToFSR2("Zero-copy not supported, degrading to OpenGL FSR2");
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

            importVulkanResourcesToOpenGL();

            if (config.isFrameGenerationEnabled()) {
                initializeOfficialFrameGeneration(lowResWidth, lowResHeight, displayWidth, displayHeight);
            }

            FSR3Logger.info("=== [OK] Zero-Copy FSR3 Ready: {}x{} -> {}x{} ===",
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
            () -> framePacing.processCompletedFrames(config, this::blitToScreen));
    }

    public void endFrame() {
        renderLoop.endFrame(
            this::validatePreconditions,
            this::handleRenderException,
            this::performZeroCopyFSR,
            this::performStandardFSR,
            this::performZeroCopyFSRAsyncForFrame,
            this::blitToScreen,
            () -> { if (cachedMc != null) { RenderTarget t = getMainRenderTarget(cachedMc); if (t != null) t.bindWrite(false); } });
    }

    // =========================================================================
    // FSR dispatch — zero-copy path
    //
    // Native contract of dispatchFSR3ZeroCopy(colorTex, depthTex, motionTex,
    // outputTex, ...): colorTex/outputTex are GL texture ids (used for the
    // internal timeline semaphore signal/wait), depthTex/motionTex are raw
    // VkImages consumed directly by the FSR3 dispatch. All cross-queue sync
    // is handled inside the native pipeline; Java owns no semaphores.
    // Must run on the render thread (issues GL semaphore commands).
    // =========================================================================
    private void performZeroCopyFSR() {
        if (!RenderSystem.isOnRenderThread()) return;
        try {
            int glInput = config.getGlInputTexture();
            int glOutput = config.getGlOutputTexture();
            if (glInput == 0 || glOutput == 0) {
                FSR3Logger.error("Zero-copy FSR skipped: adopted shared textures missing");
                return;
            }
            long vkDepth = config.getVkSharedDepthImage();
            long vkMotion = config.getVkSharedMotionImage();
            float deltaTime = framePacing.getLastFrameTime() / 1_000_000.0f;
            boolean reset = config.getCurrentFrameId() % 60 == 0;

            boolean ok = FSR3Native.dispatchFSR3ZeroCopy(glInput, vkDepth, vkMotion, glOutput,
                config.getJitterX(), config.getJitterY(), config.getSharpness(), deltaTime, reset);
            if (!ok) {
                FSR3Logger.warn("Zero-copy FSR dispatch reported failure");
            }
        } catch (Exception e) {
            FSR3Logger.error("Zero-copy FSR error: {}", e.getMessage());
        }
    }

    // =========================================================================
    // FSR dispatch — per-frame path (same synchronous dispatch; the native
    // pipeline is internally pipelined and must run on the render thread, so
    // offloading it to a worker thread would break GL context affinity).
    // =========================================================================
    private void performZeroCopyFSRAsyncForFrame(OptimizedFSRConfig.PendingFrame frame) {
        try {
            int glInput = config.getGlInputTexture();
            int glOutput = config.getGlOutputTexture();
            if (glInput == 0 || glOutput == 0) {
                FSR3Logger.error("Frame {} zero-copy FSR skipped: adopted shared textures missing", frame.frameId);
                frame.completed.set(true);
                return;
            }
            long vkDepth = config.getVkSharedDepthImage();
            long vkMotion = config.getVkSharedMotionImage();
            boolean reset = frame.frameId % 60 == 0;

            FSR3Native.dispatchFSR3ZeroCopy(glInput, vkDepth, vkMotion, glOutput,
                frame.jitterX, frame.jitterY, frame.sharpness, frame.deltaTime, reset);
            frame.completed.set(true);
        } catch (Exception e) {
            FSR3Logger.error("Frame {} async FSR error: {}", frame.frameId, e.getMessage());
            frame.completed.set(true);
        }
    }

    // =========================================================================
    // FSR dispatch — standard (OpenGL shader) path
    // =========================================================================
    private void performStandardFSR() {
        if (!config.isInitialized() || !RenderSystem.isOnRenderThread()) return;
        int[] savedVp = new int[4];
        boolean savedDepth = false, savedBlend = false, savedCull = false;
        try {
            GL30.glGetIntegerv(GL30.GL_VIEWPORT, savedVp);
            savedDepth = GL11.glIsEnabled(GL11.GL_DEPTH_TEST);
            savedBlend = GL11.glIsEnabled(GL11.GL_BLEND);
            savedCull = GL11.glIsEnabled(GL11.GL_CULL_FACE);

            RenderTarget mainTarget = getMainRenderTarget(cachedMc);
            if (mainTarget == null) return;
            int mfbo = getFrameBufferId(mainTarget), mw = getRenderTargetWidth(mainTarget), mh = getRenderTargetHeight(mainTarget);
            if (mfbo <= 0 || mw <= 1 || mh <= 1) return;

            int lw = config.getLowResBuffer().getWidth(), lh = config.getLowResBuffer().getHeight();
            if (lw <= 0 || lh <= 0 || !config.getLowResBuffer().isInitialized()) return;
            int lfbo = config.getLowResBuffer().getFrameBufferId();
            if (lfbo <= 0) return;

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
            drawFullscreenQuad();
            config.getOutputBuffer().unbindWrite();

            config.getHistoryBuffer().bindWrite(true);
            GL30.glViewport(0, 0, ow, oh);
            shaderMgr.useShader("fsr_rcas");
            shaderMgr.setUniform("u_InputTexture", 0);
            shaderMgr.setUniform("u_InputSize", (float)ow, (float)oh);
            shaderMgr.setUniform("u_OutputSize", (float)ow, (float)oh);
            shaderMgr.setUniform("u_Sharpness", config.getSharpness() * 2.0f);
            config.getOutputBuffer().bindTexture(0);
            drawFullscreenQuad();
            config.getHistoryBuffer().unbindWrite();

            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, config.getHistoryBuffer().getFrameBufferId());
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, config.getOutputBuffer().getFrameBufferId());
            GL30.glBlitFramebuffer(0, 0, ow, oh, 0, 0, ow, oh, GL30.GL_COLOR_BUFFER_BIT, GL30.GL_NEAREST);
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);
        } catch (Exception e) {
            FSR3Logger.error("performStandardFSR error: {}", e.getMessage());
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
    private void blitToScreen() {
        if (cachedMc == null) return;
        RenderTarget mainTarget = getMainRenderTarget(cachedMc);
        if (mainTarget == null) return;
        int tfbo = getFrameBufferId(mainTarget), tw = getRenderTargetWidth(mainTarget), th = getRenderTargetHeight(mainTarget);
        int ofbo = config.getOutputBuffer().getFrameBufferId(), ow = config.getOutputBuffer().getWidth(), oh = config.getOutputBuffer().getHeight();
        if (ofbo <= 0) return;
        try {
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, ofbo);
            if (tfbo > 0) {
                GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, tfbo);
                GL30.glBlitFramebuffer(0, 0, ow, oh, 0, 0, tw, th, GL30.GL_COLOR_BUFFER_BIT, GL30.GL_LINEAR);
            } else {
                mainTarget.bindWrite(false);
                GL30.glBlitFramebuffer(0, 0, ow, oh, 0, 0, tw <= 1 ? ow : tw, th <= 1 ? oh : th, GL30.GL_COLOR_BUFFER_BIT, GL30.GL_LINEAR);
            }
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);
        } catch (Exception e) {
            FSR3Logger.error("blitToScreen error: {}", e.getMessage(), e);
        }
    }

    // =========================================================================
    // Fullscreen quad
    // =========================================================================
    private void drawFullscreenQuad() {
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
        } catch (Exception e) { FSR3Logger.error("drawFullscreenQuad error: {}", e.getMessage(), e); }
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

    // =========================================================================
    // Cleanup
    // =========================================================================
    public void cleanup() {
        FSR3Logger.info("Starting OptimizedGLVulkanFSR cleanup...");
        framePacing.clearPendingFrames();
        renderLoop.cleanup();
        com.framegeneration.fsr3.official.FSR3OfficialFrameGen.getInstance().cleanup();
        if (config.isZeroCopyEnabled()) {
            try { FSR3Native.BackendFacade.waitForGPUIdle(); } catch (Throwable ignored) {}
            cleanupZeroCopyResources();
        }
        if (quadVAO != 0) { GL30.glDeleteVertexArrays(quadVAO); quadVAO = 0; }
        if (quadVBO != 0) { GL30.glDeleteBuffers(quadVBO); quadVBO = 0; }
        if (config.getLowResBuffer() != null) config.getLowResBuffer().cleanup();
        if (config.getDepthBuffer() != null) config.getDepthBuffer().cleanup();
        if (config.getOutputBuffer() != null) config.getOutputBuffer().cleanup();
        if (config.getHistoryBuffer() != null) config.getHistoryBuffer().cleanup();
        config.setInitialized(false);
        config.setZeroCopyEnabled(false);
        FSR3Logger.info("OptimizedGLVulkanFSR cleanup completed");
    }

    private void cleanupZeroCopyResources() {
        // Full native teardown first: destroys the adopted input/output shared
        // set (GL textures + memory objects, Vk images/views/memory, timeline
        // semaphore pair, FSR3 context). Must run on the render thread.
        if (config.isFsr3ZeroCopyInitialized()) { FSR3Native.cleanupFSR3ZeroCopy(); config.setFsr3ZeroCopyInitialized(false); }
        config.setGlInputTexture(0);
        config.setGlOutputTexture(0);
        config.setVkSharedInputImage(0);
        config.setVkSharedOutputImage(0);
        config.setVkRenderCompleteSemaphore(0);
        config.setVkFSRCompleteSemaphore(0);
        config.setGlRenderCompleteSemaphore(0);
        config.setGlFSRCompleteSemaphore(0);
        // Java-owned depth/motion: release the GL import bookkeeping (+ GL
        // objects) first, then destroy the Vulkan side from its registry.
        if (config.getGlDepthTexture() != 0) { config.getInterop().releaseImportedTexture(config.getGlDepthTexture(), true); config.setGlDepthTexture(0); }
        if (config.getGlMotionTexture() != 0) { config.getInterop().releaseImportedTexture(config.getGlMotionTexture(), true); config.setGlMotionTexture(0); }
        if (config.getVkSharedDepthImage() != 0) { FSR3Native.destroyVulkanSharedImage(config.getVkSharedDepthImage()); config.setVkSharedDepthImage(0); }
        if (config.getVkSharedMotionImage() != 0) { FSR3Native.destroyVulkanSharedImage(config.getVkSharedMotionImage()); config.setVkSharedMotionImage(0); }
        try {
            com.framegeneration.fsr3.official.FSR3OfficialFrameGen.getInstance().cleanup();
        } catch (Exception e) {
            FSR3Logger.debug("Official frame generation cleanup: {}", e.getMessage());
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
    public void handleRenderException(Exception e, String context) { degradationManager.handleRenderException(e, context); }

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