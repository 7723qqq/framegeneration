package com.framegeneration.mixin;

import com.framegeneration.FSR3Mod;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Manager;
import com.framegeneration.fsr3.FSR3Native;
import com.framegeneration.fsr3.FSR3UISeparation;
import com.framegeneration.fsr3.OptimizedGLVulkanFSR;
import com.framegeneration.fsr3.SelfContainedNativeLoader;
import com.framegeneration.gpu.GPUProfileManager;
import com.framegeneration.mixin.GameRendererAccessor;
import com.framegeneration.mixin.MixinMinecraftAccessor;
import com.framegeneration.mixin.MixinWindowAccessor;
import com.framegeneration.render.FSRRenderer;
import com.mojang.blaze3d.pipeline.RenderTarget;
import com.mojang.blaze3d.pipeline.TextureTarget;
import com.mojang.blaze3d.platform.Window;
import com.mojang.blaze3d.systems.RenderSystem;
import com.mojang.blaze3d.vertex.PoseStack;
import net.minecraft.client.Minecraft;
import net.minecraft.client.renderer.GameRenderer;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import org.joml.Matrix4f;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL30;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Unique;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;
import com.llamalad7.mixinextras.injector.wrapmethod.WrapMethod;
import com.llamalad7.mixinextras.injector.wrapoperation.Operation;

import java.util.concurrent.TimeUnit;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.locks.ReentrantLock;

@Mixin(value = GameRenderer.class, priority = 800)
public class MixinGameRenderer {

    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/MixinGameRenderer");
    // P0-01: AtomicBoolean replaces ReentrantLock for render hot path (HEAD/RETURN)
    // On failure, skip the current frame instead of blocking the render thread
    private static final AtomicBoolean fsrProcessing = new AtomicBoolean(false);
    // Critical operations (resize/close) still use ReentrantLock, timeout reduced to 50ms
    private static final ReentrantLock criticalLock = new ReentrantLock();

    @Unique private static volatile boolean frameGeneration$fsr3Initialized = false;
    @Unique private static volatile boolean frameGeneration$gpuInfoInitialized = false;
    @Unique private static volatile boolean frameGeneration$fsrRendererInitialized = false;
    @Unique private static volatile boolean frameGeneration$optimizedFSRInitialized = false;
    @Unique private static RenderTarget frameGeneration$fsr3RenderTarget = null;
    @Unique private static int frameGeneration$renderWidth = 0;
    @Unique private static int frameGeneration$renderHeight = 0;
    @Unique private static int frameGeneration$displayWidth = 0;
    @Unique private static int frameGeneration$displayHeight = 0;
    @Unique private static int frameGeneration$uiFrameCount = 0;
    @Unique private static int frameGeneration$uiWidth = 0;
    @Unique private static int frameGeneration$uiHeight = 0;

    @Unique private static Matrix4f frameGeneration$currentViewMatrix = new Matrix4f();
    @Unique private static Matrix4f frameGeneration$currentProjectionMatrix = new Matrix4f();
    @Unique private static Matrix4f frameGeneration$previousViewMatrix = new Matrix4f();
    @Unique private static Matrix4f frameGeneration$previousProjectionMatrix = new Matrix4f();
    @Unique private static boolean frameGeneration$matricesInitialized = false;

    @Unique private static final float[] frameGeneration$currentViewArray = new float[16];
    @Unique private static final float[] frameGeneration$currentProjArray = new float[16];
    @Unique private static final float[] frameGeneration$previousViewArray = new float[16];
    @Unique private static final float[] frameGeneration$previousProjArray = new float[16];

    @Unique
    private static Minecraft frameGeneration$getMinecraft() {
        try {
            Minecraft mc = MixinMinecraftAccessor.getInstance();
            if (mc != null) {
                return mc;
            }
        } catch (Exception e) {
            LOGGER.warn("Failed to get Minecraft instance via accessor: {}", e.getMessage());
        }
        // Fallback: use the standard Minecraft API
        return Minecraft.getInstance();
    }

    @Unique
    private static Window frameGeneration$getWindow(Minecraft minecraft) {
        try {
            if (minecraft != null) {
                MixinMinecraftAccessor accessor = (MixinMinecraftAccessor) minecraft;
                Window window = accessor.getWindow();
                if (window != null) {
                    return window;
                }
            }
        } catch (Exception e) {
            LOGGER.debug("Failed to get Window via accessor: {}", e.getMessage());
        }
        // Fallback: use the standard Window API
        return minecraft != null ? minecraft.getWindow() : null;
    }

