package com.framegeneration.fsr3;

import java.nio.ByteBuffer;
import java.nio.IntBuffer;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL12;
import org.lwjgl.opengl.GL15;
import org.lwjgl.opengl.GL21;
import org.lwjgl.opengl.GL30;
import org.lwjgl.system.MemoryStack;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import com.framegeneration.config.FSR3Constants;

/**
 * @brief OptimizedFallbackRenderer component for framegeneration
 * @details Provides functionality for the OptimizedFallbackRenderer module.
 */
public class OptimizedFallbackRenderer {
    private static final Logger LOGGER = LoggerFactory.getLogger("OptimizedFallbackRenderer");

    private static volatile OptimizedFallbackRenderer instance;
    private static final Object LOCK = new Object();

    public static OptimizedFallbackRenderer getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new OptimizedFallbackRenderer();
                }
            }
        }
        return instance;
    }

    private volatile boolean initialized = false;

    private int renderWidth = FSR3Constants.DEFAULT_RENDER_WIDTH;
    private int renderHeight = FSR3Constants.DEFAULT_RENDER_HEIGHT;
    private int displayWidth = FSR3Constants.DEFAULT_DISPLAY_WIDTH;
    private int displayHeight = FSR3Constants.DEFAULT_DISPLAY_HEIGHT;

    private int[] inputFbo = new int[2];
    private int[] inputTexture = new int[2];
    private int[] outputFbo = new int[2];
    private int[] outputTexture = new int[2];

    private int[] pboRead = new int[2];
    private int[] pboWrite = new int[2];
    private int pboSize = 0;

    private int currentBufferIndex = 0;
    private int frameCount = 0;

    private boolean pboSupported = false;
    private boolean usePBO = true;
    private boolean useFSR1 = true;

    private float sharpness = 0.2f;

    private long lastFrameTime = 0;
    private double avgFrameTime = 0.0;
    private int slowFrameCount = 0;
    private int performanceLevel = 0;

    private int originalRenderWidth = 0;
    private int originalRenderHeight = 0;

    private static final int PERFORMANCE_LEVEL_NORMAL = 0;
    private static final int PERFORMANCE_LEVEL_REDUCED = 1;
    private static final int PERFORMANCE_LEVEL_MINIMAL = 2;

    private static final int SLOW_FRAME_THRESHOLD_MS = 33;
    private static final int SLOW_FRAME_COUNT_THRESHOLD = 5;

    private FSR1OfficialAPI fsr1API;
    private boolean fsr1Initialized = false;

    private int[] savedViewport = new int[4];
    private int savedFbo = 0;
    private boolean glStateSaved = false;

    private OptimizedFallbackRenderer() {}

    public boolean initialize(int renderW, int renderH, int displayW, int displayH) {
        if (initialized) {
            return resize(renderW, renderH, displayW, displayH);
        }

        this.renderWidth = renderW;
        this.renderHeight = renderH;
        this.displayWidth = displayW;
        this.displayHeight = displayH;

        LOGGER.info("...");
        LOGGER.info("  : {}x{}", renderW, renderH);
        LOGGER.info("  : {}x{}", displayW, displayH);

        checkPBOSupport();

        createDoubleBufferResources();

        if (usePBO && pboSupported) {
            createPBOs();
            LOGGER.info("  PBO Status: [OK]");
        } else {
            LOGGER.info("  PBO Status: [FAIL], not supported");
        }

        if (useFSR1) {
            initFSR1();
        }

        initialized = true;
        LOGGER.info("[OK] Initialized");

        return true;
    }

    private void checkPBOSupport() {
        String version = GL11.glGetString(GL11.GL_VERSION);
        if (version != null) {
            int major = 0;
            try {
                major = Integer.parseInt(version.split("\\.")[0]);
            } catch (NumberFormatException e) {
                major = 0;
            }
            pboSupported = major >= 2;
        }

        if (!pboSupported) {
            String extensions = GL11.glGetString(GL11.GL_EXTENSIONS);
            if (extensions != null && extensions.contains("GL_ARB_pixel_buffer_object")) {
                pboSupported = true;
            }
        }
    }

    private void createDoubleBufferResources() {
        for (int i = 0; i < 2; i++) {
            inputTexture[i] = GL11.glGenTextures();
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, inputTexture[i]);
            GL11.glTexImage2D(GL11.GL_TEXTURE_2D, 0, GL11.GL_RGBA8,
                renderWidth, renderHeight, 0, GL11.GL_RGBA, GL11.GL_UNSIGNED_BYTE, (ByteBuffer) null);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_LINEAR);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_LINEAR);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_S, GL12.GL_CLAMP_TO_EDGE);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_T, GL12.GL_CLAMP_TO_EDGE);

            inputFbo[i] = GL30.glGenFramebuffers();
            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, inputFbo[i]);
            GL30.glFramebufferTexture2D(GL30.GL_FRAMEBUFFER, GL30.GL_COLOR_ATTACHMENT0,
                GL11.GL_TEXTURE_2D, inputTexture[i], 0);

            outputTexture[i] = GL11.glGenTextures();
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, outputTexture[i]);
            GL11.glTexImage2D(GL11.GL_TEXTURE_2D, 0, GL11.GL_RGBA8,
                displayWidth, displayHeight, 0, GL11.GL_RGBA, GL11.GL_UNSIGNED_BYTE, (ByteBuffer) null);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_LINEAR);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_LINEAR);

            outputFbo[i] = GL30.glGenFramebuffers();
            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, outputFbo[i]);
            GL30.glFramebufferTexture2D(GL30.GL_FRAMEBUFFER, GL30.GL_COLOR_ATTACHMENT0,
                GL11.GL_TEXTURE_2D, outputTexture[i], 0);
        }

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

        LOGGER.debug("Double buffer resources created successfully");
    }

    private void createPBOs() {
        pboSize = renderWidth * renderHeight * 4;

        for (int i = 0; i < 2; i++) {
            pboRead[i] = GL15.glGenBuffers();
            GL15.glBindBuffer(GL21.GL_PIXEL_PACK_BUFFER, pboRead[i]);
            GL15.glBufferData(GL21.GL_PIXEL_PACK_BUFFER, pboSize, GL15.GL_STREAM_READ);

            pboWrite[i] = GL15.glGenBuffers();
            GL15.glBindBuffer(GL21.GL_PIXEL_UNPACK_BUFFER, pboWrite[i]);
            GL15.glBufferData(GL21.GL_PIXEL_UNPACK_BUFFER, pboSize, GL15.GL_STREAM_DRAW);
        }

        GL15.glBindBuffer(GL21.GL_PIXEL_PACK_BUFFER, 0);
        GL15.glBindBuffer(GL21.GL_PIXEL_UNPACK_BUFFER, 0);

        LOGGER.debug("PBO ，: {} bytes", pboSize);
    }

    private void initFSR1() {
        try {
            fsr1API = new FSR1OfficialAPI();
            fsr1Initialized = fsr1API.initialize(renderWidth, renderHeight, displayWidth, displayHeight);

            if (fsr1Initialized) {
                fsr1API.setSharpness(sharpness);
                LOGGER.info("  FSR1 : ✅ ");
            } else {
                LOGGER.warn("  FSR1 : ❌ ，");
            }
        } catch (Exception e) {
            LOGGER.warn("FSR1 : {}", e.getMessage());
            fsr1Initialized = false;
        }
    }

    private void saveGLState() {
        savedFbo = GL11.glGetInteger(GL30.GL_FRAMEBUFFER_BINDING);

        try (MemoryStack stack = MemoryStack.stackPush()) {
            IntBuffer viewportBuffer = stack.mallocInt(4);
            GL11.glGetIntegerv(GL11.GL_VIEWPORT, viewportBuffer);
            savedViewport[0] = viewportBuffer.get(0);
            savedViewport[1] = viewportBuffer.get(1);
            savedViewport[2] = viewportBuffer.get(2);
            savedViewport[3] = viewportBuffer.get(3);
        }

        LOGGER.debug("[Fallback] GL: FBO={}, Viewport=({},{},{},{})",
            savedFbo, savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);

        if (savedViewport[2] <= 0 || savedViewport[3] <= 0) {
            LOGGER.warn("[Fallback] ⚠ ！Viewport=({},{},{},{})",
                savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);
        }

        glStateSaved = true;
    }

    private void restoreGLState() {
        if (!glStateSaved) {
            LOGGER.warn("[Fallback] GL，");
            return;
        }

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, savedFbo);
        GL11.glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);

        int[] viewportAfterSet = new int[4];
        try (MemoryStack stack = MemoryStack.stackPush()) {
            IntBuffer viewportBuffer = stack.mallocInt(4);
            GL11.glGetIntegerv(GL11.GL_VIEWPORT, viewportBuffer);
            viewportAfterSet[0] = viewportBuffer.get(0);
            viewportAfterSet[1] = viewportBuffer.get(1);
            viewportAfterSet[2] = viewportBuffer.get(2);
            viewportAfterSet[3] = viewportBuffer.get(3);
        }

        if (viewportAfterSet[0] != savedViewport[0] || viewportAfterSet[1] != savedViewport[1] ||
            viewportAfterSet[2] != savedViewport[2] || viewportAfterSet[3] != savedViewport[3]) {
            LOGGER.warn("[Fallback] ⚠ ！=({},{},{},{}) =({},{},{},{})",
                savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3],
                viewportAfterSet[0], viewportAfterSet[1], viewportAfterSet[2], viewportAfterSet[3]);
        } else {
            LOGGER.debug("[Fallback] ✅ GL: FBO={}, Viewport=({},{},{},{})",
                savedFbo, savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);
        }

        glStateSaved = false;
    }

    public int beginFrame() {
        if (!initialized) return 0;

        currentBufferIndex = frameCount % 2;

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, inputFbo[currentBufferIndex]);
        GL11.glViewport(0, 0, renderWidth, renderHeight);

        return inputFbo[currentBufferIndex];
    }

    public void endFrame() {
        if (!initialized) return;

        saveGLState();

        long frameStart = System.nanoTime();

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);

        processUpscale();

        long frameEnd = System.nanoTime();
        double frameTimeMs = (frameEnd - frameStart) / 1_000_000.0;

        updatePerformanceStats(frameTimeMs);

        frameCount++;

        restoreGLState();
    }

    private void processUpscale() {
        int readIndex = currentBufferIndex;
        int writeIndex = (currentBufferIndex + 1) % 2;

        if (fsr1Initialized && performanceLevel < PERFORMANCE_LEVEL_MINIMAL) {
            processFSR1Upscale(readIndex);
        } else {
            processBilinearUpscale(readIndex);
        }
    }

    private void processFSR1Upscale(int readIndex) {
        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, inputFbo[readIndex]);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, outputFbo[readIndex]);

        if (usePBO && pboSupported) {
            GL15.glBindBuffer(GL21.GL_PIXEL_PACK_BUFFER, pboRead[readIndex]);
            GL11.glReadPixels(0, 0, renderWidth, renderHeight, GL11.GL_RGBA, GL11.GL_UNSIGNED_BYTE, 0);

            GL15.glBindBuffer(GL21.GL_PIXEL_UNPACK_BUFFER, pboWrite[readIndex]);
            GL11.glTexImage2D(GL11.GL_TEXTURE_2D, 0, GL11.GL_RGBA8,
                displayWidth, displayHeight, 0, GL11.GL_RGBA, GL11.GL_UNSIGNED_BYTE, 0);

            GL15.glBindBuffer(GL21.GL_PIXEL_PACK_BUFFER, 0);
            GL15.glBindBuffer(GL21.GL_PIXEL_UNPACK_BUFFER, 0);
        }

        try {
            fsr1API.dispatch(inputTexture[readIndex], outputTexture[readIndex]);
        } catch (Exception e) {
            LOGGER.warn("FSR1 ，: {}", e.getMessage());
            processBilinearUpscale(readIndex);
        } finally {
            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);
        }
    }

    private void processBilinearUpscale(int readIndex) {
        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, inputFbo[readIndex]);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, outputFbo[readIndex]);

        GL30.glBlitFramebuffer(
            0, 0, renderWidth, renderHeight,
            0, 0, displayWidth, displayHeight,
            GL11.GL_COLOR_BUFFER_BIT,
            GL11.GL_LINEAR
        );

        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);
    }

    public void present() {
        if (!initialized) return;

        saveGLState();

        int presentIndex = (currentBufferIndex + 1) % 2;

        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, outputFbo[presentIndex]);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);

        GL30.glBlitFramebuffer(
            0, 0, displayWidth, displayHeight,
            0, 0, displayWidth, displayHeight,
            GL11.GL_COLOR_BUFFER_BIT,
            GL11.GL_LINEAR
        );

        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);

        restoreGLState();
    }

    public int getInputFbo() {
        if (!initialized) return 0;
        return inputFbo[currentBufferIndex];
    }

    public void processFrameDirect() {
        if (!initialized) return;

        long frameStart = System.nanoTime();

        processUpscale();

        long frameEnd = System.nanoTime();
        double frameTimeMs = (frameEnd - frameStart) / 1_000_000.0;

        updatePerformanceStats(frameTimeMs);

        frameCount++;

        present();
    }

    private void updatePerformanceStats(double frameTimeMs) {
        avgFrameTime = avgFrameTime * 0.9 + frameTimeMs * 0.1;

        if (frameTimeMs > SLOW_FRAME_THRESHOLD_MS) {
            slowFrameCount++;

            if (slowFrameCount >= SLOW_FRAME_COUNT_THRESHOLD) {
                handlePerformanceDegradation();
                slowFrameCount = 0;
            }
        } else {
            slowFrameCount = Math.max(0, slowFrameCount - 1);

            if (performanceLevel > PERFORMANCE_LEVEL_NORMAL && avgFrameTime < 20.0) {
                handlePerformanceRecovery();
            }
        }
    }

    private void handlePerformanceDegradation() {
        if (performanceLevel >= PERFORMANCE_LEVEL_MINIMAL) return;

        performanceLevel++;

        switch (performanceLevel) {
            case PERFORMANCE_LEVEL_REDUCED:
                LOGGER.warn("⚠ ： 1 -  FSR1，");
                fsr1Initialized = false;
                break;
            case PERFORMANCE_LEVEL_MINIMAL:
                LOGGER.warn("⚠ ： 2 - ");
                if (originalRenderWidth == 0) {
                    originalRenderWidth = renderWidth;
                    originalRenderHeight = renderHeight;
                }
                int newRenderW = (int)(renderWidth * 0.75);
                int newRenderH = (int)(renderHeight * 0.75);
                resize(newRenderW, newRenderH, displayWidth, displayHeight);
                break;
        }
    }

    private void handlePerformanceRecovery() {
        if (performanceLevel <= PERFORMANCE_LEVEL_NORMAL) return;

        performanceLevel--;
        LOGGER.info("✅ ： {}", performanceLevel);

        if (performanceLevel == PERFORMANCE_LEVEL_NORMAL) {
            if (originalRenderWidth > 0) {
                LOGGER.info("✅ Restoring resolution: {}x{} -> {}x{}",
                    renderWidth, renderHeight, originalRenderWidth, originalRenderHeight);
                resize(originalRenderWidth, originalRenderHeight, displayWidth, displayHeight);
                originalRenderWidth = 0;
                originalRenderHeight = 0;
            }
            initFSR1();
        }
    }

    public boolean resize(int renderW, int renderH, int displayW, int displayH) {
        if (!initialized) {
            LOGGER.info("[Resize] ，");
            return initialize(renderW, renderH, displayW, displayH);
        }

        LOGGER.info("[Resize] : {}x{} -> {}x{}", renderW, renderH, displayW, displayH);
        LOGGER.debug("[Resize] : inputFbo=[{},{}], outputFbo=[{},{}]",
            inputFbo[0], inputFbo[1], outputFbo[0], outputFbo[1]);

        if (renderW <= 0 || renderH <= 0 || displayW <= 0 || displayH <= 0) {
            LOGGER.error("[Resize] ⚠ : render={}x{}, display={}x{}",
                renderW, renderH, displayW, displayH);
            return false;
        }

        this.renderWidth = renderW;
        this.renderHeight = renderH;
        this.displayWidth = displayW;
        this.displayHeight = displayH;

        LOGGER.debug("[Resize] ...");
        cleanupResources();

        LOGGER.debug("[Resize] ...");
        createDoubleBufferResources();

        if (usePBO && pboSupported) {
            LOGGER.debug("[Resize] PBO...");
            createPBOs();
        }

        if (fsr1Initialized) {
            LOGGER.debug("[Resize] FSR1...");
            fsr1API.cleanup();
            initFSR1();
        }

        LOGGER.debug("[Resize] : inputFbo=[{},{}], outputFbo=[{},{}]",
            inputFbo[0], inputFbo[1], outputFbo[0], outputFbo[1]);

        LOGGER.info("[Resize] ✅ : {}x{} -> {}x{}", renderW, renderH, displayW, displayH);

        return true;
    }

    private void cleanupResources() {
        int leakedResources = 0;

        for (int i = 0; i < 2; i++) {
            if (inputFbo[i] > 0) {
                LOGGER.debug("[ResourceCleanup]  inputFbo[{}]: {}", i, inputFbo[i]);
                GL30.glDeleteFramebuffers(inputFbo[i]);
                inputFbo[i] = 0;
            } else if (initialized) {
                leakedResources++;
                LOGGER.warn("[ResourceLeak] ⚠ inputFbo[{}] ", i);
            }

            if (inputTexture[i] > 0) {
                LOGGER.debug("[ResourceCleanup]  inputTexture[{}]: {}", i, inputTexture[i]);
                GL11.glDeleteTextures(inputTexture[i]);
                inputTexture[i] = 0;
            } else if (initialized) {
                leakedResources++;
                LOGGER.warn("[ResourceLeak] ⚠ inputTexture[{}] ", i);
            }

            if (outputFbo[i] > 0) {
                LOGGER.debug("[ResourceCleanup]  outputFbo[{}]: {}", i, outputFbo[i]);
                GL30.glDeleteFramebuffers(outputFbo[i]);
                outputFbo[i] = 0;
            } else if (initialized) {
                leakedResources++;
                LOGGER.warn("[ResourceLeak] ⚠ outputFbo[{}] ", i);
            }

            if (outputTexture[i] > 0) {
                LOGGER.debug("[ResourceCleanup]  outputTexture[{}]: {}", i, outputTexture[i]);
                GL11.glDeleteTextures(outputTexture[i]);
                outputTexture[i] = 0;
            } else if (initialized) {
                leakedResources++;
                LOGGER.warn("[ResourceLeak] ⚠ outputTexture[{}] ", i);
            }

            if (pboRead[i] > 0) {
                LOGGER.debug("[ResourceCleanup]  pboRead[{}]: {}", i, pboRead[i]);
                GL15.glDeleteBuffers(pboRead[i]);
                pboRead[i] = 0;
            }

            if (pboWrite[i] > 0) {
                LOGGER.debug("[ResourceCleanup]  pboWrite[{}]: {}", i, pboWrite[i]);
                GL15.glDeleteBuffers(pboWrite[i]);
                pboWrite[i] = 0;
            }
        }

        if (leakedResources > 0) {
            LOGGER.warn("[ResourceLeak] ⚠  {} ", leakedResources);
        } else {
            LOGGER.debug("[ResourceCleanup] ✅ ");
        }
    }

    public void cleanup() {
        if (!initialized) {
            LOGGER.debug("[Cleanup] ，");
            return;
        }

        LOGGER.info("[Cleanup] ...");
        LOGGER.debug("[Cleanup] : inputFbo=[{},{}], outputFbo=[{},{}]",
            inputFbo[0], inputFbo[1], outputFbo[0], outputFbo[1]);

        cleanupResources();

        if (fsr1Initialized && fsr1API != null) {
            LOGGER.debug("[Cleanup] FSR1...");
            fsr1API.cleanup();
            fsr1Initialized = false;
        }

        initialized = false;

        LOGGER.info("[Cleanup] ✅ ");
    }

    public void setSharpness(float sharpness) {
        this.sharpness = Math.max(0.0f, Math.min(1.0f, sharpness));
        if (fsr1Initialized && fsr1API != null) {
            fsr1API.setSharpness(this.sharpness);
        }
    }

    public int getInputTexture() {
        return inputTexture[currentBufferIndex];
    }

    public int getInputFBO() {
        return inputFbo[currentBufferIndex];
    }

    public int getOutputTexture() {
        return outputTexture[(currentBufferIndex + 1) % 2];
    }

    public boolean isInitialized() {
        return initialized;
    }

    public boolean isPBOEnabled() {
        return usePBO && pboSupported;
    }

    public boolean isFSR1Enabled() {
        return fsr1Initialized;
    }

    public int getPerformanceLevel() {
        return performanceLevel;
    }

    public double getAverageFrameTime() {
        return avgFrameTime;
    }

    public String getStatusInfo() {
        StringBuilder sb = new StringBuilder();
        sb.append(":\n");
        sb.append("  PBO : ").append(isPBOEnabled() ? "✅" : "❌").append("\n");
        sb.append("  FSR1 : ").append(isFSR1Enabled() ? "✅" : "❌").append("\n");
        sb.append("  : ").append(performanceLevel).append("\n");
        sb.append("  : ").append(String.format("%.2f", avgFrameTime)).append("ms\n");
        sb.append("  : ").append(renderWidth).append("x").append(renderHeight).append("\n");
        sb.append("  : ").append(displayWidth).append("x").append(displayHeight);
        return sb.toString();
    }
}
