package com.framegeneration.fsr3;

import java.util.concurrent.atomic.AtomicBoolean;
import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL30;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Native;

/**
 * @brief FSR3ScreenPresenter component for framegeneration
 * @details Provides functionality for the FSR3ScreenPresenter module.
 */
public class FSR3ScreenPresenter {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/ScreenPresenter");

    private static volatile FSR3ScreenPresenter instance;
    private static final Object LOCK = new Object();

    private final AtomicBoolean initialized = new AtomicBoolean(false);
    private final AtomicBoolean swapChainReady = new AtomicBoolean(false);

    private int displayWidth = 0;
    private int displayHeight = 0;
    private int renderWidth = 0;
    private int renderHeight = 0;

    private long windowHandle = 0;
    private int frameCount = 0;

    private long lastPresentTime = 0;
    private float avgPresentTime = 0;

    public static FSR3ScreenPresenter getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3ScreenPresenter();
                }
            }
        }
        return instance;
    }

    private FSR3ScreenPresenter() {
    }

    public boolean initialize(int renderW, int renderH, int displayW, int displayH) {
        if (initialized.get()) {
            return true;
        }

        LOGGER.info("Initializing FSR3 screen presenter...");
        LOGGER.info("  Render: {}x{}", renderW, renderH);
        LOGGER.info("  Display: {}x{}", displayW, displayH);

        this.renderWidth = renderW;
        this.renderHeight = renderH;
        this.displayWidth = displayW;
        this.displayHeight = displayH;

        if (FSR3Config.isVulkanPresentEnabled()) {
            windowHandle = FSR3Native.getWindowHandle();

            if (windowHandle != 0) {
                LOGGER.info("Got window handle: {}", windowHandle);

                boolean swapChainSuccess = FSR3Native.initializeSwapChain(
                    windowHandle, displayWidth, displayHeight, FSR3Config.isVSyncEnabled());

                if (swapChainSuccess) {
                    swapChainReady.set(true);
                    LOGGER.info("Vulkan swap chain initialized successfully");
                } else {
                    LOGGER.warn("Failed to initialize Vulkan swap chain, using OpenGL fallback");
                }
            } else {
                LOGGER.warn("Could not get window handle, using OpenGL fallback");
            }
        }

        initialized.set(true);
        LOGGER.info("FSR3 screen presenter initialized (Vulkan: {})", swapChainReady.get());
        return true;
    }

    public boolean present(int outputTexture) {
        if (!initialized.get()) {
            LOGGER.warn("Screen presenter not initialized");
            return false;
        }

        long startTime = System.nanoTime();
        boolean success = false;

        try {
            if (swapChainReady.get() && FSR3Config.isVulkanPresentEnabled()) {
                success = presentViaVulkan(outputTexture);
            }

            if (!success) {
                success = presentViaOpenGL(outputTexture);
            }

            if (success) {
                frameCount++;
            }

        } catch (Exception e) {
            LOGGER.error("Present failed", e);
            success = false;
        }

        long endTime = System.nanoTime();
        float presentTime = (endTime - startTime) / 1_000_000.0f;
        updatePresentStats(presentTime);

        return success;
    }

    private boolean presentViaVulkan(int glTexture) {
        try {
            return FSR3Native.presentGLTextureToScreenWithResult(glTexture, displayWidth, displayHeight);
        } catch (Exception e) {
            LOGGER.error("Vulkan present failed", e);
            return false;
        }
    }

    private boolean presentViaOpenGL(int glTexture) {
        try {
            int[] currentFBO = new int[1];
            GL11.glGetIntegerv(GL30.GL_FRAMEBUFFER_BINDING, currentFBO);

            int[] savedViewport = new int[4];
            GL11.glGetIntegerv(GL11.GL_VIEWPORT, savedViewport);

            int savedMatrixMode = GL11.glGetInteger(GL11.GL_MATRIX_MODE);

            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);

            GL11.glBindTexture(GL11.GL_TEXTURE_2D, glTexture);

            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_LINEAR);
            GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_LINEAR);

            GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
            GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);

            GL11.glClear(GL11.GL_COLOR_BUFFER_BIT);

            GL11.glMatrixMode(GL11.GL_PROJECTION);
            GL11.glPushMatrix();
            GL11.glLoadIdentity();
            GL11.glMatrixMode(GL11.GL_MODELVIEW);
            GL11.glPushMatrix();
            GL11.glLoadIdentity();

            GL11.glDisable(GL11.GL_DEPTH_TEST);
            GL11.glDisable(GL11.GL_BLEND);
            GL11.glEnable(GL11.GL_TEXTURE_2D);

            GL11.glColor4f(1.0f, 1.0f, 1.0f, 1.0f);

            GL11.glBegin(GL11.GL_QUADS);
            GL11.glTexCoord2f(0.0f, 0.0f); GL11.glVertex2f(-1.0f, -1.0f);
            GL11.glTexCoord2f(1.0f, 0.0f); GL11.glVertex2f( 1.0f, -1.0f);
            GL11.glTexCoord2f(1.0f, 1.0f); GL11.glVertex2f( 1.0f,  1.0f);
            GL11.glTexCoord2f(0.0f, 1.0f); GL11.glVertex2f(-1.0f,  1.0f);
            GL11.glEnd();

            GL11.glDisable(GL11.GL_TEXTURE_2D);
            GL11.glEnable(GL11.GL_DEPTH_TEST);

            GL11.glMatrixMode(GL11.GL_PROJECTION);
            GL11.glPopMatrix();
            GL11.glMatrixMode(GL11.GL_MODELVIEW);
            GL11.glPopMatrix();

            GL11.glMatrixMode(savedMatrixMode);

            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, currentFBO[0]);
            GL11.glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);

            return true;

        } catch (Exception e) {
            LOGGER.error("OpenGL present failed", e);
            return false;
        }
    }

    public void resize(int newDisplayWidth, int newDisplayHeight) {
        if (newDisplayWidth == displayWidth && newDisplayHeight == displayHeight) {
            return;
        }

        LOGGER.info("Resizing screen presenter: {}x{} -> {}x{}",
            displayWidth, displayHeight, newDisplayWidth, newDisplayHeight);

        this.displayWidth = newDisplayWidth;
        this.displayHeight = newDisplayHeight;

        float scale = FSR3Config.getRenderScale();
        this.renderWidth = (int)(newDisplayWidth * scale);
        this.renderHeight = (int)(newDisplayHeight * scale);

        if (swapChainReady.get()) {
            boolean success = FSR3Native.recreateSwapChainWithResult(displayWidth, displayHeight);
            if (!success) {
                LOGGER.warn("Failed to recreate swap chain after resize");
                swapChainReady.set(false);
            }
        }
    }

    public void setVSync(boolean enabled) {
        if (swapChainReady.get()) {
            FSR3Native.setPresentMode(enabled);
        }
    }

    public void cleanup() {
        if (!initialized.get()) {
            return;
        }

        LOGGER.info("Cleaning up FSR3 screen presenter...");

        if (swapChainReady.get()) {
            FSR3Native.destroySwapChain();
            swapChainReady.set(false);
        }

        initialized.set(false);
        frameCount = 0;
    }

    private void updatePresentStats(float presentTime) {
        lastPresentTime = (long)presentTime;
        float alpha = 0.1f;
        avgPresentTime = avgPresentTime * (1 - alpha) + presentTime * alpha;
    }

    public boolean isInitialized() {
        return initialized.get();
    }

    public boolean isVulkanPresentActive() {
        return swapChainReady.get();
    }

    public int getFrameCount() {
        return frameCount;
    }

    public float getLastPresentTime() {
        return lastPresentTime / 1_000_000.0f;
    }

    public float getAveragePresentTime() {
        return avgPresentTime;
    }

    public int getDisplayWidth() {
        return displayWidth;
    }

    public int getDisplayHeight() {
        return displayHeight;
    }

    public int getRenderWidth() {
        return renderWidth;
    }

    public int getRenderHeight() {
        return renderHeight;
    }

    public void printStats() {
        LOGGER.info("FSR3 Screen Presenter Stats:");
        LOGGER.info("  Frames presented: {}", frameCount);
        LOGGER.info("  Vulkan present: {}", swapChainReady.get());
        LOGGER.info("  Last present time: {}ms", String.format("%.2f", lastPresentTime / 1_000_000.0));
        LOGGER.info("  Avg present time: {}ms", String.format("%.2f", avgPresentTime));
        LOGGER.info("  Display: {}x{}", displayWidth, displayHeight);
        LOGGER.info("  Render: {}x{}", renderWidth, renderHeight);
    }
}