    @Unique
    private static int frameGeneration$getWindowWidth(Window window) {
        try {
            MixinWindowAccessor accessor = (MixinWindowAccessor) (Object) window;
            return accessor.getWidth();
        } catch (Exception e) {
            LOGGER.debug("Failed to get window width via accessor: {}", e.getMessage());
        }
        return FSR3Constants.DEFAULT_DISPLAY_WIDTH;
    }

    @Unique
    private static int frameGeneration$getWindowHeight(Window window) {
        try {
            MixinWindowAccessor accessor = (MixinWindowAccessor) (Object) window;
            return accessor.getHeight();
        } catch (Exception e) {
            LOGGER.debug("Failed to get window height via accessor: {}", e.getMessage());
        }
        return FSR3Constants.DEFAULT_DISPLAY_HEIGHT;
    }

    /**
     * Single owner of the normal callback order: begin -> Minecraft render -> end -> UI composite.
     * Exceptions abort without compositing UI. The lifecycle lock covers dispatch as well as
     * resize/close, and every begun frame is completed or aborted before the lock is released.
     */
    @WrapMethod(method = "render")
    private void frameGeneration$wrapRender(float partialTick, long nanoTime, boolean renderLevel,
            Operation<Void> original) {
        if (FSR3Mod.isShutdownRequested() || !SelfContainedNativeLoader.isNativeLoaded() || !FSR3Config.isEnabled()) {
            original.call(partialTick, nanoTime, renderLevel);
            return;
        }
        if (!fsrProcessing.compareAndSet(false, true)) {
            original.call(partialTick, nanoTime, renderLevel);
            return;
        }

        criticalLock.lock();
        boolean frameEnded = false;
        try {
            frameGeneration$onRenderStart(partialTick, nanoTime, renderLevel);
            original.call(partialTick, nanoTime, renderLevel);
            frameGeneration$onRenderEnd(partialTick, nanoTime, renderLevel);
            frameEnded = true;
            frameGeneration$compositeUIAfterEnd(partialTick, renderLevel);
        } finally {
            if (!frameEnded) {
                frameGeneration$abortFrame();
            }
            fsrProcessing.set(false);
            criticalLock.unlock();
        }
    }

