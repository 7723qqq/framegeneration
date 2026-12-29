package com.framegeneration.fsr3;

import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL13;
import org.lwjgl.opengl.GL30;

import java.nio.IntBuffer;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicInteger;

import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.OptimizedFSRConfig.PendingFrame;
import com.framegeneration.fsr3.fallback.FSR3FallbackManager;
import com.framegeneration.mixin.RenderTargetAccessor;
import com.framegeneration.render.FSRFrameBuffer;
import com.mojang.blaze3d.pipeline.RenderTarget;
import com.mojang.blaze3d.systems.RenderSystem;

import net.minecraft.client.Minecraft;

/**
 * Frame render loop for the optimized FSR pipeline.
 * <p>
 * Owns the beginFrame/endFrame lifecycle, OpenGL state save/restore,
 * async dispatch queue, and delegates rendering operations to the
 * host via callbacks.
 */
public class OptimizedFSRRenderLoop {

    private final OptimizedFSRConfig config;
    private final OptimizedFSRFramePacing framePacing;
    private final AtomicInteger frameCount = new AtomicInteger(0);
    private final AtomicInteger currentFrameId = new AtomicInteger(0);
    private long interpolationFrameId = 0;
    private static final AtomicBoolean frameProcessingGuard = new AtomicBoolean(false);

    private volatile ExecutorService asyncExecutor = null;

    // =========================================================================
    // GL state save/restore fields
    // =========================================================================

    private int savedFBO = 0;
    private int savedReadFBO = 0;
    private int savedDrawFBO = 0;
    private final int[] savedViewport = new int[4];
    private final int[] savedScissorBox = new int[4];
    private boolean savedDepthTest = false;
    private boolean savedBlend = false;
    private boolean savedCullFace = false;
    private boolean savedScissorTest = false;
    private boolean savedStencilTest = false;
    private boolean savedMultisample = false;

    // =========================================================================
    // Host references
    // =========================================================================

    private Minecraft cachedMc = null;
    private Object originalRenderTarget = null;
    private Runnable restoreOriginalRenderTarget = () -> {};
    private boolean openGLStateSaved = false;

    // =========================================================================
    // Constructor
    // =========================================================================

    public OptimizedFSRRenderLoop(OptimizedFSRConfig config, OptimizedFSRFramePacing framePacing) {
        this.config = config;
        this.framePacing = framePacing;
    }

    // =========================================================================
    // Async executor
    // =========================================================================

    public OptimizedFSRFramePacing getFramePacing() {
        return framePacing;
    }

    public void initializeAsyncExecutor() {
        if (asyncExecutor == null || asyncExecutor.isShutdown()) {
            asyncExecutor = Executors.newSingleThreadExecutor(r -> {
                Thread t = new Thread(r, "FSR3-Async");
                t.setDaemon(true);
                return t;
            });
        }
    }

    public void shutdownAsyncExecutor() {
        if (asyncExecutor != null) {
            asyncExecutor.shutdown();
            try {
                if (!asyncExecutor.awaitTermination(5, TimeUnit.SECONDS)) {
                    asyncExecutor.shutdownNow();
                }
            } catch (InterruptedException e) {
                asyncExecutor.shutdownNow();
                Thread.currentThread().interrupt();
            }
            asyncExecutor = null;
        }
    }

    public boolean isAsyncExecutorShutdown() {
        return asyncExecutor == null || asyncExecutor.isShutdown();
    }

    public ExecutorService getAsyncExecutor() {
        return asyncExecutor;
    }

    // =========================================================================
    // Frame counter
    // =========================================================================

    public int getFrameCount() {
        return frameCount.get();
    }

    public int incrementAndGetFrameCount() {
        return frameCount.incrementAndGet();
    }

    public int getCurrentFrameId() {
        return currentFrameId.get();
    }

    public int incrementAndGetCurrentFrameId() {
        return currentFrameId.incrementAndGet();
    }

    // =========================================================================
    // GL state save/restore
    // =========================================================================

