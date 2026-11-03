package com.framegeneration.mixin;

import java.nio.ByteBuffer;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL12;
import org.lwjgl.opengl.GL30;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Unique;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;
import com.framegeneration.fsr.FSRAdapter;
import com.framegeneration.fsr.OfficialFSRManager;
import com.framegeneration.fsr3.FSR3Logger;
import com.mojang.blaze3d.pipeline.RenderTarget;
import net.minecraft.client.Minecraft;
import net.minecraft.client.renderer.GameRenderer;

/**
 * @brief MixinOfficialFSRIntegration - integration for framegeneration
 * @details Provides functionality for the MixinOfficialFSRIntegration module.
 */
@Mixin(value = GameRenderer.class, priority = 950)
public class MixinOfficialFSRIntegration {

    @Unique
    private static OfficialFSRManager officialFSRManager;
    @Unique
    private static boolean initialized = false;

    @Unique
    private static final int GL_FRAMEBUFFER = GL30.GL_FRAMEBUFFER;
    @Unique
    private static final int GL_COLOR_BUFFER_BIT = GL11.GL_COLOR_BUFFER_BIT;
    @Unique
    private static final int GL_DEPTH_BUFFER_BIT = GL11.GL_DEPTH_BUFFER_BIT;
    @Unique
    private static final int GL_STENCIL_BUFFER_BIT = GL11.GL_STENCIL_BUFFER_BIT;
    @Unique
    private static final int GL_READ_FRAMEBUFFER = GL30.GL_READ_FRAMEBUFFER;
    @Unique
    private static final int GL_DRAW_FRAMEBUFFER = GL30.GL_DRAW_FRAMEBUFFER;

    @Unique
    private static int savedFramebuffer = 0;
    @Unique
    private static int[] savedViewport = new int[4];
    @Unique
    private static boolean glStateSaved = false;

    @Unique
    private int fsrInputTexture = -1;
    @Unique
    private int fsrOutputTexture = -1;
    @Unique
    private int fsrFramebuffer = -1;
    @Unique
    private int fsrOutputFramebuffer = -1;

    @Unique
    private int currentWidth = 0;
    @Unique
    private int currentHeight = 0;
    @Unique
    private int targetWidth = 0;
    @Unique
    private int targetHeight = 0;

    @Unique
    private static long frameCount = 0;
    @Unique
    private static long lastPerfLogTime = 0;
    @Unique
    private static final long PERF_LOG_INTERVAL = 60000;

    private void initializeOfficialFSR() {
        if (initialized) return;

        try {
            officialFSRManager = OfficialFSRManager.getInstance();

            if (officialFSRManager.initialize()) {
                initialized = true;
                createFSRTextures();
                FSR3Logger.info("Official FSR integration initialized successfully");
            } else {
                FSR3Logger.error("Failed to initialize Official FSR integration");
            }
        } catch (Exception e) {
            FSR3Logger.error("Error initializing Official FSR integration: " + e.getMessage(), e);
        }
    }

    private void createFSRTextures() {
        Minecraft mc = Minecraft.getInstance();
        if (mc.getWindow() == null) return;

        targetWidth = mc.getWindow().getWidth();
        targetHeight = mc.getWindow().getHeight();

        if (targetWidth <= 0 || targetHeight <= 0) return;

        currentWidth = calculateRenderWidth(targetWidth);
        currentHeight = calculateRenderHeight(targetHeight);

        if (currentWidth <= 0 || currentHeight <= 0) {
            currentWidth = targetWidth;
            currentHeight = targetHeight;
        }

        FSR3Logger.info("Creating FSR textures: %dx%d -> %dx%d",
            currentWidth, currentHeight, targetWidth, targetHeight);

        cleanupTextures();

        fsrInputTexture = createRenderTexture(currentWidth, currentHeight);
        if (fsrInputTexture == -1) {
            FSR3Logger.error("Failed to create input render texture");
            return;
        }

        fsrOutputTexture = createOutputTexture(targetWidth, targetHeight);
        if (fsrOutputTexture == -1) {
            FSR3Logger.error("Failed to create output texture");
            cleanupTextures();
            return;
        }

        fsrFramebuffer = createFramebuffer(fsrInputTexture);
        if (fsrFramebuffer == -1) {
            cleanupTextures();
            return;
        }

        fsrOutputFramebuffer = createOutputFramebuffer(fsrOutputTexture);
        if (fsrOutputFramebuffer == -1) {
            cleanupTextures();
            return;
        }

        FSR3Logger.info("FSR textures created: input=%d, output=%d, fbo=%d, outputFbo=%d",
            fsrInputTexture, fsrOutputTexture, fsrFramebuffer, fsrOutputFramebuffer);
    }

