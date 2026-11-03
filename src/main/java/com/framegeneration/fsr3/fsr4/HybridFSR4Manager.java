package com.framegeneration.fsr3.fsr4;

import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Native;
import com.framegeneration.fsr3.FSRHardwareManager;
import com.framegeneration.fsr3.FSR3VulkanUtils;
import org.slf4j.LoggerFactory;
import org.slf4j.Logger;

import java.nio.ByteBuffer;
import java.nio.FloatBuffer;
import java.util.concurrent.atomic.AtomicInteger;

public class HybridFSR4Manager {
    private static final Logger LOGGER = LoggerFactory.getLogger(FSR3Constants.MOD_ID + "/HybridFSR4");
    private static volatile HybridFSR4Manager instance;
    private static final Object LOCK = new Object();

    public static HybridFSR4Manager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new HybridFSR4Manager();
                }
            }
        }
        return instance;
    }

    public enum HybridMode {
        OFFICIAL_SDK_PRIMARY(" SDK "),
        LIGHTWEIGHT_NN_PRIMARY(" NN "),
        HYBRID_BLEND(""),
        FALLBACK_FSR3(" FSR3");

        private final String description;

        HybridMode(String description) {
            this.description = description;
        }

        public String getDescription() {
            return description;
        }
    }

    private HybridMode currentMode = HybridMode.OFFICIAL_SDK_PRIMARY;
    private HybridMode preferredMode = HybridMode.OFFICIAL_SDK_PRIMARY;
    private volatile boolean initialized = false;

    private final Object hybridLock = new Object();

    private int srcWidth, srcHeight;
    private int dstWidth, dstHeight;

    private OfficialSDKRenderer officialRenderer;
    private LightweightNNRenderer lightweightRenderer;

    private float blendFactor = 0.5f;
    private boolean enableHybrid = true;
    private final AtomicInteger frameCount = new AtomicInteger(0);
    private final AtomicInteger officialFrameCount = new AtomicInteger(0);
    private final AtomicInteger lightweightFrameCount = new AtomicInteger(0);
    private final AtomicInteger hybridFrameCount = new AtomicInteger(0);

    private boolean supportsOfficialSDK = false;
    private boolean supportsLightweightNN = false;
    private String fallbackReason = "";

    private float lastFrameTimeMs = 0.0f;
    private float averageFrameTimeMs = 0.0f;
    private float currentFPS = 0.0f;
    private long lastFrameTimestamp = 0;

    private final AtomicInteger consecutiveErrors = new AtomicInteger(0);
    private static final int MAX_CONSECUTIVE_ERRORS = 3;

    private volatile boolean depthBufferAvailable = true;
    private volatile boolean depthBufferChecked = false;

    private float sharpness = 0.5f;
    private boolean enableEdgeEnhancement = true;
    private boolean enableColorCorrection = true;

    protected HybridFSR4Manager() {
        lastFrameTimestamp = System.nanoTime();
    }

    public boolean initialize(int srcW, int srcH, int dstW, int dstH) {
        if (initialized) {
            LOGGER.info("[HybridFSR4] ");
            return true;
        }

        LOGGER.info("[HybridFSR4]  FSR4 ...");
        LOGGER.info("[HybridFSR4] : {}x{} -> {}x{}", srcW, srcH, dstW, dstH);

        this.srcWidth = srcW;
        this.srcHeight = srcH;
        this.dstWidth = dstW;
        this.dstHeight = dstH;

        detectCapabilities();

        selectOptimalMode();

        initializeRenderers();

        initialized = true;
        LOGGER.info("[HybridFSR4] , : {}", currentMode.name());
        LOGGER.info("[HybridFSR4] : {}", fallbackReason);
        LOGGER.info("[HybridFSR4] : edgeEnhancement={}, colorCorrection={}, sharpness={}",
            enableEdgeEnhancement, enableColorCorrection, sharpness);

        return true;
    }

    private void detectCapabilities() {
        LOGGER.info("[HybridFSR4] ...");

        supportsOfficialSDK = detectOfficialSDKSupport();
        LOGGER.info("[HybridFSR4]  SDK : {}", supportsOfficialSDK);

        supportsLightweightNN = detectLightweightNNSupport();
        LOGGER.info("[HybridFSR4]  NN : {}", supportsLightweightNN);
    }

    private boolean detectOfficialSDKSupport() {
        if (!FSR3Native.FSR4Facade.isAvailable()) {
            return false;
        }

        String gpuName = FSRHardwareManager.getGPUName();
        if (gpuName == null) {
            return false;
        }

        String lower = gpuName.toLowerCase();

        boolean hasFP8 = lower.contains("rtx 40") || lower.contains("rtx 50") ||
                         lower.contains("rx 8") || lower.contains("arc b");

        boolean hasVulkan = FSR3VulkanUtils.checkExtensionSupport(
            "VK_KHR_shader_float16_int8"
        );

        return hasFP8 && hasVulkan;
    }

    private boolean detectLightweightNNSupport() {
        return FSR3VulkanUtils.checkExtensionSupport(
            "VK_KHR_compute_shader_derivatives"
        );
    }

    private void selectOptimalMode() {
        if (preferredMode == HybridMode.OFFICIAL_SDK_PRIMARY && supportsOfficialSDK) {
            currentMode = HybridMode.OFFICIAL_SDK_PRIMARY;
            fallbackReason = " SDK ";
        } else if (supportsLightweightNN) {
            currentMode = HybridMode.LIGHTWEIGHT_NN_PRIMARY;
            fallbackReason = " NN ( SDK )";
        } else {
            currentMode = HybridMode.FALLBACK_FSR3;
            fallbackReason = " FSR3 ( AI )";
        }

        if (enableHybrid && supportsOfficialSDK && supportsLightweightNN) {
            currentMode = HybridMode.HYBRID_BLEND;
            fallbackReason = " ( SDK +  NN)";
        }
    }

    private void initializeRenderers() {
        switch (currentMode) {
            case OFFICIAL_SDK_PRIMARY:
            case HYBRID_BLEND:
                officialRenderer = new OfficialSDKRenderer();
                if (!officialRenderer.initialize(srcWidth, srcHeight, dstWidth, dstHeight)) {
                    LOGGER.warn("[HybridFSR4] ");
                    if (supportsLightweightNN) {
                        currentMode = HybridMode.LIGHTWEIGHT_NN_PRIMARY;
                        fallbackReason = " SDK ,  NN";
                    }
                }
                break;
            default:
                break;
        }

        if (currentMode == HybridMode.LIGHTWEIGHT_NN_PRIMARY || currentMode == HybridMode.HYBRID_BLEND) {
            lightweightRenderer = new LightweightNNRenderer();
            if (!lightweightRenderer.initialize(srcWidth, srcHeight, dstWidth, dstHeight)) {
                LOGGER.warn("[HybridFSR4] ");
                currentMode = HybridMode.FALLBACK_FSR3;
                fallbackReason = " AI ,  FSR3";
            }
        }
    }

    public boolean dispatchUpscale(long colorTexture, long outputTexture) {
        if (!initialized) {
            return false;
        }

        frameCount.incrementAndGet();

        if (LOGGER.isDebugEnabled()) {
            LOGGER.debug("[HybridFSR4] Dispatching with edgeEnhancement={}, colorCorrection={}",
                enableEdgeEnhancement, enableColorCorrection);
        }

        boolean success = false;

        switch (currentMode) {
            case OFFICIAL_SDK_PRIMARY:
                officialFrameCount.incrementAndGet();
                success = officialRenderer != null &&
                       officialRenderer.dispatchUpscale(colorTexture, outputTexture, enableEdgeEnhancement, enableColorCorrection);
                break;

            case LIGHTWEIGHT_NN_PRIMARY:
                lightweightFrameCount.incrementAndGet();
                success = lightweightRenderer != null &&
                       lightweightRenderer.dispatchUpscale(colorTexture, outputTexture, enableEdgeEnhancement, enableColorCorrection);
                break;

            case HYBRID_BLEND:
                success = dispatchHybridUpscale(colorTexture, outputTexture);
                break;

            case FALLBACK_FSR3:
                long depthTexture = 0L;

                if (!depthBufferChecked) {
                    depthBufferChecked = true;
                    try {
                        Class<?> depthBufferClass = Class.forName("com.framegeneration.fsr3.depth.FSR3DepthBuffer");
                        Object depthBuffer = depthBufferClass.getMethod("getInstance").invoke(null);
                        if (depthBuffer != null) {
                            depthTexture = (Long) depthBufferClass.getMethod("getDepthTexture").invoke(depthBuffer);
                            depthBufferAvailable = true;
                        } else {
                            LOGGER.warn("[HybridFSR4] Depth buffer not available");
                            depthBufferAvailable = false;
                        }
                    } catch (ClassNotFoundException e) {
                        LOGGER.warn("[HybridFSR4] FSR3DepthBuffer not found", e);
                        depthBufferAvailable = false;
                    } catch (NoSuchMethodException e) {
                        LOGGER.warn("[HybridFSR4] FSR3DepthBuffer method not found", e);
                        depthBufferAvailable = false;
                    } catch (Exception e) {
                        LOGGER.warn("[HybridFSR4] Error getting depth", e);
                        depthBufferAvailable = false;
                    }
                } else if (depthBufferAvailable) {
                    try {
                        Class<?> depthBufferClass = Class.forName("com.framegeneration.fsr3.depth.FSR3DepthBuffer");
                        Object depthBuffer = depthBufferClass.getMethod("getInstance").invoke(null);
                        if (depthBuffer != null) {
                            depthTexture = (Long) depthBufferClass.getMethod("getDepthTexture").invoke(depthBuffer);
                        }
                    } catch (Exception e) {
                        LOGGER.warn("[HybridFSR4] Error", e);
                        depthBufferAvailable = false;
                        depthTexture = 0L;
                    }
                }

                if (!depthBufferAvailable) {
                    LOGGER.debug("[HybridFSR4] Falling back to FSR3");
                }

                float[] currentView = FSR3Native.MatrixFacade.getCurrentViewMatrix();
                float[] currentProj = FSR3Native.MatrixFacade.getCurrentProjectionMatrix();
                float[] previousView = FSR3Native.MatrixFacade.getPreviousViewMatrix();
                float[] previousProj = FSR3Native.MatrixFacade.getPreviousProjectionMatrix();

                boolean matricesValid = areMatricesValid(currentView) && areMatricesValid(currentProj) &&
                                       areMatricesValid(previousView) && areMatricesValid(previousProj);

                if (!matricesValid) {
                    LOGGER.warn("[HybridFSR4] Matrices invalid, using FSR3 fallback ()");
                    success = FSR3Native.dispatchFSR3UpscaleWithParams(
                        colorTexture, outputTexture,
                        srcWidth, srcHeight, dstWidth, dstHeight
                    );
                } else {
                    float jitterX = 0.0f;
                    float jitterY = 0.0f;

                    success = FSR3Native.dispatchFSR3UpscaleCompleteWithMatrices(
                        colorTexture, depthTexture, 0L,
                        outputTexture,
                        srcWidth, srcHeight, dstWidth, dstHeight,
                        jitterX, jitterY,
                        java.nio.FloatBuffer.wrap(currentView),
                        java.nio.FloatBuffer.wrap(currentProj),
                        java.nio.FloatBuffer.wrap(previousView),
                        java.nio.FloatBuffer.wrap(previousProj)
                    );
                }
                break;

            default:
                success = false;
        }

        onFrameDispatched(success);
        return success;
    }

    private boolean dispatchHybridUpscale(long colorTexture, long outputTexture) {
        synchronized (hybridLock) {
            boolean officialSuccess = false;
            boolean lightweightSuccess = false;

            officialSuccess = officialRenderer.dispatchUpscale(colorTexture, outputTexture, enableEdgeEnhancement, enableColorCorrection);
            lightweightSuccess = lightweightRenderer.dispatchUpscale(colorTexture, outputTexture, enableEdgeEnhancement, enableColorCorrection);

            if (officialSuccess && lightweightSuccess) {
                hybridFrameCount.incrementAndGet();
                return blendResults(colorTexture, outputTexture);
            } else if (officialSuccess) {
                officialFrameCount.incrementAndGet();
                return true;
            } else if (lightweightSuccess) {
                lightweightFrameCount.incrementAndGet();
                return true;
            }

            LOGGER.warn("[HybridFSR4] , ");
            return tryFallback();
        }
    }

    private boolean blendResults(long colorTexture, long outputTexture) {
        try {
            return FSR3Native.blendFSR4OutputsBoolean(colorTexture, outputTexture, blendFactor);
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("[HybridFSR4] native blend ,  Java ", e);
            return blendResultsJava(colorTexture, outputTexture);
        }
    }

    private boolean blendResultsJava(long colorTexture, long outputTexture) {
        if (colorTexture == 0 || outputTexture == 0) {
            LOGGER.error("[HybridFSR4] Java blend ");
            return false;
        }
        try {
            org.lwjgl.opengl.GL30.glBindFramebuffer(org.lwjgl.opengl.GL30.GL_READ_FRAMEBUFFER, 0);
            org.lwjgl.opengl.GL30.glBindFramebuffer(org.lwjgl.opengl.GL30.GL_DRAW_FRAMEBUFFER, 0);
            org.lwjgl.opengl.GL30.glEnable(org.lwjgl.opengl.GL30.GL_BLEND);
            org.lwjgl.opengl.GL30.glBlendFunc(org.lwjgl.opengl.GL30.GL_SRC_ALPHA, org.lwjgl.opengl.GL30.GL_ONE_MINUS_SRC_ALPHA);
            org.lwjgl.opengl.GL11.glBindTexture(org.lwjgl.opengl.GL11.GL_TEXTURE_2D, (int) colorTexture);
            org.lwjgl.opengl.GL30.glBindFramebuffer(org.lwjgl.opengl.GL30.GL_DRAW_FRAMEBUFFER, 0);
            org.lwjgl.opengl.GL30.glBlitFramebuffer(0, 0, srcWidth, srcHeight,
                0, 0, dstWidth, dstHeight,
                org.lwjgl.opengl.GL11.GL_COLOR_BUFFER_BIT, org.lwjgl.opengl.GL11.GL_LINEAR);
            org.lwjgl.opengl.GL30.glDisable(org.lwjgl.opengl.GL30.GL_BLEND);
            return true;
        } catch (Exception e) {
            LOGGER.error("[HybridFSR4] Java blend ", e);
            return false;
        }
    }

    private boolean tryFallback() {
        if (officialRenderer != null) {
            LOGGER.info("[HybridFSR4]  SDK ");
            currentMode = HybridMode.OFFICIAL_SDK_PRIMARY;
            fallbackReason = ",  SDK";
            return true;
        }

        if (lightweightRenderer != null) {
            LOGGER.info("[HybridFSR4]  NN ");
            currentMode = HybridMode.LIGHTWEIGHT_NN_PRIMARY;
            fallbackReason = ",  NN";
            return true;
        }

        LOGGER.error("[HybridFSR4] ");
        currentMode = HybridMode.FALLBACK_FSR3;
        fallbackReason = ",  FSR3";
        return false;
    }

    public void setBlendFactor(float factor) {
        this.blendFactor = Math.max(0.0f, Math.min(1.0f, factor));
    }

    public float getBlendFactor() {
        return blendFactor;
    }

    public void setPreferredMode(HybridMode mode) {
        synchronized (hybridLock) {
            this.preferredMode = mode;
            if (initialized) {
                selectOptimalMode();
            }
        }
    }

    public void setEnableHybrid(boolean enable) {
        this.enableHybrid = enable;
        if (initialized) {
            selectOptimalMode();
            initializeRenderers();
        }
    }

    public void updateResolution(int srcW, int srcH, int dstW, int dstH) {
        if (srcW <= 0 || srcH <= 0 || dstW <= 0 || dstH <= 0) {
            LOGGER.error("[HybridFSR4] Invalid resolution dimensions: {}x{} -> {}x{}", srcW, srcH, dstW, dstH);
            return;
        }
        this.srcWidth = srcW;
        this.srcHeight = srcH;
        this.dstWidth = dstW;
        this.dstHeight = dstH;

        if (officialRenderer != null) {
            officialRenderer.updateResolution(srcW, srcH, dstW, dstH);
        }
        if (lightweightRenderer != null) {
            lightweightRenderer.updateResolution(srcW, srcH, dstW, dstH);
        }
    }

    public void cleanup() {
        if (!initialized) {
            return;
        }

        LOGGER.info("[HybridFSR4] ...");

        if (officialRenderer != null) {
            officialRenderer.cleanup();
            officialRenderer = null;
        }

        if (lightweightRenderer != null) {
            lightweightRenderer.cleanup();
            lightweightRenderer = null;
        }

        initialized = false;
        LOGGER.info("[HybridFSR4] ");
    }

    public String getStatus() {
        return String.format(
            "[HybridFSR4] : %s | : %d (: %d, : %d, : %d) | : %s",
            currentMode.name(),
            frameCount.get(),
            officialFrameCount.get(),
            lightweightFrameCount.get(),
            hybridFrameCount.get(),
            fallbackReason
        );
    }

    public HybridMode getCurrentMode() {
        return currentMode;
    }

    public boolean isInitialized() {
        return initialized;
    }

    public String getFallbackReason() {
        return fallbackReason;
    }

    public int getFrameCount() {
        return frameCount.get();
    }

    public void onFrameDispatched(boolean success) {
        recordFramePerformance();

        if (!success) {
            int errors = consecutiveErrors.incrementAndGet();
            if (errors >= MAX_CONSECUTIVE_ERRORS) {
                handleDispatchError();
            }
        } else {
            consecutiveErrors.set(0);
        }
    }

    private void recordFramePerformance() {
        long currentTime = System.nanoTime();
        long elapsedNs = currentTime - lastFrameTimestamp;
        lastFrameTimeMs = elapsedNs / 1_000_000.0f;
        averageFrameTimeMs = averageFrameTimeMs * 0.9f + lastFrameTimeMs * 0.1f;
        currentFPS = 1000.0f / Math.max(lastFrameTimeMs, 0.001f);
        lastFrameTimestamp = currentTime;
    }

    private void handleDispatchError() {
        LOGGER.warn("[HybridFSR4] {}，", consecutiveErrors.get());
        triggerFallback();
    }

    private void triggerFallback() {
        synchronized (hybridLock) {
            switch (currentMode) {
                case OFFICIAL_SDK_PRIMARY:
                    if (supportsLightweightNN) {
                        LOGGER.info("[HybridFSR4]  SDK  NN");
                        currentMode = HybridMode.LIGHTWEIGHT_NN_PRIMARY;
                        fallbackReason = " SDK ， NN";
                        if (officialRenderer != null) {
                            officialRenderer.cleanup();
                            officialRenderer = null;
                        }
                        lightweightRenderer = new LightweightNNRenderer();
                        lightweightRenderer.initialize(srcWidth, srcHeight, dstWidth, dstHeight);
                    } else {
                        LOGGER.info("[HybridFSR4]  SDK  FSR3");
                        currentMode = HybridMode.FALLBACK_FSR3;
                        fallbackReason = " SDK ， FSR3";
                        if (officialRenderer != null) {
                            officialRenderer.cleanup();
                            officialRenderer = null;
                        }
                    }
                    break;

                case LIGHTWEIGHT_NN_PRIMARY:
                    LOGGER.info("[HybridFSR4]  NN  FSR3");
                    currentMode = HybridMode.FALLBACK_FSR3;
                    fallbackReason = " NN ， FSR3";
                    if (lightweightRenderer != null) {
                        lightweightRenderer.cleanup();
                        lightweightRenderer = null;
                    }
                    break;

                case HYBRID_BLEND:
                    LOGGER.info("[HybridFSR4] ， SDK");
                    currentMode = HybridMode.OFFICIAL_SDK_PRIMARY;
                    fallbackReason = "， SDK";
                    if (lightweightRenderer != null) {
                        lightweightRenderer.cleanup();
                        lightweightRenderer = null;
                    }
                    break;

                case FALLBACK_FSR3:
                    LOGGER.error("[HybridFSR4] ，");
                    break;
            }

            consecutiveErrors.set(0);
        }
    }

    public void setSharpness(float sharpness) {
        this.sharpness = Math.max(0.0f, Math.min(1.0f, sharpness));
        if (officialRenderer != null) {
            FSR3Native.setSharpnessForContext(0L, this.sharpness);
        }
    }

    public float getSharpness() {
        return sharpness;
    }

    public void setEnableEdgeEnhancement(boolean enable) {
        boolean previous = this.enableEdgeEnhancement;
        this.enableEdgeEnhancement = enable;
        if (previous != enable) {
            LOGGER.info("[HybridFSR4] Edge enhancement {}", enable ? "enabled" : "disabled");
        }
    }

    public boolean isEdgeEnhancementEnabled() {
        return enableEdgeEnhancement;
    }

    public void setEnableColorCorrection(boolean enable) {
        boolean previous = this.enableColorCorrection;
        this.enableColorCorrection = enable;
        if (previous != enable) {
            LOGGER.info("[HybridFSR4] Color correction {}", enable ? "enabled" : "disabled");
        }
    }

    public boolean isColorCorrectionEnabled() {
        return enableColorCorrection;
    }

    public float getLastFrameTimeMs() {
        return lastFrameTimeMs;
    }

    public float getAverageFrameTimeMs() {
        return averageFrameTimeMs;
    }

    public float getCurrentFPS() {
        return currentFPS;
    }

    public String getPerformanceStats() {
        return String.format(
            "[HybridFSR4 ] FPS: %.1f | ：%.2fms (：%.2fms) | ：%d",
            currentFPS, lastFrameTimeMs, averageFrameTimeMs, consecutiveErrors.get()
        );
    }

    static class OfficialSDKRenderer {
        private volatile boolean initialized = false;
        private int srcW, srcH, dstW, dstH;

        boolean initialize(int srcW, int srcH, int dstW, int dstH) {
            LOGGER.info("[HybridFSR4/Official] ...");
            this.srcW = srcW;
            this.srcH = srcH;
            this.dstW = dstW;
            this.dstH = dstH;

            try {
                boolean result = FSR3Native.nativeInitializeOfficialFrameGeneration(
                    0, 0, 0, 0,
                    srcW, srcH, dstW, dstH,
                    false, FSR3Config.isDepthInverted(),
                    false, FSR3Config.isDebugEnabled()
                );

                if (result) {
                    initialized = true;
                    LOGGER.info("[HybridFSR4/Official] ");
                } else {
                    LOGGER.warn("[HybridFSR4/Official] ");
                }
            } catch (UnsatisfiedLinkError e) {
                LOGGER.error("[HybridFSR4/Official] nativeInitializeOfficialFrameGeneration not found", e);
            } catch (NullPointerException e) {
                LOGGER.error("[HybridFSR4/Official] nativeInitializeOfficialFrameGeneration NPE", e);
            } catch (Exception e) {
                LOGGER.error("[HybridFSR4/Official] nativeInitializeOfficialFrameGeneration failed", e);
            }

            return initialized;
        }

        boolean dispatchUpscale(long colorTex, long outputTex, boolean edgeEnhancement, boolean colorCorrection) {
            if (!initialized) return false;
            try {
                return FSR3Native.executeFSR4AIUpscale(colorTex, outputTex, srcW, srcH, dstW, dstH);
            } catch (UnsatisfiedLinkError e) {
                LOGGER.error("[HybridFSR4/Official] executeFSR4AIUpscale not found", e);
                return false;
            } catch (Exception e) {
                LOGGER.error("[HybridFSR4/Official] executeFSR4AIUpscale failed", e);
                return false;
            }
        }

        void updateResolution(int srcW, int srcH, int dstW, int dstH) {
            this.srcW = srcW;
            this.srcH = srcH;
            this.dstW = dstW;
            this.dstH = dstH;
        }

        void cleanup() {
            if (initialized) {
                try {
                    FSR3Native.nativeCleanupOfficialFrameGeneration();
                } catch (UnsatisfiedLinkError e) {
                    LOGGER.error("[HybridFSR4/Official] nativeCleanupOfficialFrameGeneration not found", e);
                } catch (Exception e) {
                    LOGGER.error("[HybridFSR4/Official] nativeCleanupOfficialFrameGeneration failed", e);
                }
                initialized = false;
            }
        }
    }

    static class LightweightNNRenderer {
        private boolean initialized = false;
        private int srcW, srcH, dstW, dstH;
        private long pipelineHandle = 0;

        boolean initialize(int srcW, int srcH, int dstW, int dstH) {
            LOGGER.info("[HybridFSR4/Lightweight] ...");
            this.srcW = srcW;
            this.srcH = srcH;
            this.dstW = dstW;
            this.dstH = dstH;

            initialized = createComputePipeline();
            return initialized;
        }

        private boolean createComputePipeline() {
            pipelineHandle = FSR3Native.createLightweightNNPipeline(srcW, srcH, dstW, dstH);
            return pipelineHandle != 0;
        }

        boolean dispatchUpscale(long colorTex, long outputTex, boolean edgeEnhancement, boolean colorCorrection) {
            if (!initialized || pipelineHandle == 0) return false;
            return FSR3Native.dispatchLightweightNN(pipelineHandle, colorTex, outputTex);
        }

        void updateResolution(int srcW, int srcH, int dstW, int dstH) {
            if (pipelineHandle != 0) {
                FSR3Native.destroyLightweightNNPipeline(pipelineHandle);
            }
            this.srcW = srcW;
            this.srcH = srcH;
            this.dstW = dstW;
            this.dstH = dstH;
            createComputePipeline();
        }

        void cleanup() {
            if (pipelineHandle != 0) {
                FSR3Native.destroyLightweightNNPipeline(pipelineHandle);
                pipelineHandle = 0;
            }
            initialized = false;
        }
    }

    private boolean areMatricesValid(float[] matrix) {
        if (matrix == null || matrix.length != 16) {
            return false;
        }
        for (float value : matrix) {
            if (Float.isNaN(value) || Float.isInfinite(value)) {
                return false;
            }
        }
        return true;
    }
}