    private void frameGeneration$onRenderStart(float partialTick, long nanoTime, boolean renderLevel) {
            if (!frameGeneration$gpuInfoInitialized) {
                try {
                    GPUProfileManager.getInstance().initializeOnRenderThread();
                    frameGeneration$gpuInfoInitialized = true;
                } catch (Exception e) {
                    LOGGER.warn("GPU Profile Manager init failed, will retry: {}", e.getMessage());
                }
            }

            if (!renderLevel) {
                return;
            }

            Minecraft minecraft = frameGeneration$getMinecraft();
            if (minecraft == null) return;
            Window window = frameGeneration$getWindow(minecraft);
            if (window == null) return;

            if (!frameGeneration$fsr3Initialized) {
                try {
                    if (LOGGER.isDebugEnabled())
                        LOGGER.debug("Initializing FSR3 from MixinGameRenderer...");
                    frameGeneration$fsr3Initialized = frameGeneration$initializeFSR3(window);
                } catch (Exception e) {
                    LOGGER.warn("FSR3 init failed, will retry next frame: {}", e.getMessage());
                }
            }

            frameGeneration$updateResolution(window);

            if (renderLevel) {
                try {
                    if (FSR3Manager.isFSR3EnabledStatic()) {
                        frameGeneration$captureMVPMatrices(minecraft);
                    }
                } catch (Throwable t) {
                    if (LOGGER.isDebugEnabled())
                        LOGGER.debug("Failed to check FSR3 enabled status or capture matrices: {}", t.getMessage());
                }
            }

            if (frameGeneration$fsr3Initialized && !frameGeneration$fsrRendererInitialized) {
                try {
                    FSRRenderer renderer = FSRRenderer.getInstance();
                    float renderScale = FSR3Manager.getRenderScaleStatic();
                    frameGeneration$fsrRendererInitialized = renderer.initialize(
                        frameGeneration$displayWidth, frameGeneration$displayHeight, renderScale);
                    if (frameGeneration$fsrRendererInitialized && LOGGER.isDebugEnabled()) {
                        LOGGER.debug("FSRRenderer initialized successfully");
                    }
                } catch (Exception e) {
                    LOGGER.warn("Failed to initialize FSRRenderer: {}", e.getMessage());
                }
            }

            if (frameGeneration$fsr3Initialized && !frameGeneration$optimizedFSRInitialized) {
                try {
                    OptimizedGLVulkanFSR optimizedFSR = OptimizedGLVulkanFSR.getInstance();
                    boolean initSuccess = optimizedFSR.isInitialized();
                    if (!initSuccess) {
                        boolean frameGenEnabled = FSR3Manager.isFrameGenerationEnabledStatic();
                        initSuccess = optimizedFSR.initialize(
                            frameGeneration$renderWidth, frameGeneration$renderHeight,
                            frameGeneration$displayWidth, frameGeneration$displayHeight,
                            frameGenEnabled);
                    }
                    frameGeneration$optimizedFSRInitialized = initSuccess && optimizedFSR.isInitialized();
                    if (LOGGER.isDebugEnabled()) {
                        LOGGER.debug("OptimizedGLVulkanFSR initialization: success={}, zeroCopy={}",
                            frameGeneration$optimizedFSRInitialized, optimizedFSR.isZeroCopyEnabled());
                    }
                } catch (Exception e) {
                    LOGGER.warn("Failed to initialize OptimizedGLVulkanFSR: {}", e.getMessage());
                }
            }

            if (LOGGER.isDebugEnabled())
                LOGGER.debug("Preparing to call beginFrame()...");
            try {
                OptimizedGLVulkanFSR optimizedFSR = OptimizedGLVulkanFSR.getInstance();
                if (optimizedFSR.isInitialized()) {
                    if (LOGGER.isDebugEnabled())
                        LOGGER.debug("Calling optimizedFSR.beginFrame()");
                    optimizedFSR.beginFrame();
                    if (LOGGER.isDebugEnabled())
                        LOGGER.debug("beginFrame() call succeeded");
                } else {
                    if (LOGGER.isDebugEnabled())
                        LOGGER.debug("optimizedFSR not initialized, skipping beginFrame()");
                }
            } catch (Exception e) {
                LOGGER.warn("OptimizedGLVulkanFSR.beginFrame() failed: {}", e.getMessage());
                try {
                    FSRRenderer renderer = FSRRenderer.getInstance();
                    renderer.beginFrame();
                } catch (Exception e2) {
                    if (LOGGER.isDebugEnabled())
                        LOGGER.debug("Fallback FSRRenderer.beginFrame() also failed: {}", e2.getMessage());
                }
            }

            if (LOGGER.isDebugEnabled())
                LOGGER.debug("Preparing to call FSR3Manager.beginFrameStatic()...");
            FSR3Manager.beginFrameStatic();
            if (LOGGER.isDebugEnabled())
                LOGGER.debug("FSR3Manager.beginFrameStatic() completed");
    }

    private void frameGeneration$onRenderEnd(float partialTick, long nanoTime, boolean renderLevel) {
        if (!renderLevel) {
            return;
        }
        try {
            try {
                OptimizedGLVulkanFSR optimizedFSR = OptimizedGLVulkanFSR.getInstance();
                if (optimizedFSR.isInitialized()) {
                    optimizedFSR.endFrame();
                }
            } catch (Throwable t) {
                LOGGER.debug("OptimizedGLVulkanFSR.endFrame() failed: {}", t.getMessage());
                try {
                    FSRRenderer.getInstance().endFrame();
                } catch (Throwable fallbackError) {
                    LOGGER.debug("Fallback FSRRenderer.endFrame() also failed: {}", fallbackError.getMessage());
                }
            }
        } finally {
            FSR3Manager.endFrameStatic();
        }
    }

    private void frameGeneration$abortFrame() {
        try {
            OptimizedGLVulkanFSR.getInstance().abortFrame();
        } catch (Throwable t) {
            LOGGER.error("Failed to abort optimized FSR frame: {}", t.getMessage(), t);
        } finally {
            FSR3Manager.abortFrameStatic();
        }
    }