    private int calculateRenderWidth(int targetWidth) {
        if (officialFSRManager == null || !officialFSRManager.isAvailable()) {
            return targetWidth;
        }
        return (int)(targetWidth / getScaleFactor());
    }

    private int calculateRenderHeight(int targetHeight) {
        if (officialFSRManager == null || !officialFSRManager.isAvailable()) {
            return targetHeight;
        }
        return (int)(targetHeight / getScaleFactor());
    }

    private float getScaleFactor() {
        if (officialFSRManager == null) return 1.0f;

        switch (officialFSRManager.getCurrentQuality()) {
            case ULTRA_QUALITY: return 1.3f;
            case QUALITY: return 1.5f;
            case BALANCED: return 1.7f;
            case PERFORMANCE: return 2.0f;
            default: return 1.5f;
        }
    }

    private int createRenderTexture(int width, int height) {
        int[] textures = new int[1];
        GL11.glGenTextures(textures);
        int textureId = textures[0];

        if (textureId <= 0) {
            FSR3Logger.error("Failed to generate render texture ID");
            return -1;
        }

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, textureId);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_S, GL11.GL_CLAMP);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_T, GL11.GL_CLAMP);
        GL11.glTexImage2D(GL11.GL_TEXTURE_2D, 0, GL11.GL_RGBA8, width, height, 0,
            GL11.GL_RGBA, GL11.GL_UNSIGNED_BYTE, (ByteBuffer) null);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

        return textureId;
    }

    private int createOutputTexture(int width, int height) {
        int[] textures = new int[1];
        GL11.glGenTextures(textures);
        int textureId = textures[0];

        if (textureId <= 0) {
            FSR3Logger.error("Failed to generate output texture ID");
            return -1;
        }

        GL11.glBindTexture(GL11.GL_TEXTURE_2D, textureId);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MIN_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_MAG_FILTER, GL11.GL_LINEAR);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_S, GL12.GL_CLAMP_TO_EDGE);
        GL11.glTexParameteri(GL11.GL_TEXTURE_2D, GL11.GL_TEXTURE_WRAP_T, GL12.GL_CLAMP_TO_EDGE);
        GL11.glTexImage2D(GL11.GL_TEXTURE_2D, 0, GL11.GL_RGBA8, width, height, 0,
            GL11.GL_RGBA, GL11.GL_UNSIGNED_BYTE, (ByteBuffer) null);
        GL11.glBindTexture(GL11.GL_TEXTURE_2D, 0);

        return textureId;
    }

    private int createFramebuffer(int texture) {
        return createFramebufferInternal(texture, "input");
    }

    private int createOutputFramebuffer(int texture) {
        return createFramebufferInternal(texture, "output");
    }

    private int createFramebufferInternal(int texture, String name) {
        int[] framebuffers = new int[1];
        GL30.glGenFramebuffers(framebuffers);
        int framebufferId = framebuffers[0];

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, framebufferId);
        GL30.glFramebufferTexture2D(GL30.GL_FRAMEBUFFER,
            GL30.GL_COLOR_ATTACHMENT0, GL11.GL_TEXTURE_2D, texture, 0);

        int status = GL30.glCheckFramebufferStatus(GL30.GL_FRAMEBUFFER);
        if (status != GL30.GL_FRAMEBUFFER_COMPLETE) {
            FSR3Logger.error("Framebuffer not complete for %s: 0x%s", name, Integer.toHexString(status));
            GL30.glDeleteFramebuffers(framebuffers);
            return -1;
        }

        GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, 0);
        return framebufferId;
    }

    @Inject(method = "render", at = @At("HEAD"))
    private void onRenderBegin(float partialTicks, long nanoTime, boolean renderLevel, CallbackInfo ci) {
        long startTime = System.nanoTime();

        if (!initialized) {
            initializeOfficialFSR();
            return;
        }

        if (!officialFSRManager.isEnabled() || !officialFSRManager.isAvailable()) {
            return;
        }

        setupFSRRendering();

        if (System.currentTimeMillis() - lastPerfLogTime > PERF_LOG_INTERVAL) {
            lastPerfLogTime = System.currentTimeMillis();
            FSR3Logger.debug("FSR render HEAD took %.2fms", (System.nanoTime() - startTime) / 1_000_000.0);
        }
    }

    private void setupFSRRendering() {
        if (fsrFramebuffer == -1 || currentWidth <= 0 || currentHeight <= 0) {
            return;
        }

        if (!glStateSaved) {
            savedFramebuffer = GL11.glGetInteger(GL30.GL_FRAMEBUFFER_BINDING);
            savedViewport[0] = GL11.glGetInteger(GL11.GL_VIEWPORT);
            savedViewport[1] = GL11.glGetInteger(GL11.GL_VIEWPORT + 4);
            savedViewport[2] = GL11.glGetInteger(GL11.GL_VIEWPORT + 8);
            savedViewport[3] = GL11.glGetInteger(GL11.GL_VIEWPORT + 12);
            glStateSaved = true;
        }

        GL30.glBindFramebuffer(GL_FRAMEBUFFER, fsrFramebuffer);
        GL11.glViewport(0, 0, currentWidth, currentHeight);
        GL11.glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        GL11.glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    }

    @Inject(method = "render", at = @At("RETURN"))
    private void onRenderEnd(float partialTicks, long nanoTime, boolean renderLevel, CallbackInfo ci) {
        long startTime = System.nanoTime();

        if (!initialized || !officialFSRManager.isEnabled() || !officialFSRManager.isAvailable()) {
            return;
        }

        applyFSRUpscaling();

        frameCount++;
        if (frameCount % 600 == 0) {
            FSR3Logger.debug("FSR render END took %.2fms, frames=%d",
                (System.nanoTime() - startTime) / 1_000_000.0, frameCount);
        }
    }

    private void applyFSRUpscaling() {
        if (fsrInputTexture == -1 || fsrOutputTexture == -1) {
            return;
        }

        restoreOpenGLState();

        boolean success = officialFSRManager.processFrame(fsrInputTexture, fsrOutputTexture, currentWidth, currentHeight);

        if (success) {
            blitToScreen();
        } else {
            applyFallbackRendering();
        }
    }

    private void blitToScreen() {
        if (fsrOutputFramebuffer == -1 || targetWidth <= 0 || targetHeight <= 0) {
            return;
        }

        Minecraft mc = Minecraft.getInstance();
        if (mc == null) return;

        RenderTarget mainTarget = getMainRenderTarget(mc);
        if (mainTarget == null) return;

        int targetFboId = getFrameBufferId(mainTarget);
        int screenWidth = getRenderTargetWidth(mainTarget);
        int screenHeight = getRenderTargetHeight(mainTarget);

        if (screenWidth <= 0 || screenHeight <= 0) return;

        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, fsrOutputFramebuffer);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, targetFboId > 0 ? targetFboId : 0);

        GL30.glBlitFramebuffer(
            0, 0, targetWidth, targetHeight,
            0, 0, screenWidth, screenHeight,
            GL30.GL_COLOR_BUFFER_BIT,
            GL30.GL_LINEAR
        );

        GL30.glBindFramebuffer(GL30.GL_READ_FRAMEBUFFER, 0);
        GL30.glBindFramebuffer(GL30.GL_DRAW_FRAMEBUFFER, 0);
    }

    private void applyFallbackRendering() {
        Minecraft mc = Minecraft.getInstance();
        if (mc == null) return;

        RenderTarget mainTarget = getMainRenderTarget(mc);
        if (mainTarget == null) return;

        int targetFboId = getFrameBufferId(mainTarget);
        int targetW = getRenderTargetWidth(mainTarget);
        int targetH = getRenderTargetHeight(mainTarget);

        if (targetW <= 0 || targetH <= 0) return;

        GL30.glBindFramebuffer(GL_READ_FRAMEBUFFER, fsrFramebuffer);
        GL30.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, targetFboId > 0 ? targetFboId : 0);
        GL30.glBlitFramebuffer(
            0, 0, currentWidth, currentHeight,
            0, 0, targetW, targetH,
            GL30.GL_COLOR_BUFFER_BIT,
            GL30.GL_LINEAR
        );

        GL30.glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        GL30.glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    }

    private void restoreOpenGLState() {
        if (glStateSaved) {
            GL30.glBindFramebuffer(GL_FRAMEBUFFER, savedFramebuffer);
            GL11.glViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);
            glStateSaved = false;
        } else {
            GL30.glBindFramebuffer(GL_FRAMEBUFFER, 0);
            if (targetWidth > 0 && targetHeight > 0) {
                GL11.glViewport(0, 0, targetWidth, targetHeight);
            }
        }
    }

    private RenderTarget getMainRenderTarget(Minecraft mc) {
        if (mc == null || mc.gameRenderer == null) return null;
        try {
            return mc.getMainRenderTarget();
        } catch (Exception e) {
            FSR3Logger.debug("getMainRenderTarget failed: " + e.getMessage());
            return null;
        }
    }

    private int getFrameBufferId(RenderTarget target) {
        if (target == null) return 0;
        try {
            return ((RenderTargetAccessor) target).getFrameBufferId();
        } catch (Exception e) {
            return 0;
        }
    }

    private int getRenderTargetWidth(RenderTarget target) {
        if (target == null) return 0;
        return target.width;
    }

    private int getRenderTargetHeight(RenderTarget target) {
        if (target == null) return 0;
        return target.height;
    }

    @Inject(method = "resize", at = @At("HEAD"))
    private void onResize(int width, int height, CallbackInfo ci) {
        if (initialized && officialFSRManager != null &&
            (width != targetWidth || height != targetHeight)) {
            cleanupTextures();
            createFSRTextures();
            FSR3Logger.info("FSR textures recreated for resolution: %dx%d", width, height);
        }
    }

    private void cleanupTextures() {
        if (fsrInputTexture != -1) {
            GL11.glDeleteTextures(new int[]{fsrInputTexture});
            fsrInputTexture = -1;
        }

        if (fsrOutputTexture != -1) {
            GL11.glDeleteTextures(new int[]{fsrOutputTexture});
            fsrOutputTexture = -1;
        }

        if (fsrFramebuffer != -1) {
            GL30.glDeleteFramebuffers(new int[]{fsrFramebuffer});
            fsrFramebuffer = -1;
        }

        if (fsrOutputFramebuffer != -1) {
            GL30.glDeleteFramebuffers(new int[]{fsrOutputFramebuffer});
            fsrOutputFramebuffer = -1;
        }
    }

    @Unique
    private static OfficialFSRManager.PerformanceStats getPerformanceStats() {
        if (officialFSRManager != null && officialFSRManager.isAvailable()) {
            return officialFSRManager.getPerformanceStats();
        }
        return null;
    }

    @Unique
    private static boolean isOfficialFSRAvailable() {
        return initialized && officialFSRManager != null && officialFSRManager.isAvailable();
    }

    @Unique
    private static void setOfficialFSREnabled(boolean enabled) {
        if (officialFSRManager != null) {
            officialFSRManager.setEnabled(enabled);
        }
    }

    @Unique
    private static void updateFSRConfiguration(int version, int quality, float sharpness) {
        if (officialFSRManager != null) {
            FSRAdapter.FSRVersion[] versions = FSRAdapter.FSRVersion.values();
            FSRAdapter.FSRQuality[] qualities = FSRAdapter.FSRQuality.values();

            if (version < 0 || version >= versions.length) {
                FSR3Logger.error("Invalid FSR version index: " + version);
                return;
            }
            if (quality < 0 || quality >= qualities.length) {
                FSR3Logger.error("Invalid FSR quality index: " + quality);
                return;
            }

            FSRAdapter.FSRVersion fsrVersion = versions[version];
            FSRAdapter.FSRQuality fsrQuality = qualities[quality];

            officialFSRManager.updateConfiguration(fsrVersion, fsrQuality, sharpness);
        }
    }
}
