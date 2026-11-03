package com.framegeneration.mixin;

import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Manager;
import com.framegeneration.fsr3.FSR3Native;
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
import net.minecraft.client.renderer.Rect2i;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import org.joml.Matrix4f;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Unique;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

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

    @Inject(method = "render", at = @At("HEAD"))
    private void frameGeneration$onRenderStart(float partialTick, long nanoTime, boolean renderLevel, CallbackInfo ci) {
        if (!SelfContainedNativeLoader.isNativeLoaded() || !FSR3Config.isEnabled()) {
            return;
        }

        // P0-01: AtomicBoolean CAS replaces 500ms ReentrantLock
        // On failure = previous frame FSR still processing, skip this frame (no blocking)
        if (!fsrProcessing.compareAndSet(false, true)) {
            if (LOGGER.isDebugEnabled())
                LOGGER.debug("[MixinGameRenderer] FSR still processing, skipping frame");
            return;
        }
        try {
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
                    frameGeneration$initializeFSR3(window);
                    frameGeneration$fsr3Initialized = true;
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

            if (!frameGeneration$fsrRendererInitialized) {
                try {
                    FSRRenderer renderer = FSRRenderer.getInstance();
                    float renderScale = FSR3Manager.getRenderScaleStatic();
                    renderer.initialize(frameGeneration$displayWidth, frameGeneration$displayHeight, renderScale);
                    frameGeneration$fsrRendererInitialized = true;
                    if (LOGGER.isDebugEnabled())
                        LOGGER.debug("FSRRenderer initialized successfully");
                } catch (Exception e) {
                    LOGGER.warn("Failed to initialize FSRRenderer: {}", e.getMessage());
                }
            }

            if (!frameGeneration$optimizedFSRInitialized) {
                try {
                    if (LOGGER.isDebugEnabled()) {
                        LOGGER.debug("Starting OptimizedGLVulkanFSR initialization...");
                    }
                    OptimizedGLVulkanFSR optimizedFSR = OptimizedGLVulkanFSR.getInstance();
                    if (LOGGER.isDebugEnabled())
                        LOGGER.debug("Got OptimizedGLVulkanFSR instance: {}", optimizedFSR);
                    boolean frameGenEnabled = FSR3Manager.isFrameGenerationEnabledStatic();
                    if (LOGGER.isDebugEnabled())
                        LOGGER.debug("Frame generation enabled status: {}", frameGenEnabled);
                    if (!optimizedFSR.isInitialized()) {
                        if (LOGGER.isDebugEnabled())
                            LOGGER.debug("Calling initialize() method...");
                        boolean initSuccess = optimizedFSR.initialize(
                            frameGeneration$renderWidth, frameGeneration$renderHeight, 
                            frameGeneration$displayWidth, frameGeneration$displayHeight,
                            frameGenEnabled
                        );
                        if (LOGGER.isDebugEnabled())
                            LOGGER.debug("OptimizedGLVulkanFSR initialized: success={}, zeroCopy={}", 
                                initSuccess, optimizedFSR.isZeroCopyEnabled());
                    } else {
                        if (LOGGER.isDebugEnabled())
                            LOGGER.debug("OptimizedGLVulkanFSR already initialized");
                    }
                    if (LOGGER.isDebugEnabled())
                        LOGGER.debug("Setting frameGeneration$optimizedFSRInitialized = true");
                    frameGeneration$optimizedFSRInitialized = true;
                    if (LOGGER.isDebugEnabled())
                        LOGGER.debug("Initialization code block executed");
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
        } finally {
            // P0-01: Release fsrProcessing flag
            fsrProcessing.set(false);
        }
    }

    @Inject(method = "render", at = @At("RETURN"))
    private void frameGeneration$onRenderEnd(float partialTick, long nanoTime, boolean renderLevel, CallbackInfo ci) {
        if (!SelfContainedNativeLoader.isNativeLoaded() || !FSR3Config.isEnabled()) {
            return;
        }

        // P0-01: AtomicBoolean CAS replaces 500ms ReentrantLock (symmetric with HEAD)
        if (!fsrProcessing.compareAndSet(false, true)) {
            LOGGER.debug("[MixinGameRenderer] FSR still processing in RETURN, skipping");
            return;
        }
        try {
            LOGGER.debug("render() RETURN injection point reached, renderLevel={}", renderLevel);

            if (!FSR3Manager.isFSR3EnabledStatic()) {
                LOGGER.debug("FSR3 not enabled, skipping endFrame");
                return;
            }

            if (!renderLevel) {
                LOGGER.debug("Not world render phase, skipping FSR endFrame");
                return;
            }

            try {
                OptimizedGLVulkanFSR optimizedFSR = OptimizedGLVulkanFSR.getInstance();
                if (optimizedFSR.isInitialized()) {
                    LOGGER.debug("Calling optimizedFSR.endFrame()");
                    optimizedFSR.endFrame();
                    LOGGER.debug("optimizedFSR.endFrame() completed");
                    LOGGER.debug("OptimizedGLVulkanFSR.endFrame() called successfully");
                }
            } catch (Exception e) {
                LOGGER.debug("OptimizedGLVulkanFSR.endFrame() failed: {}", e.getMessage());
                try {
                    FSRRenderer renderer = FSRRenderer.getInstance();
                    renderer.endFrame();
                } catch (Exception e2) {
                    LOGGER.debug("Fallback FSRRenderer.endFrame() also failed: {}", e2.getMessage());
                }
            }

            LOGGER.debug("Preparing to call FSR3Manager.endFrameStatic()");
            FSR3Manager.endFrameStatic();
            LOGGER.debug("FSR3Manager.endFrameStatic() completed");
        } finally {
            // P0-01: Release fsrProcessing flag
            fsrProcessing.set(false);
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
    private static void frameGeneration$initializeFSR3(Window window) {
        frameGeneration$displayWidth = frameGeneration$getWindowWidth(window);
        frameGeneration$displayHeight = frameGeneration$getWindowHeight(window);
        float renderScale = FSR3Manager.getRenderScaleStatic();
        frameGeneration$renderWidth = (int)(frameGeneration$displayWidth * renderScale);
        frameGeneration$renderHeight = (int)(frameGeneration$displayHeight * renderScale);
        frameGeneration$createFSR3RenderTarget();
        LOGGER.info("FSR3 initialization: render={}x{}, display={}x{}", frameGeneration$renderWidth, frameGeneration$renderHeight, frameGeneration$displayWidth, frameGeneration$displayHeight);
        FSR3Manager.initializeFSR3Static(frameGeneration$renderWidth, frameGeneration$renderHeight, frameGeneration$displayWidth, frameGeneration$displayHeight);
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
        
        try {
            if (frameGeneration$fsr3RenderTarget != null) {
                frameGeneration$fsr3RenderTarget.destroyBuffers();
                frameGeneration$fsr3RenderTarget = null;
            }
            
            FSRRenderer renderer = FSRRenderer.getInstance();
            if (renderer != null) {
                renderer.cleanup();
            }
            
            OptimizedGLVulkanFSR optimizedFSR = OptimizedGLVulkanFSR.getInstance();
            if (optimizedFSR != null && optimizedFSR.isInitialized()) {
                optimizedFSR.cleanup();
            }
            
            FSR3Manager manager = FSR3Manager.getInstance();
            if (manager != null) {
                manager.shutdown();
            }
            
        } catch (Exception e) {
            LOGGER.error("Error during FSR3 cleanup: {}", e.getMessage());
        }
        
        frameGeneration$fsr3Initialized = false;
        frameGeneration$fsrRendererInitialized = false;
        frameGeneration$optimizedFSRInitialized = false;

        LOGGER.info("FSR3 resources cleaned up successfully");
    }

    @Inject(method = "close", at = @At("HEAD"))
    private void frameGeneration$onClose(CallbackInfo ci) {
        // P0-01: Critical operation, blocking wait
        criticalLock.lock();
        try {
            frameGeneration$cleanup();
        } finally {
            criticalLock.unlock();
        }
    }
}