    private void frameGeneration$compositeUIAfterEnd(float partialTick, boolean renderLevel) {
        if (!renderLevel || !frameGeneration$fsr3Initialized || !FSR3Manager.isFSR3EnabledStatic()) {
            return;
        }
        FSR3UISeparation uiSeparation = frameGeneration$ensureUIInitialized();
        if (uiSeparation == null || !uiSeparation.shouldRenderUISeparately() || !uiSeparation.hasUI()) {
            return;
        }
        frameGeneration$compositeUIToMainTarget(uiSeparation);
        if (frameGeneration$uiFrameCount++ % 60 == 0) {
            LOGGER.info("FSR3  | :{} FPS", (int) (1.0 / partialTick));
        }
    }

    @Unique
    private FSR3UISeparation frameGeneration$ensureUIInitialized() {
        Minecraft minecraft = frameGeneration$getMinecraft();
        Window window = frameGeneration$getWindow(minecraft);
        if (window == null) {
            return null;
        }
        int width = frameGeneration$getWindowWidth(window);
        int height = frameGeneration$getWindowHeight(window);
        if (width <= 0 || height <= 0) {
            return null;
        }
        FSR3UISeparation uiSeparation = FSR3UISeparation.getInstance();
        if (!uiSeparation.isInitialized() || width != frameGeneration$uiWidth || height != frameGeneration$uiHeight) {
            uiSeparation.initialize(width, height);
            frameGeneration$uiWidth = width;
            frameGeneration$uiHeight = height;
        }
        return uiSeparation;
    }

