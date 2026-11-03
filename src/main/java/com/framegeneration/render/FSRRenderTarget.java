package com.framegeneration.render;

import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL30;
import com.mojang.blaze3d.pipeline.RenderTarget;
import com.mojang.blaze3d.platform.GlStateManager;
import com.mojang.blaze3d.systems.RenderSystem;
import net.minecraft.client.Minecraft;

/**
 * @brief FSRRenderTarget component for framegeneration
 * @details Provides functionality for the FSRRenderTarget module.
 */
public class FSRRenderTarget {
    private SimpleRenderTarget lowResTarget;
    private SimpleRenderTarget highResTarget;
    private int lowResWidth;
    private int lowResHeight;
    private int highResWidth;
    private int highResHeight;
    private volatile boolean initialized = false;

    public void initialize(int displayWidth, int displayHeight, float renderScale) {
        this.highResWidth = displayWidth;
        this.highResHeight = displayHeight;
        this.lowResWidth = Math.max(1, (int)(displayWidth * renderScale));
        this.lowResHeight = Math.max(1, (int)(displayHeight * renderScale));

        if (lowResTarget != null) {
            lowResTarget.destroy();
        }
        if (highResTarget != null) {
            highResTarget.destroy();
        }

        lowResTarget = new SimpleRenderTarget(lowResWidth, lowResHeight);
        highResTarget = new SimpleRenderTarget(highResWidth, highResHeight);

        initialized = true;
    }

    public void bindLowResTarget() {
        if (!initialized || lowResTarget == null) return;
        lowResTarget.bindWrite(true);
    }

    public void unbindLowResTarget() {
        if (!initialized) return;
        lowResTarget.unbindWrite();
    }

    public void bindHighResTarget() {
        if (!initialized || highResTarget == null) return;
        highResTarget.bindWrite(true);
    }

    public void unbindHighResTarget() {
        if (!initialized) return;
        highResTarget.unbindWrite();
    }

    public int getLowResTextureId() {
        if (!initialized || lowResTarget == null) return -1;
        return lowResTarget.getColorTextureId();
    }

    public int getHighResTextureId() {
        if (!initialized || highResTarget == null) return -1;
        return highResTarget.getColorTextureId();
    }

    public int getLowResFrameBufferId() {
        if (!initialized || lowResTarget == null) return -1;
        return lowResTarget.getFrameBufferId();
    }

    public int getHighResFrameBufferId() {
        if (!initialized || highResTarget == null) return -1;
        return highResTarget.getFrameBufferId();
    }

    public int getLowResWidth() {
        return lowResWidth;
    }

    public int getLowResHeight() {
        return lowResHeight;
    }

    public int getHighResWidth() {
        return highResWidth;
    }

    public int getHighResHeight() {
        return highResHeight;
    }

    public boolean isInitialized() {
        return initialized;
    }

    public void cleanup() {
        if (lowResTarget != null) {
            lowResTarget.destroy();
            lowResTarget = null;
        }
        if (highResTarget != null) {
            highResTarget.destroy();
            highResTarget = null;
        }
        initialized = false;
    }

    public void resize(int newWidth, int newHeight, float renderScale) {
        if (newWidth != highResWidth || newHeight != highResHeight) {
            initialize(newWidth, newHeight, renderScale);
        }
    }

    private static class SimpleRenderTarget {
        private int frameBufferId;
        private int colorTextureId;
        private int depthBufferId;
        private int width;
        private int height;
        private int[] savedViewport = new int[4];

        public SimpleRenderTarget(int width, int height) {
            this.width = Math.max(1, width);
            this.height = Math.max(1, height);
            createBuffers();
        }

        private void createBuffers() {
            frameBufferId = GL30.glGenFramebuffers();
            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, frameBufferId);

            colorTextureId = GL30.glGenTextures();
            GL30.glBindTexture(GL30.GL_TEXTURE_2D, colorTextureId);
            GL30.glTexImage2D(GL30.GL_TEXTURE_2D, 0, GL30.GL_RGBA8, width, height, 0, GL30.GL_RGBA, GL30.GL_UNSIGNED_BYTE, (java.nio.ByteBuffer)null);
            GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_MIN_FILTER, GL30.GL_LINEAR);
            GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_MAG_FILTER, GL30.GL_LINEAR);
            GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_WRAP_S, GL30.GL_CLAMP_TO_EDGE);
            GL30.glTexParameteri(GL30.GL_TEXTURE_2D, GL30.GL_TEXTURE_WRAP_T, GL30.GL_CLAMP_TO_EDGE);
            GL30.glFramebufferTexture2D(GL30.GL_FRAMEBUFFER, GL30.GL_COLOR_ATTACHMENT0, GL30.GL_TEXTURE_2D, colorTextureId, 0);

            depthBufferId = GL30.glGenRenderbuffers();
            GL30.glBindRenderbuffer(GL30.GL_RENDERBUFFER, depthBufferId);
            GL30.glRenderbufferStorage(GL30.GL_RENDERBUFFER, GL30.GL_DEPTH_COMPONENT24, width, height);
            GL30.glFramebufferRenderbuffer(GL30.GL_FRAMEBUFFER, GL30.GL_DEPTH_ATTACHMENT, GL30.GL_RENDERBUFFER, depthBufferId);

            int status = GL30.glCheckFramebufferStatus(GL30.GL_FRAMEBUFFER);
            if (status != GL30.GL_FRAMEBUFFER_COMPLETE) {
                throw new RuntimeException("Framebuffer not complete: " + status);
            }

            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);
        }

        public void bindWrite(boolean clear) {
            GL30.glGetIntegerv(GL30.GL_VIEWPORT, savedViewport);
            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, frameBufferId);
            GlStateManager._viewport(0, 0, width, height);
            if (clear) {
                GlStateManager._clearColor(0.0F, 0.0F, 0.0F, 0.0F);
                GlStateManager._clear(GL11.GL_COLOR_BUFFER_BIT | GL11.GL_DEPTH_BUFFER_BIT, false);
            }
        }

        public void unbindWrite() {
            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);
            GlStateManager._viewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);
        }

        public int getColorTextureId() {
            return colorTextureId;
        }

        public int getFrameBufferId() {
            return frameBufferId;
        }

        public void destroy() {
            if (frameBufferId != 0) {
                GL30.glDeleteFramebuffers(frameBufferId);
                frameBufferId = 0;
            }
            if (colorTextureId != 0) {
                GL30.glDeleteTextures(colorTextureId);
                colorTextureId = 0;
            }
            if (depthBufferId != 0) {
                GL30.glDeleteRenderbuffers(depthBufferId);
                depthBufferId = 0;
            }
        }
    }
}