    public void saveOpenGLState() {
        savedFBO = GL30.glGetInteger(GL30.GL_FRAMEBUFFER_BINDING);
        savedReadFBO = GL30.glGetInteger(GL30.GL_READ_FRAMEBUFFER_BINDING);
        savedDrawFBO = GL30.glGetInteger(GL30.GL_DRAW_FRAMEBUFFER_BINDING);
        GL30.glGetIntegerv(GL30.GL_VIEWPORT, savedViewport);
        GL11.glGetIntegerv(GL11.GL_SCISSOR_BOX, savedScissorBox);
        savedDepthTest = GL11.glIsEnabled(GL11.GL_DEPTH_TEST);
        savedBlend = GL11.glIsEnabled(GL11.GL_BLEND);
        savedCullFace = GL11.glIsEnabled(GL11.GL_CULL_FACE);
        savedScissorTest = GL11.glIsEnabled(GL11.GL_SCISSOR_TEST);
        savedStencilTest = GL11.glIsEnabled(GL11.GL_STENCIL_TEST);
        savedMultisample = GL11.glIsEnabled(GL13.GL_MULTISAMPLE);
    }

    public void restoreOpenGLState() {
        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, savedReadFBO);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, savedDrawFBO);
        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, savedFBO);
        GL30.glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);
        GL11.glScissor(savedScissorBox[0], savedScissorBox[1], savedScissorBox[2], savedScissorBox[3]);

        if (savedDepthTest) GL11.glEnable(GL11.GL_DEPTH_TEST);
        else GL11.glDisable(GL11.GL_DEPTH_TEST);

        if (savedBlend) GL11.glEnable(GL11.GL_BLEND);
        else GL11.glDisable(GL11.GL_BLEND);

        if (savedCullFace) GL11.glEnable(GL11.GL_CULL_FACE);
        else GL11.glDisable(GL11.GL_CULL_FACE);

        if (savedScissorTest) GL11.glEnable(GL11.GL_SCISSOR_TEST);
        else GL11.glDisable(GL11.GL_SCISSOR_TEST);

        if (savedStencilTest) GL11.glEnable(GL11.GL_STENCIL_TEST);
        else GL11.glDisable(GL11.GL_STENCIL_TEST);

        if (savedMultisample) GL11.glEnable(GL13.GL_MULTISAMPLE);
        else GL11.glDisable(GL13.GL_MULTISAMPLE);

        GL11.glDepthMask(true);
        GL11.glColorMask(true, true, true, true);
    }

    public int getSavedFBO() {
        return savedFBO;
    }

    public int getSavedReadFBO() {
        return savedReadFBO;
    }

    public int getSavedDrawFBO() {
        return savedDrawFBO;
    }

    public int[] getSavedViewport() {
        return savedViewport;
    }

    public int[] getSavedScissorBox() {
        return savedScissorBox;
    }

    // =========================================================================
    // beginFrame — frame start logic
    // =========================================================================

    /**
     * Begins a new frame. Calls back into the host for rendering operations.
     *
     * @param validatePreconditions callback to validate preconditions
     * @param getMainRenderTarget   callback to get the main render target
     * @param handleRenderException callback to handle rendering exceptions
     * @param processCompletedFramesCallback callback to process completed async frames
     */
    public void beginFrame(
            java.util.function.BooleanSupplier validatePreconditions,
            java.util.function.Supplier<Object> getMainRenderTarget,
            java.util.function.BiConsumer<Exception, String> handleRenderException,
            Runnable processCompletedFramesCallback,
            Runnable restoreOriginalRenderTarget) {

        FSR3Logger.debug("=== beginFrame() started ===");

        if (!config.isInitialized()) {
            FSR3Logger.debug("beginFrame() skipped, not initialized");
            return;
        }

        if (!validatePreconditions.getAsBoolean()) {
            FSR3Logger.warn("beginFrame() skipped, preconditions failed");
            return;
        }

        if (!FSR3FallbackManager.isFSREnabled()) {
            FSR3Logger.debug("beginFrame() skipped, FSR disabled");
            return;
        }

        if (!RenderSystem.isOnRenderThread()) {
            FSR3Logger.debug("beginFrame() skipped, not on render thread");
            return;
        }

        if (!FSR3Validator.quickValidate()) {
            FSR3Logger.warn("beginFrame() skipped, quick validation failed");
            return;
        }

        if (!frameProcessingGuard.compareAndSet(false, true)) {
            FSR3Logger.debug("beginFrame() already processing this frame, skipping duplicate call");
            return;
        }

        FSR3Logger.debug("beginFrame() validation passed");

        framePacing.recordFrameHead(System.nanoTime());
        this.restoreOriginalRenderTarget = restoreOriginalRenderTarget;

        try {
            if (cachedMc == null) {
                FSR3Logger.debug("beginFrame() getting Minecraft instance");
                cachedMc = Minecraft.getInstance();
            }

            if (cachedMc == null || cachedMc.level == null) {
                FSR3Logger.debug("beginFrame() skipped, Minecraft or level is null");
                abortFrame();
                return;
            }

            FSR3Logger.debug("beginFrame() Minecraft instance ready");

            config.setRenderScale((float) FSR3Config.getRenderScale());
            config.setSharpness((float) FSR3Config.getSharpness());

            int lowResWidth = Math.max(1, (int) (config.getDisplayWidth() * config.getRenderScale()));
            int lowResHeight = Math.max(1, (int) (config.getDisplayHeight() * config.getRenderScale()));

            Object mainTarget = getMainRenderTarget.get();
            if (mainTarget != null) {
                handleResolutionChange(mainTarget, lowResWidth, lowResHeight);
            }

            if (config.isZeroCopyEnabled() && config.isFsr3ZeroCopyInitialized()) {
                processCompletedFramesCallback.run();
            }

            int frameId = currentFrameId.incrementAndGet();
            FSR3CameraJitter cameraJitter = config.getCameraJitter();
            if (!cameraJitter.isInitialized()
                    || cameraJitter.getRenderWidth() != lowResWidth
                    || cameraJitter.getRenderHeight() != lowResHeight) {
                cameraJitter.initialize(lowResWidth, lowResHeight);
            }
            cameraJitter.updateJitter(frameId, 1.0f / config.getRenderScale());
            FSR3CameraJitter.updateMipBias(lowResWidth, config.getDisplayWidth());
            config.setJitter(cameraJitter.getCurrentJitterX(), cameraJitter.getCurrentJitterY());

            FSR3Logger.debug("beginFrame() saving render target");
            originalRenderTarget = getMainRenderTarget.get();

            // Save OpenGL state before changing any framebuffer binding.
            saveOpenGLState();
            openGLStateSaved = true;

            // Key step: bind lowResBuffer, Minecraft will render to it
            if (config.isZeroCopyEnabled() && config.isFsr3ZeroCopyInitialized()
                    && config.getLowResBuffer() != null && config.getLowResBuffer().isInitialized()) {
                GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, config.getLowResBuffer().getFrameBufferId());
                GL30.glViewport(0, 0, config.getLowResBuffer().getWidth(), config.getLowResBuffer().getHeight());
                // Debt fix: the low-res FBO is not cleared by Minecraft itself,
                // so stale depth from the previous frame corrupted occlusion.
                // Color is fully overdrawn by the sky/void each frame and is
                // intentionally left untouched for FSR3 history handling.
                GL11.glClear(GL11.GL_DEPTH_BUFFER_BIT);
                FSR3Logger.debug("beginFrame() bound lowResBuffer FBO ({}x{})",
                        config.getLowResBuffer().getWidth(), config.getLowResBuffer().getHeight());
            }

            FSR3Logger.debug("beginFrame() completed - Minecraft will render to lowResBuffer (low resolution)");

            FSR3Logger.debug("=== beginFrame() completed ===");

        } catch (Throwable t) {
            FSR3Logger.error("beginFrame() error: {}", t.getMessage(), t);
            abortFrame();
            handleRenderException.accept(new RuntimeException(t), "beginFrame");
        }
    }

    // =========================================================================
    // endFrame — frame end logic
    // =========================================================================

    /**
     * Ends the current frame. Dispatches FSR processing and handles blitting.
     *
     * @param validatePreconditions        callback to validate preconditions
     * @param handleRenderException        callback to handle rendering exceptions
     * @param performZeroCopyFSR           callback for zero-copy FSR processing
     * @param performStandardFSR           callback for standard FSR processing
     * @param performZeroCopyFSRAsync      callback for async zero-copy FSR dispatch
     * @param blitToScreen                 callback to blit results to screen
     */
    public void endFrame(
            java.util.function.BooleanSupplier validatePreconditions,
            java.util.function.BiConsumer<Exception, String> handleRenderException,
            java.util.function.BooleanSupplier performZeroCopyFSR,
            java.util.function.BooleanSupplier performStandardFSR,
            java.util.function.Predicate<PendingFrame> performZeroCopyFSRAsync,
            java.util.function.BooleanSupplier blitToScreen) {

        if (!config.isInitialized()) {
            FSR3Logger.debug("endFrame() aborted, not initialized");
            abortFrame();
            return;
        }

        if (!frameProcessingGuard.get()) {
            return;
        }

        if (!RenderSystem.isOnRenderThread()) {
            FSR3Logger.error("endFrame() cannot finish GL state off the render thread; abort remains pending");
            return;
        }

        if (!validatePreconditions.getAsBoolean()) {
            FSR3Logger.warn("endFrame() aborted, preconditions failed");
            abortFrame();
            return;
        }

        int currentCount = frameCount.incrementAndGet();
        boolean shouldLog = (currentCount % 60 == 0);

        if (shouldLog) {
            FSR3Logger.info("=== endFrame() frame {} started === (zeroCopy={}, fsr3Init={})",
                    currentCount, config.isZeroCopyEnabled(), config.isFsr3ZeroCopyInitialized());
        } else {
            FSR3Logger.debug("=== endFrame() frame {} started ===", currentCount);
        }

        if (!config.isZeroCopyEnabled() || !config.isFsr3ZeroCopyInitialized()) {
            if (shouldLog) {
                FSR3Logger.error("=================================================================");
                FSR3Logger.error("Error: Zero-copy not initialized, using OpenGL fallback");
                FSR3Logger.error("  zeroCopyEnabled={} fsr3ZeroCopyInitialized={}",
                        config.isZeroCopyEnabled(), config.isFsr3ZeroCopyInitialized());
                FSR3Logger.error("=================================================================");
                FSR3Logger.info("Executing standard FSR (OpenGL fallback)");
            }
            try {
                long dispatchStartNs = System.nanoTime();
                boolean dispatched = performStandardFSR.getAsBoolean();
                framePacing.recordDispatchWork(System.nanoTime() - dispatchStartNs);
                if (!dispatched) {
                    handleRenderException.accept(new RuntimeException("Standard FSR dispatch failed"), "endFrame-standardFSR");
                    return;
                }
                framePacing.applyFramePacingWait();
                if (!blitToScreen.getAsBoolean()) {
                    handleRenderException.accept(new RuntimeException("Standard FSR output blit failed"), "endFrame-standardFSR-blit");
                    return;
                }
                framePacing.recordFramePacingStatsAndFallback(
                        config.isFrameGenerationEnabled(), config.isZeroCopyEnabled());
                config.getInterop().resetConsecutiveErrors();
            } catch (Exception e) {
                FSR3Logger.error("Standard FSR error: {}", e.getMessage());
                handleRenderException.accept(e, "endFrame-standardFSR");
            } finally {
                abortFrame();
            }
            return;
        }

        // Zero-copy path
        try {
            if (config.getLowResBuffer() == null || !config.getLowResBuffer().isInitialized()) {
                FSR3Logger.error("endFrame: lowResBuffer not initialized");
                handleRenderException.accept(new RuntimeException("lowResBuffer not initialized"), "endFrame-zeroCopy");
                return;
            }

            if (config.getLowResBuffer().getWidth() <= 0 || config.getLowResBuffer().getHeight() <= 0) {
                FSR3Logger.error("endFrame: lowResBuffer invalid size ({}x{})",
                        config.getLowResBuffer().getWidth(), config.getLowResBuffer().getHeight());
                handleRenderException.accept(
                        new RuntimeException("lowResBuffer invalid size"), "endFrame-zeroCopy");
                return;
            }

            FSR3Logger.debug("endFrame: Minecraft rendered to lowResBuffer, starting FSR processing");

            // Debt fix: feed the freshly rendered depth into the shared Vulkan
            // depth image before any native dispatch consumes it.
            if (!blitDepthToSharedDepthImage()) {
                handleRenderException.accept(new RuntimeException("Shared depth blit failed"), "endFrame-depthBlit");
                return;
            }

            // Sync rides on the native internal timeline semaphore (signaled
            // from the adopted input texture inside the dispatch, waited on
            // the output before GL may read it). Java owns no semaphores here.
            float deltaTime = framePacing.getLastFrameDeltaMs();

            PendingFrame pendingFrame = new PendingFrame(
                    currentFrameId.get(), config.getJitterX(), config.getJitterY(),
                    config.getSharpness(), deltaTime,
                    0L, 0L, 0, 0,
                    System.nanoTime()
            );

            // Inline synchronous dispatch on the render thread. Offloading to
            // a worker thread breaks GL context affinity (the dispatch issues
            // GL semaphore commands); the native pipeline is internally
            // pipelined, so an extra Java-side queue adds no throughput.
            // GPU-side ordering for the following blit is enforced by the
            // native GL wait enqueued during dispatch.
            long dispatchStartNs = System.nanoTime();
            boolean dispatched = performZeroCopyFSR.getAsBoolean();
            framePacing.recordDispatchWork(System.nanoTime() - dispatchStartNs);
            if (!dispatched) {
                handleRenderException.accept(new RuntimeException("Zero-copy FSR dispatch failed"), "endFrame-zeroCopy-dispatch");
                return;
            }
            pendingFrame.completed.set(true);

            framePacing.applyFramePacingWait();
            if (!blitToScreen.getAsBoolean()) {
                handleRenderException.accept(new RuntimeException("Zero-copy FSR output blit failed"), "endFrame-zeroCopy-blit");
                return;
            }
            pendingFrame.blitted.set(true);

            var officialFG = com.framegeneration.fsr3.official.FSR3OfficialFrameGen.getInstance();
            if (config.isFrameGenerationEnabled() && officialFG.isInitialized()) {
                if (!officialFG.isOpticalFlowInitialized() || !officialFG.isFrameInterpolationInitialized()
                        || !dispatchOfficialFrameInterpolation(pendingFrame)) {
                    handleRenderException.accept(
                            new RuntimeException("Official optical-flow/frame-interpolation pipeline failed"),
                            "endFrame-officialFrameInterpolation");
                    return;
                }
                if (!blitToScreen.getAsBoolean()) {
                    handleRenderException.accept(
                            new RuntimeException("Interpolated frame output blit failed"),
                            "endFrame-interpolatedBlit");
                    return;
                }
            }

            framePacing.recordFramePacingStatsAndFallback(
                    config.isFrameGenerationEnabled(), config.isZeroCopyEnabled());
            config.getInterop().resetConsecutiveErrors();

        } catch (Exception e) {
            FSR3Logger.error("endFrame() error: {}", e.getMessage(), e);
            handleRenderException.accept(e, "endFrame-zeroCopy");
        } finally {
            abortFrame();
        }
    }

    // =========================================================================
    // Depth hand-off to the shared Vulkan depth image
    // =========================================================================

    /**
     * Copies the low-res depth renderbuffer into the shared depth image
     * (the depthBuffer FBO wraps the GL import of the Vulkan depth image) so
     * native FSR3 upscaling and frame interpolation receive real scene depth.
     * Must run on the render thread before the render-complete semaphore is
     * signaled.
     */
    private boolean blitDepthToSharedDepthImage() {
        FSRFrameBuffer lowRes = config.getLowResBuffer();
        FSRFrameBuffer depthFbo = config.getDepthBuffer();
        if (lowRes == null || !lowRes.isInitialized()
                || depthFbo == null || !depthFbo.isInitialized()) {
            FSR3Logger.error("blitDepthToSharedDepthImage failed: lowRes or depth FBO not ready");
            return false;
        }
        boolean success = false;
        try {
            GL11.glDisable(GL11.GL_SCISSOR_TEST);
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, lowRes.getFrameBufferId());
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, depthFbo.getFrameBufferId());
            GL30.glBlitFramebuffer(0, 0, lowRes.getWidth(), lowRes.getHeight(),
                    0, 0, depthFbo.getWidth(), depthFbo.getHeight(),
                    GL30.GL_DEPTH_BUFFER_BIT, GL11.GL_NEAREST);
            success = true;
        } catch (Exception e) {
            FSR3Logger.error("blitDepthToSharedDepthImage failed: {}", e.getMessage());
        } finally {
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);
        }
        return success;
    }

    // =========================================================================
    // Resolution change handling (extracted from beginFrame)
    // =========================================================================

    private void handleResolutionChange(Object mainTarget, int lowResWidth, int lowResHeight) {
        RenderTarget target = (RenderTarget) mainTarget;
        int mainTargetWidth = 0;
        if (target != null) {
            mainTargetWidth = ((RenderTargetAccessor) target).getWidth();
        }
        int mainTargetHeight = 0;
        if (target != null) {
            mainTargetHeight = ((RenderTargetAccessor) target).getHeight();
        }

        boolean sizeChanged = (config.getDisplayWidth() != mainTargetWidth
                || config.getDisplayHeight() != mainTargetHeight);
        boolean resolutionChanged = (config.getLowResBuffer().getWidth() != lowResWidth
                || config.getLowResBuffer().getHeight() != lowResHeight);

        if (sizeChanged || resolutionChanged) {
            if (sizeChanged) {
                boolean fullscreen = Minecraft.getInstance().getWindow().isFullscreen();
                int windowWidth = Minecraft.getInstance().getWindow().getWidth();
                int windowHeight = Minecraft.getInstance().getWindow().getHeight();

                if (fullscreen) {
                    if (windowWidth != config.getDisplayWidth() || windowHeight != config.getDisplayHeight()) {
                        handleDisplaySizeChange(windowWidth, windowHeight);
                    }
                } else {
                    if (windowWidth != config.getDisplayWidth() || windowHeight != config.getDisplayHeight()) {
                        handleDisplaySizeChange(windowWidth, windowHeight);
                    }
                }
            }
        }
    }

    private void handleDisplaySizeChange(int windowWidth, int windowHeight) {
        FSR3Logger.info("Display resolution changed: {}x{} -> {}x{}",
                config.getDisplayWidth(), config.getDisplayHeight(), windowWidth, windowHeight);
        config.setDisplayWidth(windowWidth);
        config.setDisplayHeight(windowHeight);
    }

    // =========================================================================
    // Frame processing guard
    // =========================================================================

    /**
     * Releases a partially or fully begun frame without producing output.
     * GL restoration is render-thread-only and every cleanup step is attempted.
     */
    public void abortFrame() {
        if (!RenderSystem.isOnRenderThread()) {
            FSR3Logger.error("abortFrame() requires the render thread; frame state remains pending");
            return;
        }
        if (!frameProcessingGuard.getAndSet(false)) {
            return;
        }

        boolean restoreState = openGLStateSaved;
        openGLStateSaved = false;
        try {
            if (restoreState && originalRenderTarget != null) {
                try {
                    restoreOriginalRenderTarget.run();
                } catch (Throwable t) {
                    FSR3Logger.error("abortFrame() failed to restore the original render target: {}", t.getMessage(), t);
                }
            }
        } finally {
            try {
                if (restoreState) {
                    restoreOpenGLState();
                }
            } catch (Throwable t) {
                FSR3Logger.error("abortFrame() failed to restore OpenGL state: {}", t.getMessage(), t);
            } finally {
                originalRenderTarget = null;
                restoreOriginalRenderTarget = () -> {};
            }
        }
    }

    public static boolean isFrameProcessing() {
        return frameProcessingGuard.get();
    }

    public static boolean tryAcquireFrameProcessing() {
        return frameProcessingGuard.compareAndSet(false, true);
    }

    public static void releaseFrameProcessing() {
        frameProcessingGuard.set(false);
    }

    // =========================================================================
    // Official FFX Frame Interpolation
    // =========================================================================

    private boolean dispatchOfficialFrameInterpolation(PendingFrame frame) {
        var officialFG = com.framegeneration.fsr3.official.FSR3OfficialFrameGen.getInstance();
        if (!config.isFrameGenerationEnabled()
                || !officialFG.isOpticalFlowInitialized()
                || !officialFG.isFrameInterpolationInitialized()) {
            return false;
        }

        FSR3CameraJitter.FrameSnapshot snapshot = FSR3CameraJitter.getCurrentFrameSnapshot();
        long sharedOutput = config.getVkSharedOutputImage();
        long sharedDepth = config.getVkSharedDepthImage();
        long sharedMotion = config.getVkSharedMotionImage();
        if (snapshot == null || !snapshot.isValidFor((int) frame.frameId)
                || sharedOutput == 0 || sharedDepth == 0 || sharedMotion == 0) {
            FSR3Logger.error("Frame interpolation inputs are incomplete for frame {}", frame.frameId);
            return false;
        }

        long nextInterpolationFrameId = interpolationFrameId + 1;
        boolean processed = officialFG.processFrame(
                sharedOutput, sharedDepth, sharedMotion,
                snapshot.jitterX(), snapshot.jitterY(), frame.deltaTime,
                nextInterpolationFrameId, snapshot.reset(),
                snapshot.camera().nearPlane(), snapshot.camera().farPlane(),
                snapshot.camera().verticalFovRadians(), snapshot.transform());
        if (processed) {
            interpolationFrameId = nextInterpolationFrameId;
        }
        return processed;
    }

    // =========================================================================
    // Cleanup
    // =========================================================================

    public void cleanup() {
        abortFrame();
        shutdownAsyncExecutor();
        frameCount.set(0);
        currentFrameId.set(0);
        interpolationFrameId = 0;
        frameProcessingGuard.set(false);
        openGLStateSaved = false;
        cachedMc = null;
        originalRenderTarget = null;
    }
}