    @Unique
    private void frameGeneration$compositeUIToMainTarget(FSR3UISeparation uiSeparation) {
        Minecraft minecraft = frameGeneration$getMinecraft();
        if (minecraft == null) {
            return;
        }
        RenderTarget mainTarget = minecraft.getMainRenderTarget();
        if (mainTarget == null) {
            return;
        }
        int previousFbo = GL11.glGetInteger(GL30.GL_FRAMEBUFFER_BINDING);
        int[] previousViewport = new int[4];
        GL11.glGetIntegerv(GL11.GL_VIEWPORT, previousViewport);
        try {
            mainTarget.bindWrite(false);
            uiSeparation.compositeUIToOutput(0);
        } catch (Exception e) {
            LOGGER.error("UI composite failed: {}", e.getMessage());
        } finally {
            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, previousFbo);
            GL11.glViewport(previousViewport[0], previousViewport[1], previousViewport[2], previousViewport[3]);
        }
    }

    @Inject(method = "resize", at = @At("HEAD"))
    private void frameGeneration$onResize(int width, int height, CallbackInfo ci) {
        if (!SelfContainedNativeLoader.isNativeLoaded() || !FSR3Config.isEnabled()) {
            return;
        }

        // P0-01: Critical operations keep ReentrantLock, timeout reduced from 500ms to 50ms
        try {
            if (!criticalLock.tryLock(50, TimeUnit.MILLISECONDS)) {
                LOGGER.warn("[MixinGameRenderer] Critical op timeout on resize, skipping");
                return;
            }
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            LOGGER.warn("[MixinGameRenderer] Critical op interrupted on resize, skipping");
            return;
        }
        try {
            if (!FSR3Manager.isFSR3EnabledStatic()) return;
            frameGeneration$displayWidth = width;
            frameGeneration$displayHeight = height;
            float renderScale = FSR3Manager.getRenderScaleStatic();
            frameGeneration$renderWidth = (int)(width * renderScale);
            frameGeneration$renderHeight = (int)(height * renderScale);
            frameGeneration$createFSR3RenderTarget();
            try {
                FSR3Native.updateFSR3ContextDimensions(frameGeneration$renderWidth, frameGeneration$renderHeight,
                                                       frameGeneration$displayWidth, frameGeneration$displayHeight);
            } catch (UnsatisfiedLinkError e) {
                LOGGER.warn("Native library not ready yet: {}", e.getMessage());
                return;
            }

            frameGeneration$fsrRendererInitialized = false;
            frameGeneration$optimizedFSRInitialized = false;
        } finally {
            criticalLock.unlock();
        }
    }

    @Unique
    private static boolean frameGeneration$initializeFSR3(Window window) {
        frameGeneration$displayWidth = frameGeneration$getWindowWidth(window);
        frameGeneration$displayHeight = frameGeneration$getWindowHeight(window);
        float renderScale = FSR3Manager.getRenderScaleStatic();
        frameGeneration$renderWidth = (int)(frameGeneration$displayWidth * renderScale);
        frameGeneration$renderHeight = (int)(frameGeneration$displayHeight * renderScale);
        frameGeneration$createFSR3RenderTarget();
        LOGGER.info("FSR3 initialization: render={}x{}, display={}x{}", frameGeneration$renderWidth, frameGeneration$renderHeight, frameGeneration$displayWidth, frameGeneration$displayHeight);
        return FSR3Manager.initializeFSR3Static(frameGeneration$renderWidth, frameGeneration$renderHeight,
            frameGeneration$displayWidth, frameGeneration$displayHeight);
    }

    @Unique
    private static void frameGeneration$createFSR3RenderTarget() {
        if (frameGeneration$fsr3RenderTarget != null) {
            frameGeneration$fsr3RenderTarget.destroyBuffers();
            frameGeneration$fsr3RenderTarget = null;
        }
        frameGeneration$fsr3RenderTarget = new TextureTarget(frameGeneration$renderWidth, frameGeneration$renderHeight, true, false);
    }

    @Unique
    private static void frameGeneration$updateResolution(Window window) {
        int currentWidth = frameGeneration$getWindowWidth(window);
        int currentHeight = frameGeneration$getWindowHeight(window);
        if (currentWidth != frameGeneration$displayWidth || currentHeight != frameGeneration$displayHeight) {
            LOGGER.info("Resolution changed: {}x{} -> {}x{}", 
                frameGeneration$displayWidth, frameGeneration$displayHeight, 
                currentWidth, currentHeight);

            frameGeneration$displayWidth = currentWidth;
            frameGeneration$displayHeight = currentHeight;
            float renderScale = FSR3Manager.getRenderScaleStatic();
            frameGeneration$renderWidth = (int)(currentWidth * renderScale);
            frameGeneration$renderHeight = (int)(currentHeight * renderScale);

            LOGGER.info("Creating FSR3 render target...");
            frameGeneration$createFSR3RenderTarget();

            LOGGER.info("Calling FSR3Native.updateFSR3ContextDimensions()...");
            try {
                FSR3Native.updateFSR3ContextDimensions(frameGeneration$renderWidth, frameGeneration$renderHeight,
                                                       frameGeneration$displayWidth, frameGeneration$displayHeight);
                LOGGER.info("updateFSR3ContextDimensions() completed");
            } catch (Exception e) {
                LOGGER.error("updateFSR3ContextDimensions() failed: {}", e.getMessage(), e);
            }

            frameGeneration$fsrRendererInitialized = false;
            frameGeneration$optimizedFSRInitialized = false;
            LOGGER.info("Renderer state reset completed");
        }
    }

    @Unique
    private static void frameGeneration$captureMVPMatrices(Minecraft minecraft) {
        try {
            frameGeneration$previousViewMatrix.set(frameGeneration$currentViewMatrix);
            frameGeneration$previousProjectionMatrix.set(frameGeneration$currentProjectionMatrix);

            boolean viewMatrixCaptured = false;
            boolean projMatrixCaptured = false;

            // Use RenderSystem public API instead of reflection
            PoseStack poseStack = RenderSystem.getModelViewStack();
            if (poseStack != null && poseStack.last() != null) {
                Matrix4f viewModelMatrix = poseStack.last().pose();
                if (viewModelMatrix != null) {
                    frameGeneration$currentViewMatrix = new Matrix4f(viewModelMatrix).invert();
                    viewMatrixCaptured = true;
                }
            } else {
                LOGGER.debug("PoseStack is null or empty, cannot capture view matrix");
            }

            Matrix4f projMatrix = null;

            // Use GameRendererAccessor instead of reflection
            if (minecraft.gameRenderer != null) {
                try {
                    GameRendererAccessor accessor = (GameRendererAccessor) minecraft.gameRenderer;
                    projMatrix = accessor.framegeneration$getProjectionMatrix(1.0);
                } catch (Exception e) {
                    LOGGER.debug("Failed to get projection matrix via accessor: {}", e.getMessage());
                }
            } else {
                LOGGER.warn("minecraft.gameRenderer is null, cannot get projection matrix");
                return;
            }

            if (projMatrix != null) {
                frameGeneration$currentProjectionMatrix = new Matrix4f(projMatrix);
                projMatrixCaptured = true;
            }

            if (!viewMatrixCaptured || !projMatrixCaptured) {
                LOGGER.warn("Failed to capture complete MVP matrices. View: {}, Proj: {}",
                    viewMatrixCaptured, projMatrixCaptured);
                return;
            }

            if (isZeroMatrix(frameGeneration$currentViewMatrix) ||
                isZeroMatrix(frameGeneration$currentProjectionMatrix)) {
                LOGGER.warn("Captured matrices are zero matrices, not using them");
                return;
            }

            frameGeneration$currentViewMatrix.get(frameGeneration$currentViewArray);
            frameGeneration$currentProjectionMatrix.get(frameGeneration$currentProjArray);
            frameGeneration$previousViewMatrix.get(frameGeneration$previousViewArray);
            frameGeneration$previousProjectionMatrix.get(frameGeneration$previousProjArray);

            FSR3Native.setMVPMatrices(frameGeneration$currentViewArray, frameGeneration$currentProjArray);
            FSR3Native.setPreviousMVPMatrices(frameGeneration$previousViewArray, frameGeneration$previousProjArray);

            frameGeneration$matricesInitialized = true;

        } catch (Exception e) {
            LOGGER.error("Failed to capture MVP matrices: {}", e.getMessage(), e);
        }
    }

    @Unique
    private static boolean isZeroMatrix(Matrix4f matrix) {
        if (matrix == null) return true;
        for (int i = 0; i < 4; i++) {
            for (int j = 0; j < 4; j++) {
                if (Math.abs(matrix.get(i, j)) > 0.001f) {
                    return false;
                }
            }
        }
        return true;
    }

    @Unique
    private static void frameGeneration$cleanup() {
        LOGGER.info("Cleaning up FSR3 resources...");
        Throwable failure = null;
        Runnable[] cleanupSteps = {
            () -> {
                RenderTarget target = frameGeneration$fsr3RenderTarget;
                frameGeneration$fsr3RenderTarget = null;
                if (target != null) {
                    target.destroyBuffers();
                }
            },
            () -> FSRRenderer.getInstance().cleanup(),
            () -> OptimizedGLVulkanFSR.getInstance().cleanup(),
            () -> FSR3Manager.getInstance().shutdown()
        };
        try {
            for (int i = 0; i < cleanupSteps.length; i++) {
                try {
                    cleanupSteps[i].run();
                } catch (Throwable t) {
                    LOGGER.error("FSR3 cleanup step {} failed: {}", i, t.getMessage(), t);
                    if (failure == null) {
                        failure = t;
                    } else {
                        failure.addSuppressed(t);
                    }
                }
            }
        } finally {
            frameGeneration$fsr3Initialized = false;
            frameGeneration$fsrRendererInitialized = false;
            frameGeneration$optimizedFSRInitialized = false;
        }

        if (failure == null) {
            LOGGER.info("FSR3 resources cleaned up successfully");
        } else {
            frameGeneration$rethrowCleanupFailure(failure);
        }
    }

    @Unique
    private static void frameGeneration$rethrowCleanupFailure(Throwable failure) {
        if (failure instanceof RuntimeException runtimeException) {
            throw runtimeException;
        }
        if (failure instanceof Error error) {
            throw error;
        }
        throw new RuntimeException("FSR3 cleanup failed", failure);
    }

    @Inject(method = "close", at = @At("HEAD"))
    private void frameGeneration$onClose(CallbackInfo ci) {
        criticalLock.lock();
        Throwable failure = null;
        try {
            try {
                frameGeneration$abortFrame();
                frameGeneration$cleanup();
            } catch (Throwable t) {
                failure = t;
            }
            try {
                FSR3Mod.cleanupOnRenderThread();
            } catch (Throwable t) {
                if (failure == null) {
                    failure = t;
                } else {
                    failure.addSuppressed(t);
                }
            }
        } finally {
            criticalLock.unlock();
        }
        if (failure != null) {
            frameGeneration$rethrowCleanupFailure(failure);
        }
    }
}
