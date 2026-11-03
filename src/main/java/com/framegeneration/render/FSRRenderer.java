package com.framegeneration.render;

import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL13;
import org.lwjgl.opengl.GL30;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3CameraJitter;
import com.framegeneration.fsr3.FSR3Manager;
import com.framegeneration.mixin.RenderTargetAccessor;
import com.mojang.blaze3d.platform.Window;
import com.mojang.blaze3d.systems.RenderSystem;
import net.minecraft.client.Minecraft;

/**
 * @brief FSRRenderer component for framegeneration
 * @details Provides functionality for the FSRRenderer module.
 */
public class FSRRenderer {

    private static int getRenderTargetWidth(com.mojang.blaze3d.pipeline.RenderTarget target) {
        if (target == null) {
            return getDefaultWidth();
        }
        try {
            return ((RenderTargetAccessor) target).getWidth();
        } catch (Exception e) {
            LOGGER.debug("Failed to get RenderTarget width via accessor: {}", e.getMessage());
        }

        LOGGER.warn("[FSRRenderer] All methods to get RenderTarget width failed, returning default");
        return getDefaultWidth();
    }

    private static int getRenderTargetHeight(com.mojang.blaze3d.pipeline.RenderTarget target) {
        if (target == null) {
            return getDefaultHeight();
        }
        try {
            return ((RenderTargetAccessor) target).getHeight();
        } catch (Exception e) {
            LOGGER.debug("Failed to get RenderTarget height via accessor: {}", e.getMessage());
        }

        LOGGER.warn("[FSRRenderer] All methods to get RenderTarget height failed, returning default");
        return getDefaultHeight();
    }

    private static int getDefaultWidth() {
        try {
            Window window = Minecraft.getInstance().getWindow();
            if (window != null) {
                return window.getWidth();
            }
        } catch (Exception e) {
            LOGGER.debug(": {}", e.getMessage());
        }
        return DEFAULT_WINDOW_WIDTH;
    }

    private static int getDefaultHeight() {
        try {
            Window window = Minecraft.getInstance().getWindow();
            if (window != null) {
                return window.getHeight();
            }
        } catch (Exception e) {
            LOGGER.debug(": {}", e.getMessage());
        }
        return DEFAULT_WINDOW_HEIGHT;
    }

    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/FSRRenderer");
    private static volatile FSRRenderer instance;
    private static final Object LOCK = new Object();

    private static final int DEFAULT_WINDOW_WIDTH = FSR3Constants.DEFAULT_DISPLAY_WIDTH;
    private static final int DEFAULT_WINDOW_HEIGHT = FSR3Constants.DEFAULT_DISPLAY_HEIGHT;

    private static final int HALTON_BASE_X = 2;
    private static final int HALTON_BASE_Y = 3;

    private FSRFrameBuffer lowResBuffer;
    private FSRFrameBuffer depthBuffer;
    private FSRFrameBuffer tempBuffer;
    private FSRFrameBuffer historyBuffer;
    private FSRFrameBuffer outputBuffer;
    private FSRFrameBuffer interpolatedFrameBuffer;
    private FSRFrameBuffer lowResAccumBuffer;
    private FSRFrameBuffer temporalHistoryBuffer;

    private FSRShaderManager shaderManager;
    private FSRMotionVectorGenerator motionVectorGenerator;
    private FSRTemporalAccumulator temporalAccumulator;
    private FSROpticalFlow opticalFlow;

    private volatile boolean initialized = false;
    private int lastWidth = 0;
    private int lastHeight = 0;
    private float lastRenderScale = 1.0f;

    private int frameCount = 0;
    private boolean fsrActive = false;
    private boolean frameGenerationActive = false;

    private int logFrameCounter = 0;
    private static final int LOG_INTERVAL_FRAMES = 120;

    private float renderScale = (float) FSR3Config.getRenderScale();
    private float sharpness = (float) FSR3Config.getSharpness();
    private float jitterX = 0.0f;
    private float jitterY = 0.0f;

    private FSR3Manager cachedManager = null;
    private Minecraft cachedMc = null;

    private int haltonFrameIndex = 0;

    private static final float[] QUAD_VERTICES = {
        -1.0f, -1.0f, 0.0f, 0.0f,
         1.0f, -1.0f, 1.0f, 0.0f,
         1.0f,  1.0f, 1.0f, 1.0f,
        -1.0f,  1.0f, 0.0f, 1.0f
    };

    private static final int[] QUAD_INDICES = {0, 1, 2, 0, 2, 3};

    private int quadVAO = 0;
    private int quadVBO = 0;
    private int quadEBO = 0;

