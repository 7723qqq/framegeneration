package com.framegeneration.fsr3.depth;

import org.slf4j.LoggerFactory;
import org.slf4j.Logger;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL30;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Native;
import com.mojang.blaze3d.systems.RenderSystem;

/**
 * @brief FSR3DepthBufferScanner component for framegeneration
 * @details Provides functionality for the FSR3DepthBufferScanner module.
 */
public class FSR3DepthBufferScanner {
    private static final Logger LOGGER = LoggerFactory.getLogger(FSR3Constants.MOD_ID + "/DepthScanner");

    private static volatile FSR3DepthBufferScanner instance;
    private static final Object LOCK = new Object();

    private boolean depthInverted = true;
    private boolean depthInfinite = false;
    private float nearPlane = FSR3Constants.DEFAULT_NEAR_PLANE;
    private float farPlane = FSR3Constants.DEFAULT_FAR_PLANE;
    private int depthBits = 24;
    private volatile boolean scanned = false;

    public static FSR3DepthBufferScanner getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3DepthBufferScanner();
                }
            }
        }
        return instance;
    }

    protected FSR3DepthBufferScanner() {
    }

    public void scanDepthBuffer() {
        if (scanned) return;

        try {
            if (!RenderSystem.isOnRenderThread()) {
                return;
            }

            int framebuffer = GL11.glGetInteger(GL30.GL_FRAMEBUFFER_BINDING);
            if (framebuffer == 0) {
                LOGGER.warn("No framebuffer bound");
                return;
            }

            int depthAttachment = GL30.glGetFramebufferAttachmentParameteri(
                GL30.GL_FRAMEBUFFER,
                GL30.GL_DEPTH_ATTACHMENT,
                GL30.GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE
            );

            if (depthAttachment == GL11.GL_NONE) {
                LOGGER.warn("No depth attachment found");
                return;
            }

            int depthComponentType = GL30.glGetFramebufferAttachmentParameteri(
                GL30.GL_FRAMEBUFFER,
                GL30.GL_DEPTH_ATTACHMENT,
                GL30.GL_FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE
            );

            switch (depthComponentType) {
                case GL30.GL_FLOAT:
                    depthBits = 32;
                    LOGGER.info("Depth buffer: 32-bit float");
                    break;
                case GL30.GL_UNSIGNED_NORMALIZED:
                    depthBits = 24;
                    LOGGER.info("Depth buffer: 24-bit normalized");
                    break;
                case GL30.GL_UNSIGNED_INT:
                    depthBits = 24;
                    LOGGER.info("Depth buffer: 24-bit unsigned int");
                    break;
                default:
                    depthBits = 24;
                    LOGGER.info("Depth buffer: unknown format, assuming 24-bit");
            }

            int depthEncoding = GL30.glGetFramebufferAttachmentParameteri(
                GL30.GL_FRAMEBUFFER,
                GL30.GL_DEPTH_ATTACHMENT,
                GL30.GL_FRAMEBUFFER_ATTACHMENT_DEPTH_SIZE
            );

            LOGGER.info("Depth size: {} bits", depthEncoding);

            detectDepthInversion();

            scanned = true;

            LOGGER.info("Depth buffer scan complete: inverted={}, infinite={}, bits={}",
                       depthInverted, depthInfinite, depthBits);

        } catch (Exception e) {
            LOGGER.error("Error scanning depth buffer", e);
        }
    }

    private void detectDepthInversion() {
        FSR3DepthBuffer depthBuffer = FSR3DepthBuffer.getInstance();
        if (depthBuffer != null && depthBuffer.isInitialized()) {
            depthInverted = depthBuffer.isDepthInverted();
            depthInfinite = depthBuffer.isDepthInfinite();
            LOGGER.info("Depth detection from FSR3DepthBuffer: inverted={}, infinite={}",
                        depthInverted, depthInfinite);
        } else {
            // Fallback to Minecraft defaults
            depthInverted = true;
            depthInfinite = true;
            LOGGER.debug("FSR3DepthBuffer not available, assuming depth inversion and infinite far plane (Minecraft default)");
        }
    }

    public void configureFSR3Depth() {
        try {
            FSR3Native.setDepthConfigurationNative(depthInverted, depthInfinite, nearPlane, farPlane);
            LOGGER.info("Configured FSR3 depth: inverted={}, infinite={}, near={}, far={}",
                        depthInverted, depthInfinite, nearPlane, farPlane);
        } catch (UnsatisfiedLinkError | Exception e) {
            LOGGER.warn("configureFSR3Depth ", e);
        }
    }

    public void setNearPlane(float near) {
        if (near <= 0) {
            LOGGER.warn("Near plane must be positive, got: {}", near);
            return;
        }
        this.nearPlane = near;
    }

    public void setFarPlane(float far) {
        if (far <= 0) {
            LOGGER.warn("Far plane must be positive, got: {}", far);
            return;
        }
        this.farPlane = far;
    }

    public boolean isDepthInverted() {
        return depthInverted;
    }

    public boolean isDepthInfinite() {
        return depthInfinite;
    }

    public float getNearPlane() {
        return nearPlane;
    }

    public float getFarPlane() {
        return farPlane;
    }

    public int getDepthBits() {
        return depthBits;
    }

    public void reset() {
        scanned = false;
    }
}
