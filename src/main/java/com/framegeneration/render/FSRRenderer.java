package com.framegeneration.render;

import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL13;
import org.lwjgl.opengl.GL30;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Manager;
import net.minecraft.client.Minecraft;

/**
 * @brief FSRRenderer component for framegeneration
 * @details Provides functionality for the FSRRenderer module.
 */
public class FSRRenderer {

    static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/FSRRenderer");
    private static volatile FSRRenderer instance;
    private static final Object LOCK = new Object();

    private static final int DEFAULT_WINDOW_WIDTH = FSR3Constants.DEFAULT_DISPLAY_WIDTH;
    private static final int DEFAULT_WINDOW_HEIGHT = FSR3Constants.DEFAULT_DISPLAY_HEIGHT;

    private static final int HALTON_BASE_X = 2;
    private static final int HALTON_BASE_Y = 3;

    FSRFrameBuffer lowResBuffer;
    FSRFrameBuffer depthBuffer;
    FSRFrameBuffer tempBuffer;
    FSRFrameBuffer historyBuffer;
    FSRFrameBuffer outputBuffer;
    FSRFrameBuffer interpolatedFrameBuffer;
    FSRFrameBuffer lowResAccumBuffer;
    FSRFrameBuffer temporalHistoryBuffer;

    FSRShaderManager shaderManager;
    FSRMotionVectorGenerator motionVectorGenerator;
    private FSRTemporalAccumulator temporalAccumulator;
    FSROpticalFlow opticalFlow;

    final FSRRendererEnvironment environment = new FSRRendererEnvironment();
    final FSRRenderGeometry geometry = new FSRRenderGeometry();
    private final FSRRenderPipeline pipeline;

    volatile boolean initialized = false;
    int lastWidth = 0;
    int lastHeight = 0;
    private float lastRenderScale = 1.0f;

    int frameCount = 0;
    private boolean fsrActive = false;
    private boolean frameGenerationActive = false;

    int logFrameCounter = 0;
    static final int LOG_INTERVAL_FRAMES = 120;

    private float renderScale = (float) FSR3Config.getRenderScale();
    float sharpness = (float) FSR3Config.getSharpness();
    float jitterX = 0.0f;
    float jitterY = 0.0f;

    private FSR3Manager cachedManager = null;
    Minecraft cachedMc = null;

    private int haltonFrameIndex = 0;

    private com.mojang.blaze3d.pipeline.RenderTarget originalRenderTarget = null;

    private int savedFBO = 0;
    private int[] savedViewport = new int[4];
    private boolean savedDepthTest = false;
    private boolean savedBlend = false;
    private boolean savedCullFace = false;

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
        pipeline = new FSRRenderPipeline(this);
    }

    public boolean initialize(int displayWidth, int displayHeight, float scale) {
        if (cachedManager == null) {
            cachedManager = FSR3Manager.getInstance();
            cachedMc = Minecraft.getInstance();
        }

        if (displayWidth <= 0 || displayHeight <= 0) {
            LOGGER.error("[FSR] Cannot initialize with invalid display dimensions: {}x{}", displayWidth, displayHeight);
            return false;
        }

        if (scale <= 0 || scale > 1.0f) {
            LOGGER.error("[FSR] Cannot initialize with invalid scale: {}", scale);
            scale = FSR3Constants.SCALE_QUALITY;
        }

        if (initialized && lastWidth == displayWidth && lastHeight == displayHeight && lastRenderScale == scale) {
            return true;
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

        if (geometry.getQuadVAO() == 0) {
            geometry.createQuadVAO();
        }

        shaderManager.initialize();

        lastWidth = displayWidth;
        lastHeight = displayHeight;
        lastRenderScale = scale;
        initialized = true;

        LOGGER.info("FSR 3.0 Renderer: Initialized at {}x{} -> {}x{}",
            lowResWidth, lowResHeight, displayWidth, displayHeight);
        return true;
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

    public void beginFrame() {
        if (cachedManager == null) {
            cachedManager = FSR3Manager.getInstance();
            cachedMc = Minecraft.getInstance();
        }

        if (cachedMc == null || environment.isPaused(cachedMc)) {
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

        int displayWidth = environment.getWindowWidth(cachedMc);
        int displayHeight = environment.getWindowHeight(cachedMc);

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

        originalRenderTarget = environment.getMainRenderTarget(cachedMc);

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

        pipeline.captureDepthBuffer();

        generateMotionVectors();

        pipeline.performFSR2Upscale();

        // Move upscaled result from tempBuffer into outputBuffer for downstream stages
        FSRFrameBuffer swapBuf = outputBuffer;
        outputBuffer = tempBuffer;
        tempBuffer = swapBuf;

        performTemporalAccumulation();

        if (frameGenerationActive && frameCount > 2) {
            performFrameInterpolation();
        }

        if (com.framegeneration.config.FSR3Config.isCASEnabled()) {
            pipeline.applyRCASSharpening();
        }

        pipeline.blitToScreen();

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

    private void generateMotionVectors() {
        pipeline.generateMotionVectors();
    }

    private void performTemporalAccumulation() {
        pipeline.performTemporalAccumulation();
    }

    private void performFrameInterpolation() {
        pipeline.performFrameInterpolation();
    }

    private int getJitterPhaseCount() {
        int renderWidth = lowResBuffer.getWidth();
        int displayWidth = lastWidth;
        if (displayWidth <= 0 || renderWidth <= 0) {
            return 1;
        }
        return Math.max(1, (int)Math.ceil((float)displayWidth / (float)renderWidth));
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
        return environment.getWindowWidth(cachedMc);
    }

    public int getRenderHeight() {
        if (fsrActive && initialized) {
            return lowResBuffer.getHeight();
        }
        if (cachedMc == null) cachedMc = Minecraft.getInstance();
        if (cachedMc == null) return DEFAULT_WINDOW_HEIGHT;
        return environment.getWindowHeight(cachedMc);
    }

    public float getRenderScale() {
        return renderScale;
    }

    public int getQuadVAO() {
        return geometry.getQuadVAO();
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

            geometry.cleanup();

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
