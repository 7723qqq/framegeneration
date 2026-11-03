package com.framegeneration.fsr3;

import java.nio.IntBuffer;
import org.lwjgl.BufferUtils;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL30;
import com.framegeneration.mixin.RenderTargetAccessor;
import com.mojang.blaze3d.pipeline.RenderTarget;
import net.minecraft.client.Minecraft;

/**
 * @brief FSR3ColorTextureManager - manager for framegeneration
 * @details Provides functionality for the FSR3ColorTextureManager module.
 */
public class FSR3ColorTextureManager {

    private static int getRenderTargetWidth(RenderTarget target) {
        if (target == null) return 0;
        try {
            return ((RenderTargetAccessor) target).getWidth();
        } catch (Exception e) {
            return 0;
        }
    }

    private static int getRenderTargetHeight(RenderTarget target) {
        if (target == null) return 0;
        try {
            return ((RenderTargetAccessor) target).getHeight();
        } catch (Exception e) {
            return 0;
        }
    }

    private static volatile FSR3ColorTextureManager instance;
    private static final Object LOCK = new Object();

    private int colorTextureId = -1;
    private int colorTextureWidth = 0;
    private int colorTextureHeight = 0;
    private int colorFormat = GL11.GL_RGBA8;

    private boolean debugVisualization = false;
    private volatile boolean initialized = false;

    public static FSR3ColorTextureManager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3ColorTextureManager();
                }
            }
        }
        return instance;
    }

    public void initialize() {
        if (initialized) {
            return;
        }

        FSR3Logger.info("Initializing color texture manager...");

        Minecraft minecraft = Minecraft.getInstance();
        if (minecraft == null) {
            FSR3Logger.error("Failed to get Minecraft instance");
            return;
        }

        RenderTarget mainTarget = getMainRenderTarget(minecraft);
        if (mainTarget == null) {
            FSR3Logger.error("Failed to get main render target");
            return;
        }

        colorTextureId = com.framegeneration.util.RenderTargetHelper.getColorTextureId(mainTarget);
        colorTextureWidth = getRenderTargetWidth(mainTarget);
        colorTextureHeight = getRenderTargetHeight(mainTarget);

        colorFormat = detectColorFormat(colorTextureId);

        FSR3Logger.info("Color texture info:");
        FSR3Logger.info("   ID: {}", colorTextureId);
        FSR3Logger.info("  Size: {}x{}", colorTextureWidth, colorTextureHeight);
        FSR3Logger.info("  Format: {} (0x{})", getFormatName(colorFormat), Integer.toHexString(colorFormat));

        initialized = true;
    }

    private int detectColorFormat(int textureId) {
        if (textureId <= 0) {
            return GL11.GL_RGBA8;
        }

        // Guard: calling LWJGL static GL functions without a current context
        // crashes the JVM natively (EXCEPTION_ACCESS_VIOLATION) — it cannot be
        // caught by the try/catch below. Kept inside the try block so any
        // capability lookup failure also falls back to RGBA8.
        try {
            if (org.lwjgl.opengl.GL.getCapabilities() == null) {
                FSR3Logger.warn("detectColorFormat: no GL context, using RGBA8");
                return GL11.GL_RGBA8;
            }

            int prevTexture = GL11.glGetInteger(GL11.GL_TEXTURE_BINDING_2D);
            GL11.glBindTexture(GL11.GL_TEXTURE_2D, textureId);

            IntBuffer params = BufferUtils.createIntBuffer(1);
            GL30.glGetTexLevelParameteriv(GL11.GL_TEXTURE_2D, 0, GL30.GL_TEXTURE_INTERNAL_FORMAT, params);

            int format = params.get(0);

            GL11.glBindTexture(GL11.GL_TEXTURE_2D, prevTexture);

            if (format == 0) {
                return GL11.GL_RGBA8;
            }

            return format;
        } catch (Exception e) {
            FSR3Logger.warn("Failed to detect format, using RGBA8: {}", e.getMessage());
            return GL11.GL_RGBA8;
        }
    }

    private String getFormatName(int format) {
        switch (format) {
            case GL11.GL_RGBA8: return "RGBA8";
            case GL11.GL_RGB8: return "RGB8";
            case GL30.GL_RGBA16F: return "RGBA16F";
            case GL30.GL_RGBA32F: return "RGBA32F";
            case GL30.GL_RGB16F: return "RGB16F";
            case GL30.GL_RGB32F: return "RGB32F";
            case GL30.GL_R11F_G11F_B10F: return "R11F_G11F_B10F";
            case GL30.GL_RGB10_A2: return "RGB10_A2";
            case GL30.GL_SRGB8_ALPHA8: return "SRGB8_ALPHA8";
            default: return "UNKNOWN";
        }
    }

    public int getColorTextureId() {
        return colorTextureId;
    }

    public int getColorTextureWidth() {
        return colorTextureWidth;
    }

    public int getColorTextureHeight() {
        return colorTextureHeight;
    }

    public int getColorFormat() {
        return colorFormat;
    }

    public void setDebugVisualization(boolean enabled) {
        this.debugVisualization = enabled;
    }

    public void updateColorTexture() {
        if (!initialized) {
            return;
        }

        Minecraft minecraft = Minecraft.getInstance();
        if (minecraft == null) {
            return;
        }

        RenderTarget mainTarget = getMainRenderTarget(minecraft);
        if (mainTarget == null) {
            return;
        }

        int newColorId = com.framegeneration.util.RenderTargetHelper.getColorTextureId(mainTarget);
        int newWidth = getRenderTargetWidth(mainTarget);
        int newHeight = getRenderTargetHeight(mainTarget);

        if (newColorId != colorTextureId ||
            newWidth != colorTextureWidth ||
            newHeight != colorTextureHeight) {

            int oldFormat = colorFormat;
            colorFormat = detectColorFormat(newColorId);

            FSR3Logger.info("Color texture updated:");
            FSR3Logger.info("   ID: {} ->  ID: {}", colorTextureId, newColorId);
            FSR3Logger.info("  Size: {}x{} -> Size: {}x{}",
                           colorTextureWidth, colorTextureHeight, newWidth, newHeight);
            if (oldFormat != colorFormat) {
                FSR3Logger.info("  Format: {} -> Format: {}", getFormatName(oldFormat), getFormatName(colorFormat));
            }

            colorTextureId = newColorId;
            colorTextureWidth = newWidth;
            colorTextureHeight = newHeight;
        }
    }

    public void cleanup() {
        FSR3Logger.info("Cleaning up color texture manager...");

        colorTextureId = -1;
        colorTextureWidth = 0;
        colorTextureHeight = 0;
        colorFormat = GL11.GL_RGBA8;
        debugVisualization = false;
        initialized = false;

        if (instance != null) {
            instance = null;
        }
    }

    public boolean isInitialized() {
        return initialized;
    }

    private RenderTarget getMainRenderTarget(Minecraft mc) {
        if (mc == null) {
            return null;
        }

        try {
            return mc.getMainRenderTarget();
        } catch (Exception e) {
            FSR3Logger.debug("getMainRenderTarget: not available: {}", e.getMessage());
        }

        return null;
    }
}