    public static FSRRenderer getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSRRenderer();
                }
            }
        }
        return instance;
    }

    private FSRRenderer() {
        lowResBuffer = new FSRFrameBuffer();
        depthBuffer = new FSRFrameBuffer();
        tempBuffer = new FSRFrameBuffer();
        historyBuffer = new FSRFrameBuffer();
        outputBuffer = new FSRFrameBuffer();
        interpolatedFrameBuffer = new FSRFrameBuffer();
        lowResAccumBuffer = new FSRFrameBuffer();
        temporalHistoryBuffer = new FSRFrameBuffer();

        shaderManager = FSRShaderManager.getInstance();
        motionVectorGenerator = new FSRMotionVectorGenerator();
        temporalAccumulator = new FSRTemporalAccumulator();
        opticalFlow = new FSROpticalFlow();
    }

    public void initialize(int displayWidth, int displayHeight, float scale) {
        if (cachedManager == null) {
            cachedManager = FSR3Manager.getInstance();
            cachedMc = Minecraft.getInstance();
        }

        if (displayWidth <= 0 || displayHeight <= 0) {
            LOGGER.error("[FSR] Cannot initialize with invalid display dimensions: {}x{}", displayWidth, displayHeight);
            return;
        }

        if (scale <= 0 || scale > 1.0f) {
            LOGGER.error("[FSR] Cannot initialize with invalid scale: {}", scale);
            scale = FSR3Constants.SCALE_QUALITY;
        }

        if (initialized && lastWidth == displayWidth && lastHeight == displayHeight && lastRenderScale == scale) {
            return;
        }

        this.renderScale = scale;
        int lowResWidth = Math.max(1, (int)(displayWidth * scale));
        int lowResHeight = Math.max(1, (int)(displayHeight * scale));

        lowResBuffer.initialize(lowResWidth, lowResHeight);
        depthBuffer.initialize(displayWidth, displayHeight);
        tempBuffer.initialize(displayWidth, displayHeight);
        historyBuffer.initialize(displayWidth, displayHeight);
        outputBuffer.initialize(displayWidth, displayHeight);
        interpolatedFrameBuffer.initialize(displayWidth, displayHeight);
        lowResAccumBuffer.initialize(lowResWidth, lowResHeight);

        motionVectorGenerator.initialize(displayWidth, displayHeight);
        temporalAccumulator.initialize(lowResWidth, lowResHeight, displayWidth, displayHeight);
        opticalFlow.initialize(displayWidth, displayHeight);

        if (quadVAO == 0) {
            createQuadVAO();
        }

        shaderManager.initialize();

        lastWidth = displayWidth;
        lastHeight = displayHeight;
        lastRenderScale = scale;
        initialized = true;

        LOGGER.info("FSR 3.0 Renderer: Initialized at {}x{} -> {}x{}",
            lowResWidth, lowResHeight, displayWidth, displayHeight);
    }

    private void createQuadVAO() {
        quadVAO = GL30.glGenVertexArrays();
        GL30.glBindVertexArray(quadVAO);

        quadVBO = GL30.glGenBuffers();
        GL30.glBindBuffer(GL30.GL_ARRAY_BUFFER, quadVBO);
        java.nio.FloatBuffer vertexBuffer = java.nio.ByteBuffer.allocateDirect(QUAD_VERTICES.length * 4)
            .order(java.nio.ByteOrder.nativeOrder()).asFloatBuffer();
        vertexBuffer.put(QUAD_VERTICES).flip();
        GL30.glBufferData(GL30.GL_ARRAY_BUFFER, vertexBuffer, GL30.GL_STATIC_DRAW);

        quadEBO = GL30.glGenBuffers();
        GL30.glBindBuffer(GL30.GL_ELEMENT_ARRAY_BUFFER, quadEBO);
        java.nio.IntBuffer indexBuffer = java.nio.ByteBuffer.allocateDirect(QUAD_INDICES.length * 4)
            .order(java.nio.ByteOrder.nativeOrder()).asIntBuffer();
        indexBuffer.put(QUAD_INDICES).flip();
        GL30.glBufferData(GL30.GL_ELEMENT_ARRAY_BUFFER, indexBuffer, GL30.GL_STATIC_DRAW);

        GL30.glVertexAttribPointer(0, 2, GL30.GL_FLOAT, false, 4 * 4, 0);
        GL30.glEnableVertexAttribArray(0);
        GL30.glVertexAttribPointer(1, 2, GL30.GL_FLOAT, false, 4 * 4, 2 * 4);
        GL30.glEnableVertexAttribArray(1);

        GL30.glBindVertexArray(0);
    }

    private float halton(int index, int base) {
        float result = 0.0f;
        float f = 1.0f / base;
        int i = index;

        while (i > 0) {
            result += f * (i % base);
            i /= base;
            f /= base;
        }

        return result;
    }

    private void updateJitter() {
        haltonFrameIndex++;
        int phaseCount = getJitterPhaseCount();
        if (haltonFrameIndex > phaseCount * 16) {
            haltonFrameIndex = haltonFrameIndex % (phaseCount * 8);
        }

        float haltonX = halton(haltonFrameIndex, HALTON_BASE_X);
        float haltonY = halton(haltonFrameIndex, HALTON_BASE_Y);

        float jitterScale = 1.0f / renderScale;
        jitterX = (haltonX - 0.5f) * 2.0f * jitterScale;
        jitterY = (haltonY - 0.5f) * 2.0f * jitterScale;
    }

    private com.mojang.blaze3d.pipeline.RenderTarget originalRenderTarget = null;

    private int savedFBO = 0;
    private int[] savedViewport = new int[4];
    private boolean savedDepthTest = false;
    private boolean savedBlend = false;
    private boolean savedCullFace = false;

    public void beginFrame() {
        if (cachedManager == null) {
            cachedManager = FSR3Manager.getInstance();
            cachedMc = Minecraft.getInstance();
        }

        if (cachedMc == null || isPaused(cachedMc)) {
            fsrActive = false;
            frameGenerationActive = false;
            return;
        }

        if (cachedMc.level == null) {
            fsrActive = false;
            frameGenerationActive = false;
            return;
        }

        if (cachedManager == null || !cachedManager.isInitialized()) {
            fsrActive = false;
            frameGenerationActive = false;
            return;
        }

        boolean fsr3Enabled = cachedManager.isFSR3Enabled();

        if (!fsr3Enabled) {
            fsrActive = false;
            frameGenerationActive = false;
            return;
        }

        fsrActive = true;
        frameGenerationActive = FSR3Config.isFrameGenerationEnabled();

        renderScale = (float) FSR3Config.getRenderScale();
        sharpness = (float) FSR3Config.getSharpness();

        if (renderScale >= 0.95f) {
            renderScale = FSR3Constants.SCALE_QUALITY;
        }

        int displayWidth = getWindowWidth(cachedMc);
        int displayHeight = getWindowHeight(cachedMc);

        if (displayWidth <= 0 || displayHeight <= 0) {
            LOGGER.warn("[FSR] Invalid window dimensions: {}x{}, skipping FSR", displayWidth, displayHeight);
            fsrActive = false;
            frameGenerationActive = false;
            return;
        }

        if (displayWidth < 128 || displayHeight < 128) {
            LOGGER.warn("[FSR] Window dimensions too small: {}x{} (min: 128x128), skipping FSR", displayWidth, displayHeight);
            fsrActive = false;
            frameGenerationActive = false;
            return;
        }

        int lowResWidth = Math.max(1, (int)(displayWidth * renderScale));
        int lowResHeight = Math.max(1, (int)(displayHeight * renderScale));

        if (FSR3Config.isDebugEnabled()) {
            logFrameCounter++;
            if (logFrameCounter >= LOG_INTERVAL_FRAMES) {
                logFrameCounter = 0;
                LOGGER.info("FSR Renderer: Begin frame - Display: {}x{}, Low Res: {}x{}, Scale: {}",
                    displayWidth, displayHeight, lowResWidth, lowResHeight, renderScale);
            }
        }

        initialize(displayWidth, displayHeight, renderScale);

        updateJitter();

        originalRenderTarget = getMainRenderTarget(cachedMc);

        savedFBO = GL30.glGetInteger(GL30.GL_FRAMEBUFFER_BINDING);
        GL30.glGetIntegerv(GL30.GL_VIEWPORT, savedViewport);
        savedDepthTest = GL11.glIsEnabled(GL11.GL_DEPTH_TEST);
        savedBlend = GL11.glIsEnabled(GL11.GL_BLEND);
        savedCullFace = GL11.glIsEnabled(GL11.GL_CULL_FACE);

        if (FSR3Config.isDebugEnabled()) {
            LOGGER.info("FSR Renderer: Saved OpenGL state - FBO: {}, Viewport: {}x{}, DepthTest: {}, Blend: {}, CullFace: {}",
                savedFBO, savedViewport[2], savedViewport[3], savedDepthTest, savedBlend, savedCullFace);
        }

        lowResBuffer.bindWrite(true);

        GL11.glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        GL11.glClear(GL11.GL_COLOR_BUFFER_BIT | GL11.GL_DEPTH_BUFFER_BIT);

        if (FSR3Config.isDebugEnabled()) {
            int afterFBO = GL30.glGetInteger(GL30.GL_FRAMEBUFFER_BINDING);
            LOGGER.info("FSR Renderer: After bindWrite - Current FBO: {}, Viewport: {}x{}",
                afterFBO, lowResBuffer.getWidth(), lowResBuffer.getHeight());
        }
    }

    public void endFrame() {
        if (!fsrActive || !initialized) {
            return;
        }

        lowResBuffer.unbindWrite();

        if (originalRenderTarget != null) {
            originalRenderTarget.bindWrite(false);
        }

        captureDepthBuffer();

        generateMotionVectors();

        performFSR2Upscale();

        // Move upscaled result from tempBuffer into outputBuffer for downstream stages
        FSRFrameBuffer swapBuf = outputBuffer;
        outputBuffer = tempBuffer;
        tempBuffer = swapBuf;

        performTemporalAccumulation();

        if (frameGenerationActive && frameCount > 2) {
            performFrameInterpolation();
        }

        if (com.framegeneration.config.FSR3Config.isCASEnabled()) {
            applyRCASSharpening();
        }

        blitToScreen();

        if (originalRenderTarget != null) {
            originalRenderTarget.bindWrite(false);
        }

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, savedFBO);
        GL30.glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);

        if (savedDepthTest) {
            GL11.glEnable(GL11.GL_DEPTH_TEST);
        } else {
            GL11.glDisable(GL11.GL_DEPTH_TEST);
        }

        if (savedBlend) {
            GL11.glEnable(GL11.GL_BLEND);
        } else {
            GL11.glDisable(GL11.GL_BLEND);
        }

        if (savedCullFace) {
            GL11.glEnable(GL11.GL_CULL_FACE);
        } else {
            GL11.glDisable(GL11.GL_CULL_FACE);
        }

        GL11.glDepthMask(true);
        GL11.glColorMask(true, true, true, true);

        GL13.glActiveTexture(GL13.GL_TEXTURE0);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

        if (FSR3Config.isDebugEnabled()) {
            int currentFBO = GL30.glGetInteger(GL30.GL_FRAMEBUFFER_BINDING);
            int[] currentViewport = new int[4];
            GL30.glGetIntegerv(GL30.GL_VIEWPORT, currentViewport);
            LOGGER.info("FSR Renderer: Restored OpenGL state - FBO: {}, Viewport: {}x{}",
                currentFBO, currentViewport[2], currentViewport[3]);
        }

        frameCount++;
    }

    private void captureDepthBuffer() {
        if (!initialized || cachedMc == null) return;

        com.mojang.blaze3d.pipeline.RenderTarget mainTarget = getMainRenderTarget(cachedMc);
        if (mainTarget == null) {
            LOGGER.warn("FSRRenderer: Main render target is null, skipping depth capture");
            return;
        }

        int mainFrameBufferId = getFrameBufferId(mainTarget);
        if (mainFrameBufferId == 0) {
            LOGGER.warn("FSRRenderer: Failed to get main framebuffer ID, skipping depth capture");
            return;
        }

        int depthBufferId = depthBuffer.getFrameBufferId();
        if (depthBufferId == 0) {
            LOGGER.warn("FSRRenderer: Depth buffer framebuffer ID is 0, skipping depth capture");
            return;
        }

        try {
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, mainFrameBufferId);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, depthBufferId);
            GL30.glBlitFramebuffer(0, 0, lastWidth, lastHeight,
                0, 0, lastWidth, lastHeight,
                GL30.GL_DEPTH_BUFFER_BIT, GL30.GL_NEAREST);
        } finally {
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);
        }
    }

    private int getFrameBufferId(com.mojang.blaze3d.pipeline.RenderTarget target) {
        if (target == null) {
            LOGGER.warn("[FSRRenderer] Cannot get framebuffer ID: target is null");
            return 0;
        }

        try {
            return ((RenderTargetAccessor) target).getFrameBufferId();
        } catch (Exception e) {
            LOGGER.debug("[FSRRenderer] Failed to get framebuffer ID via accessor: {}", e.getMessage());
        }

        LOGGER.error("[FSRRenderer] All methods to get framebuffer ID failed. Depth capture will not work.");
        return 0;
    }

    private com.mojang.blaze3d.pipeline.RenderTarget getMainRenderTarget(Minecraft mc) {
        if (mc == null) {
            LOGGER.warn("[FSRRenderer] Cannot get main render target: Minecraft instance is null");
            return null;
        }

        try {
            return mc.getMainRenderTarget();
        } catch (Exception e) {
            LOGGER.debug("[FSRRenderer] Failed to get main render target: {} - {}",
                e.getClass().getName(), e.getMessage());
        }

        LOGGER.error("[FSRRenderer] All methods to get main render target failed.");
        return null;
    }

    private void generateMotionVectors() {
        if (!initialized || cachedMc == null) return;

        // Skip CPU path when GPU motion vectors are available
        var motionMgr = com.framegeneration.fsr3.FSR3MotionVectorManager.getInstance();
        if (motionMgr.isInitialized() && motionMgr.getMotionVectorTexture() > 0) return;

        try {
            float[] viewMatrix = getCurrentViewMatrix(cachedMc);
            float[] projectionMatrix = getCurrentProjectionMatrix(cachedMc);

            if (viewMatrix != null && projectionMatrix != null) {
                motionVectorGenerator.updateMatrices(viewMatrix, projectionMatrix);

                int depthTextureId = depthBuffer.getDepthTextureId();
                if (depthTextureId != 0) {
                    float[] motionVectors = motionVectorGenerator.generateMotionVectors(depthTextureId);

                    if (FSR3Config.isDebugEnabled() && frameCount % 60 == 0) {
                        LOGGER.debug("Generated motion vectors for frame {}, depth texture: {}",
                            frameCount, depthTextureId);
                    }
                }
            }
        } catch (Exception e) {
            LOGGER.error("Failed to generate motion vectors: {}", e.getMessage());
        }
    }

    private float[] getCurrentViewMatrix(Minecraft mc) {
        try {
            com.mojang.blaze3d.systems.RenderSystem.getModelViewMatrix().get(tempMatrix);
            return tempMatrix;
        } catch (Exception e) {
            LOGGER.debug("Failed to get view matrix: {}", e.getMessage());
            return getIdentityMatrix();
        }
    }

    private float[] getCurrentProjectionMatrix(Minecraft mc) {
        try {
            com.mojang.blaze3d.systems.RenderSystem.getProjectionMatrix().get(tempMatrix);
            return tempMatrix;
        } catch (Exception e) {
            LOGGER.debug("Failed to get projection matrix: {}", e.getMessage());
            return getIdentityMatrix();
        }
    }

    private final float[] tempMatrix = new float[16];

    private static final float[] IDENTITY_MATRIX = new float[] {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f, 1.0f, 0.0f, 0.0f,
        0.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f
    };

    private static final java.lang.ThreadLocal<float[]> identityBuffer =
        java.lang.ThreadLocal.withInitial(() -> {
            float[] buf = new float[16];
            System.arraycopy(IDENTITY_MATRIX, 0, buf, 0, 16);
            return buf;
        });

    private float[] getIdentityMatrix() {
        float[] buf = identityBuffer.get();
        System.arraycopy(IDENTITY_MATRIX, 0, buf, 0, 16);
        return buf;
    }

    private void performFSR2Upscale() {
        if (!initialized) {
            LOGGER.warn("performFSR2Upscale: Renderer not initialized");
            return;
        }

        int displayWidth = lastWidth;
        int displayHeight = lastHeight;
        int lowResWidth = lowResBuffer.getWidth();
        int lowResHeight = lowResBuffer.getHeight();

        if (!tempBuffer.isInitialized()) {
            LOGGER.warn("performFSR2Upscale: tempBuffer not initialized");
            return;
        }

        tempBuffer.bindWrite(true);

        shaderManager.useShader("fsr2_upscale");

        shaderManager.setUniform("u_InputColor", 0);
        shaderManager.setUniform("u_InputDepth", 1);
        shaderManager.setUniform("u_MotionVectors", 2);
        shaderManager.setUniform("u_HistoryColor", 3);
        shaderManager.setUniform("u_HistoryDepth", 4);
        shaderManager.setUniform("u_Exposure", 1.0f);
        shaderManager.setUniform("u_InputSize", (float)lowResWidth, (float)lowResHeight);
        shaderManager.setUniform("u_OutputSize", (float)displayWidth, (float)displayHeight);
        shaderManager.setUniform("u_JitterX", jitterX);
        shaderManager.setUniform("u_JitterY", jitterY);
        shaderManager.setUniform("u_FrameIndex", frameCount);

        GL13.glActiveTexture(GL13.GL_TEXTURE0);
        if (temporalHistoryBuffer.isInitialized() && temporalHistoryBuffer.getColorTextureId() > 0) {
            temporalHistoryBuffer.bindTexture(0);
        } else {
            lowResBuffer.bindTexture(0);
        }

        GL13.glActiveTexture(GL13.GL_TEXTURE1);
        depthBuffer.bindTexture(1);

        GL13.glActiveTexture(GL13.GL_TEXTURE2);
        int mvTexture = com.framegeneration.fsr3.FSR3MotionVectorManager.getInstance().getMotionVectorTexture();
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, mvTexture > 0 ? mvTexture : createDefaultTexture());

        GL13.glActiveTexture(GL13.GL_TEXTURE3);
        historyBuffer.bindTexture(3);

        GL13.glActiveTexture(GL13.GL_TEXTURE4);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, defaultTexture);

        renderQuad();

        GL13.glActiveTexture(GL13.GL_TEXTURE0);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
        GL13.glActiveTexture(GL13.GL_TEXTURE1);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
        GL13.glActiveTexture(GL13.GL_TEXTURE2);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
        GL13.glActiveTexture(GL13.GL_TEXTURE3);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
        GL13.glActiveTexture(GL13.GL_TEXTURE4);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
        GL13.glActiveTexture(GL13.GL_TEXTURE0);

        tempBuffer.unbindWrite();

        shaderManager.stopShader();
    }

    private int defaultTexture = 0;

    private int createDefaultTexture() {
        if (defaultTexture == 0) {
            defaultTexture = GL30.glGenTextures();
            GL30.glBindTexture(GL30.GL_TEXTURE_2D, defaultTexture);
            GL30.glTexImage2D(GL30.GL_TEXTURE_2D, 0, GL30.GL_RGBA8, 1, 1, 0, GL30.GL_RGBA, GL30.GL_UNSIGNED_BYTE, (java.nio.ByteBuffer)null);
            GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_MIN_FILTER, GL30.GL_NEAREST);
            GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_MAG_FILTER, GL30.GL_NEAREST);
            GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_WRAP_S, GL30.GL_CLAMP_TO_EDGE);
            GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_WRAP_T, GL30.GL_CLAMP_TO_EDGE);
            GL30.glBindTexture(GL30.GL_TEXTURE_2D, 0);
        }
        return defaultTexture;
    }

    private void performTemporalAccumulation() {
        if (!initialized) return;
        if (!shaderManager.hasShader("fsr_temporal")) return;
        if (!lowResAccumBuffer.isInitialized() || !lowResBuffer.isInitialized()) return;

        try {
            lowResAccumBuffer.bindWrite(true);

            shaderManager.useShader("fsr_temporal");
            shaderManager.setUniform("u_CurrentColor", 0);
            shaderManager.setUniform("u_CurrentDepth", 1);
            shaderManager.setUniform("u_HistoryColor", 2);
            shaderManager.setUniform("u_HistoryDepth", 3);
            shaderManager.setUniform("u_MotionVectors", 4);
            shaderManager.setUniform("u_TemporalAlpha", 0.1f);
            shaderManager.setUniform("u_Resolution",
                (float) lowResBuffer.getWidth(), (float) lowResBuffer.getHeight());

            GL13.glActiveTexture(GL13.GL_TEXTURE0);
            lowResBuffer.bindTexture(0);

            GL13.glActiveTexture(GL13.GL_TEXTURE1);
            depthBuffer.bindTexture(1);

            GL13.glActiveTexture(GL13.GL_TEXTURE2);
            int historyTex = temporalHistoryBuffer.getColorTextureId();
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, historyTex > 0 ? historyTex : createDefaultTexture());

            GL13.glActiveTexture(GL13.GL_TEXTURE3);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, createDefaultTexture());

            GL13.glActiveTexture(GL13.GL_TEXTURE4);
            int mvTex = com.framegeneration.fsr3.FSR3MotionVectorManager.getInstance().getMotionVectorTexture();
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, mvTex > 0 ? mvTex : createDefaultTexture());

            renderQuad();

            GL13.glActiveTexture(GL13.GL_TEXTURE4);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
            GL13.glActiveTexture(GL13.GL_TEXTURE3);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
            GL13.glActiveTexture(GL13.GL_TEXTURE2);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
            GL13.glActiveTexture(GL13.GL_TEXTURE1);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
            GL13.glActiveTexture(GL13.GL_TEXTURE0);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

            lowResAccumBuffer.unbindWrite();
            shaderManager.stopShader();

            // Ping-pong: current result becomes next frame's history
            FSRFrameBuffer swap = temporalHistoryBuffer;
            temporalHistoryBuffer = lowResAccumBuffer;
            lowResAccumBuffer = swap;

        } catch (Exception e) {
            LOGGER.error("Temporal accumulation failed: {}", e.getMessage());
        }
    }

    private int getJitterPhaseCount() {
        int renderWidth = lowResBuffer.getWidth();
        int displayWidth = lastWidth;
        if (displayWidth <= 0 || renderWidth <= 0) {
            return 1;
        }
        return Math.max(1, (int)Math.ceil((float)displayWidth / (float)renderWidth));
    }

    private void performFrameInterpolation() {
        if (!initialized) return;

        if (outputBuffer == null || historyBuffer == null || interpolatedFrameBuffer == null) {
            LOGGER.warn("Frame interpolation skipped: buffers not initialized");
            return;
        }

        if (opticalFlow != null && opticalFlow.isInitialized()) {
            int currentTex = outputBuffer.getColorTextureId();
            int previousTex = historyBuffer.getColorTextureId();
            int motionTex = com.framegeneration.fsr3.FSR3MotionVectorManager.getInstance().getMotionVectorTexture();
            opticalFlow.computeOpticalFlowGPU(currentTex, previousTex, motionTex);
        }

        interpolatedFrameBuffer.bindWrite(true);

        shaderManager.useShader("fsr_frame_interpolation");
        shaderManager.setUniform("u_CurrentFrame", 0);
        shaderManager.setUniform("u_PreviousFrame", 1);
        shaderManager.setUniform("u_OpticalFlow", 2);

        float interpolationFactor = 0.5f;
        float motionSensitivity = FSR3Config.getMotionSensitivity();
        shaderManager.setUniform("u_InterpolationFactor", interpolationFactor);
        shaderManager.setUniform("u_MotionSensitivity", motionSensitivity);
        shaderManager.setUniform("u_Resolution", (float)lastWidth, (float)lastHeight);

        float jitterOffsetX = FSR3CameraJitter.getJitterX();
        float jitterOffsetY = FSR3CameraJitter.getJitterY();
        shaderManager.setUniform("u_JitterOffset", jitterOffsetX, jitterOffsetY);

        outputBuffer.bindTexture(0);
        historyBuffer.bindTexture(1);

        if (opticalFlow != null) {
            int opticalFlowTexture = opticalFlow.getOpticalFlowTexture();
            if (opticalFlowTexture > 0) {
                GL13.glActiveTexture(GL13.GL_TEXTURE2);
                GL11.glBindTexture(GL11.GL_TEXTURE_2D, opticalFlowTexture);
            }
        }

        renderQuad();

        if (opticalFlow != null) {
            GL13.glActiveTexture(GL13.GL_TEXTURE2);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);
        }

        interpolatedFrameBuffer.unbindWrite();

        shaderManager.stopShader();

        FSRFrameBuffer temp = outputBuffer;
        outputBuffer = interpolatedFrameBuffer;
        interpolatedFrameBuffer = temp;

        if (frameCount % 60 == 0) {
            LOGGER.debug("Frame interpolation completed: frame {}, factor={}", frameCount, interpolationFactor);
        }
    }

    private void applyRCASSharpening() {
        if (!initialized) {
            LOGGER.warn("applyRCASSharpening: Renderer not initialized");
            return;
        }

        if (!tempBuffer.isInitialized() || !outputBuffer.isInitialized()) {
            LOGGER.warn("applyRCASSharpening: Buffers not initialized");
            return;
        }

        tempBuffer.bindWrite(true);

        shaderManager.useShader("fsr_rcas");
        shaderManager.setUniform("u_InputTexture", 0);
        shaderManager.setUniform("u_InputSize", (float)lastWidth, (float)lastHeight);
        shaderManager.setUniform("u_OutputSize", (float)lastWidth, (float)lastHeight);
        shaderManager.setUniform("u_Sharpness", sharpness);

        GL13.glActiveTexture(GL13.GL_TEXTURE0);
        outputBuffer.bindTexture(0);

        renderQuad();

        GL13.glActiveTexture(GL13.GL_TEXTURE0);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

        tempBuffer.unbindWrite();

        FSRFrameBuffer temp = outputBuffer;
        outputBuffer = tempBuffer;
        tempBuffer = temp;

        shaderManager.stopShader();
    }

    private void blitToScreen() {
        if (!initialized || cachedMc == null) return;

        com.mojang.blaze3d.pipeline.RenderTarget mainTarget = getMainRenderTarget(cachedMc);
        if (mainTarget == null) {
            LOGGER.warn("blitToScreen: Main render target is null");
            return;
        }

        if (outputBuffer == null || !outputBuffer.isInitialized()) {
            LOGGER.warn("blitToScreen: Output buffer not initialized");
            return;
        }

        try {
            int[] viewport = new int[4];
            GL30.glGetIntegerv(GL30.GL_VIEWPORT, viewport);

            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, outputBuffer.getFrameBufferId());

            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, getFrameBufferId(mainTarget));

            GL30.glViewport(0, 0, getRenderTargetWidth(mainTarget), getRenderTargetHeight(mainTarget));

            GL30.glBlitFramebuffer(
                0, 0, lastWidth, lastHeight,
                0, 0, getRenderTargetWidth(mainTarget), getRenderTargetHeight(mainTarget),
                GL30.GL_COLOR_BUFFER_BIT,
                GL30.GL_LINEAR
            );

            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);

            GL30.glViewport(viewport[0], viewport[1], viewport[2], viewport[3]);

            if (FSR3Config.isDebugEnabled()) {
                logFrameCounter++;
                if (logFrameCounter >= LOG_INTERVAL_FRAMES) {
                    logFrameCounter = 0;
                    LOGGER.info("FSR Renderer: Blit to screen - Output: {}x{}, Main: {}x{}",
                        lastWidth, lastHeight, getRenderTargetWidth(mainTarget), getRenderTargetHeight(mainTarget));
                }
            }
        } catch (Exception e) {
            LOGGER.error("blitToScreen failed: {}", e.getMessage(), e);
        }

        updateHistoryBuffer();
    }

    private void updateHistoryBuffer() {
        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, outputBuffer.getFrameBufferId());
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, historyBuffer.getFrameBufferId());
        GL30.glBlitFramebuffer(0, 0, lastWidth, lastHeight,
            0, 0, lastWidth, lastHeight,
            GL30.GL_COLOR_BUFFER_BIT, GL30.GL_NEAREST);
        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);
    }

    private void renderQuad() {
        if (quadVAO == 0) {
            LOGGER.warn("renderQuad: quadVAO not initialized, creating it now");
            createQuadVAO();
        }

        GL30.glBindVertexArray(quadVAO);
        GL30.glDrawElements(GL30.GL_TRIANGLES, 6, GL30.GL_UNSIGNED_INT, 0);
        GL30.glBindVertexArray(0);
    }

    private float getFSRRenderScale(FSR3Config.FSR3Quality quality) {
        return quality.getRenderScale();
    }

    public boolean isFSRActive() {
        return fsrActive;
    }

    public boolean isFrameGenerationActive() {
        return frameGenerationActive;
    }

    public int getRenderWidth() {
        if (fsrActive && initialized) {
            return lowResBuffer.getWidth();
        }
        if (cachedMc == null) cachedMc = Minecraft.getInstance();
        if (cachedMc == null) return DEFAULT_WINDOW_WIDTH;
        return getWindowWidth(cachedMc);
    }

    public int getRenderHeight() {
        if (fsrActive && initialized) {
            return lowResBuffer.getHeight();
        }
        if (cachedMc == null) cachedMc = Minecraft.getInstance();
        if (cachedMc == null) return DEFAULT_WINDOW_HEIGHT;
        return getWindowHeight(cachedMc);
    }

    public float getRenderScale() {
        return renderScale;
    }

    public int getQuadVAO() {
        return quadVAO;
    }

    public void cleanup() {
        synchronized (LOCK) {
            if (lowResBuffer != null) lowResBuffer.cleanup();
            if (depthBuffer != null) depthBuffer.cleanup();
            if (tempBuffer != null) tempBuffer.cleanup();
            if (historyBuffer != null) historyBuffer.cleanup();
            if (outputBuffer != null) outputBuffer.cleanup();
            if (interpolatedFrameBuffer != null) interpolatedFrameBuffer.cleanup();
            if (lowResAccumBuffer != null) lowResAccumBuffer.cleanup();
            if (temporalHistoryBuffer != null) temporalHistoryBuffer.cleanup();

            if (motionVectorGenerator != null) motionVectorGenerator.reset();
            if (temporalAccumulator != null) temporalAccumulator.reset();
            if (opticalFlow != null) opticalFlow.reset();
            if (shaderManager != null) shaderManager.cleanup();

            if (quadVAO != 0) {
                GL30.glDeleteVertexArrays(quadVAO);
                quadVAO = 0;
            }
            if (quadVBO != 0) {
                GL30.glDeleteBuffers(quadVBO);
                quadVBO = 0;
            }
            if (quadEBO != 0) {
                GL30.glDeleteBuffers(quadEBO);
                quadEBO = 0;
            }
            if (defaultTexture != 0) {
                GL30.glDeleteTextures(defaultTexture);
                defaultTexture = 0;
            }

            initialized = false;
            frameCount = 0;
            fsrActive = false;
            frameGenerationActive = false;
            cachedManager = null;
            cachedMc = null;
            originalRenderTarget = null;
        }
    }

    public static void cleanupStatic() {
        if (instance != null) {
            instance.cleanup();
            synchronized (LOCK) {
                instance = null;
            }
        }
    }

    private boolean isPaused(Minecraft mc) {
        if (mc == null) {
            return false;
        }
        try {
            return mc.isPaused();
        } catch (Exception e) {
            LOGGER.debug("[FSRRenderer] Failed to check isPaused: {}", e.getMessage());
        }
        return false;
    }

    private int getWindowWidth(Minecraft mc) {
        if (mc == null) return DEFAULT_WINDOW_WIDTH;
        try {
            return mc.getWindow().getWidth();
        } catch (Exception e) {
            LOGGER.debug("[FSRRenderer] Failed to get window width: {}", e.getMessage());
            return DEFAULT_WINDOW_WIDTH;
        }
    }

    private int getWindowHeight(Minecraft mc) {
        if (mc == null) return DEFAULT_WINDOW_HEIGHT;
        try {
            return mc.getWindow().getHeight();
        } catch (Exception e) {
            LOGGER.debug("[FSRRenderer] Failed to get window height: {}", e.getMessage());
            return DEFAULT_WINDOW_HEIGHT;
        }
    }

    private Window getWindow(Minecraft mc) {
        if (mc == null) {
            LOGGER.debug("[FSRRenderer] Cannot get window: Minecraft instance is null");
            return null;
        }

        try {
            return mc.getWindow();
        } catch (Exception e) {
            LOGGER.debug("[FSRRenderer] Failed to get window: {}", e.getMessage());
        }

        LOGGER.error("[FSRRenderer] All methods to get window failed.");
        return null;
    }

    public int getMotionVectorTextureId() {
        if (motionVectorGenerator != null && motionVectorGenerator.isInitialized()) {
            try {
                com.framegeneration.fsr3.FSR3MotionVectorManager motionManager =
                    com.framegeneration.fsr3.FSR3MotionVectorManager.getInstance();
                if (motionManager != null && motionManager.isInitialized()) {
                    int textureId = motionManager.getMotionVectorTextureId();
                    if (textureId > 0) {
                        return textureId;
                    }
                }
            } catch (Exception e) {
                LOGGER.debug("Failed to get motion vector texture from FSR3MotionVectorManager: {}", e.getMessage());
            }
        }
        return 0;
    }
}
