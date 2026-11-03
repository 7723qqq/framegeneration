package com.framegeneration.fsr3;

import org.lwjgl.opengl.GL32C;
import net.minecraft.client.Minecraft;

/**
 * @brief FSR3UIRenderer component for framegeneration
 * @details Provides functionality for the FSR3UIRenderer module.
 */
public class FSR3UIRenderer {

    private static volatile FSR3UIRenderer instance;
    private static final Object LOCK = new Object();

    private volatile int uiTextureId = -1;
    private volatile int uiWidth = 0;
    private volatile int uiHeight = 0;

    private volatile boolean isRenderingUI = false;
    private volatile boolean uiDirty = false;

    private volatile float uiAlpha = 1.0f;
    private volatile boolean enableCompositing = true;

    public static FSR3UIRenderer getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3UIRenderer();
                }
            }
        }
        return instance;
    }

    public void initialize() {
        FSR3Logger.info("Initializing UI Renderer...");

        Minecraft minecraft = Minecraft.getInstance();
        if (minecraft == null) {
            FSR3Logger.error("Minecraft instance is null");
            return;
        }

        uiWidth = Minecraft.getInstance().getWindow().getWidth();
        uiHeight = Minecraft.getInstance().getWindow().getHeight();

        createUITexture();

        FSR3Logger.info("UI dimensions: {}x{}", uiWidth, uiHeight);
        FSR3Logger.info("Format: RGBA8_UNORM");
        FSR3Logger.info("Compositing: {}", enableCompositing ? "enabled" : "disabled");
    }

    private void createUITexture() {
        int[] textures = new int[1];
        GL32C.glGenTextures(textures);
        uiTextureId = textures[0];

        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, uiTextureId);

        GL32C.glTexParameteri(GL32C.GL_TEXTURE_2D, GL32C.GL_TEXTURE_MIN_FILTER, GL32C.GL_LINEAR);
        GL32C.glTexParameteri(GL32C.GL_TEXTURE_2D, GL32C.GL_TEXTURE_MAG_FILTER, GL32C.GL_LINEAR);
        GL32C.glTexParameteri(GL32C.GL_TEXTURE_2D, GL32C.GL_TEXTURE_WRAP_S, GL32C.GL_CLAMP_TO_EDGE);
        GL32C.glTexParameteri(GL32C.GL_TEXTURE_2D, GL32C.GL_TEXTURE_WRAP_T, GL32C.GL_CLAMP_TO_EDGE);

        GL32C.glTexImage2D(
            GL32C.GL_TEXTURE_2D,
            0,
            GL32C.GL_RGBA8,
            uiWidth,
            uiHeight,
            0,
            GL32C.GL_RGBA,
            GL32C.GL_UNSIGNED_BYTE,
            (java.nio.ByteBuffer) null
        );

        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, uiTextureId);

        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, 0);

        FSR3Logger.info("UI texture created, ID: {}", uiTextureId);
    }

    /**
     * Returns true when a current GL context exists. Calling LWJGL static GL
     * functions without one crashes the JVM natively; the check itself throws
     * IllegalStateException when no capabilities are set, hence the catch.
     */
    private static boolean hasGLContext() {
        try {
            return org.lwjgl.opengl.GL.getCapabilities() != null;
        } catch (Throwable t) {
            return false;
        }
    }

    public void beginRenderingUI() {
        if (!enableCompositing) {
            return;
        }

        isRenderingUI = true;

        if (!hasGLContext()) {
            FSR3Logger.debug("beginRenderingUI: no GL context, skipping GL state");
            return;
        }

        int[] viewport = new int[4];
        GL32C.glGetIntegerv(GL32C.GL_VIEWPORT, viewport);

        GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, uiTextureId);

        FSR3Logger.debug("Begin UI rendering");
    }

    public void endRenderingUI() {
        if (!enableCompositing) {
            return;
        }

        isRenderingUI = false;
        uiDirty = true;

        if (hasGLContext()) {
            GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, 0);
        }

        FSR3Logger.debug("End UI rendering, dirty flag set");
    }

    public void compositeUI(int finalOutputTexture) {
        if (!enableCompositing || !uiDirty || uiTextureId <= 0) {
            return;
        }

        if (!hasGLContext()) {
            FSR3Logger.debug("compositeUI: no GL context, skipping");
            return;
        }

        FSR3Logger.debug("Compositing UI texture, alpha={}", uiAlpha);

        int savedFbo = GL32C.glGetInteger(GL32C.GL_FRAMEBUFFER_BINDING);
        int savedTexture = GL32C.glGetInteger(GL32C.GL_TEXTURE_BINDING_2D);
        int[] savedViewport = new int[4];
        GL32C.glGetIntegerv(GL32C.GL_VIEWPORT, savedViewport);

        try {
            int tempFbo = GL32C.glGenFramebuffers();
            GL32C.glBindFramebuffer(GL32C.GL_DRAW_FRAMEBUFFER, tempFbo);
            GL32C.glFramebufferTexture2D(GL32C.GL_FRAMEBUFFER, GL32C.GL_COLOR_ATTACHMENT0,
                GL32C.GL_TEXTURE_2D, finalOutputTexture, 0);

            int fboStatus = GL32C.glCheckFramebufferStatus(GL32C.GL_FRAMEBUFFER);
            if (fboStatus != GL32C.GL_FRAMEBUFFER_COMPLETE) {
                FSR3Logger.error("UI composite FBO incomplete, status: 0x{}", Integer.toHexString(fboStatus));
                return;
            }

            GL32C.glViewport(0, 0, uiWidth, uiHeight);

            GL32C.glEnable(GL32C.GL_BLEND);
            GL32C.glBlendFunc(GL32C.GL_SRC_ALPHA, GL32C.GL_ONE_MINUS_SRC_ALPHA);

            GL32C.glActiveTexture(GL32C.GL_TEXTURE0);
            GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, uiTextureId);

            drawFullscreenQuad();

            GL32C.glDisable(GL32C.GL_BLEND);

            GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, 0);
            GL32C.glDeleteFramebuffers(tempFbo);

            uiDirty = false;
            FSR3Logger.debug("UI composite completed successfully");
        } finally {
            GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, savedFbo);
            GL32C.glBindTexture(GL32C.GL_TEXTURE_2D, savedTexture);
            GL32C.glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);
        }
    }

    private void drawFullscreenQuad() {
        org.lwjgl.opengl.GL11.glBegin(org.lwjgl.opengl.GL11.GL_QUADS);
        org.lwjgl.opengl.GL11.glTexCoord2f(0.0f, 0.0f);
        org.lwjgl.opengl.GL11.glVertex2f(-1.0f, -1.0f);
        org.lwjgl.opengl.GL11.glTexCoord2f(1.0f, 0.0f);
        org.lwjgl.opengl.GL11.glVertex2f(1.0f, -1.0f);
        org.lwjgl.opengl.GL11.glTexCoord2f(1.0f, 1.0f);
        org.lwjgl.opengl.GL11.glVertex2f(1.0f, 1.0f);
        org.lwjgl.opengl.GL11.glTexCoord2f(0.0f, 1.0f);
        org.lwjgl.opengl.GL11.glVertex2f(-1.0f, 1.0f);
        org.lwjgl.opengl.GL11.glEnd();
    }

    public void clearUI() {
        if (!enableCompositing || uiTextureId <= 0) {
            return;
        }

        uiDirty = false;

        if (!hasGLContext()) {
            FSR3Logger.debug("clearUI: no GL context, skipping");
            return;
        }

        FSR3Logger.debug("Clearing UI texture");

        int savedFbo = GL32C.glGetInteger(GL32C.GL_FRAMEBUFFER_BINDING);

        try {
            int tempFbo = GL32C.glGenFramebuffers();
            GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, tempFbo);
            GL32C.glFramebufferTexture2D(GL32C.GL_FRAMEBUFFER, GL32C.GL_COLOR_ATTACHMENT0,
                GL32C.GL_TEXTURE_2D, uiTextureId, 0);

            float[] clearColor = {0.0f, 0.0f, 0.0f, 0.0f};
            GL32C.glClearBufferfv(GL32C.GL_COLOR, 0, clearColor);

            GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, 0);
            GL32C.glDeleteFramebuffers(tempFbo);
        } finally {
            GL32C.glBindFramebuffer(GL32C.GL_FRAMEBUFFER, savedFbo);
        }
    }

    public int getUITextureId() {
        return uiTextureId;
    }

    public int getUIWidth() {
        return uiWidth;
    }

    public int getUIHeight() {
        return uiHeight;
    }

    public void setUIAlpha(float alpha) {
        this.uiAlpha = alpha;
        FSR3Logger.info("UI alpha: {}", alpha);
    }

    public void setCompositingEnabled(boolean enabled) {
        this.enableCompositing = enabled;
        FSR3Logger.info("UI compositing: {}", enabled ? "enabled" : "disabled");
    }

    public boolean isRenderingUI() {
        return isRenderingUI;
    }

    public boolean isUIDirty() {
        return uiDirty;
    }

    public void cleanup() {
        FSR3Logger.info("UI Renderer cleanup...");

        if (uiTextureId >= 0) {
            int[] textures = new int[]{uiTextureId};
            try {
                GL32C.glDeleteTextures(textures);
            } catch (Throwable t) {
                // No GL context (e.g. unit tests): LWJGL throws here and the
                // failed GL32C class-init would poison every later call.
                FSR3Logger.debug("UI texture delete skipped: {}", t.toString());
            }
            uiTextureId = -1;
        }

        uiWidth = 0;
        uiHeight = 0;
        isRenderingUI = false;
        uiDirty = false;
        enableCompositing = true;
        uiAlpha = 1.0f;

        if (instance != null) {
            instance = null;
        }
    }

    public void printStatistics() {
        FSR3Logger.info("UI statistics:");
        FSR3Logger.info("  Resolution: {}x{}", uiWidth, uiHeight);
        FSR3Logger.info("  Alpha: {}", uiAlpha);
        FSR3Logger.info("  Compositing: {}", enableCompositing ? "enabled" : "disabled");
        FSR3Logger.info("  Rendering: {}", isRenderingUI ? "active" : "inactive");
    }
}
