package com.framegeneration.mixin;

import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL30;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Unique;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Manager;
import com.framegeneration.fsr3.FSR3UISeparation;
import net.minecraft.client.Minecraft;
import net.minecraft.client.renderer.GameRenderer;

/**
 * @brief MixinUISeparation component for framegeneration
 * @details Provides functionality for the MixinUISeparation module.
 */
@Mixin(value = GameRenderer.class, priority = 850)
public class MixinUISeparation {

    @Unique
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/MixinUISeparation");

    @Unique
    private static int frameGeneration$uiRenderTarget = 0;

    @Unique
    private static boolean frameGeneration$uiRenderingActive = false;

    @Unique
    private static int frameGeneration$frameCount = 0;

    @Inject(method = "render", at = @At("RETURN"))
    private void frameGeneration$afterRenderComplete(float partialTick, long nanoTime, boolean renderLevel, CallbackInfo ci) {
        if (!renderLevel) {
            return;
        }

        if (!FSR3Manager.isFSR3EnabledStatic()) {
            return;
        }

        FSR3UISeparation uiSeparation = FSR3UISeparation.getInstance();
        if (uiSeparation == null || !uiSeparation.shouldRenderUISeparately()) {
            return;
        }

        int mainTexture = frameGeneration$getCurrentMainTexture();
        if (mainTexture != 0) {
            uiSeparation.compositeUIToOutput(mainTexture);
        }

        if (frameGeneration$frameCount++ % 60 == 0) {
            LOGGER.info("FSR3  | :{} FPS",
                (int)(1.0 / partialTick));
        }
    }

    @Unique
    private int frameGeneration$getCurrentMainTexture() {
        try {
            int framebuffer = GL11.glGetInteger(GL30.GL_FRAMEBUFFER_BINDING);
            if (framebuffer == 0) {
                Minecraft mc = Minecraft.getInstance();
                if (mc != null) {
                    com.mojang.blaze3d.pipeline.RenderTarget mainTarget = frameGeneration$getMainRenderTarget(mc);
                    if (mainTarget != null) {
                        int textureId = com.framegeneration.util.RenderTargetHelper.getColorTextureId(mainTarget);
                        if (textureId > 0) {
                            LOGGER.debug("Got main texture from Minecraft main render target: {}", textureId);
                            return textureId;
                        }
                    }
                }
                LOGGER.warn("No framebuffer bound and cannot get main render target");
                return 0;
            }

            int textureId = GL30.glGetFramebufferAttachmentParameteri(
                GL30.GL_FRAMEBUFFER,
                GL30.GL_COLOR_ATTACHMENT0,
                GL30.GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME
            );

            if (textureId > 0) {
                LOGGER.debug("Got current main texture from bound framebuffer: {}", textureId);
                return textureId;
            } else {
                LOGGER.warn("Framebuffer attachment returned invalid texture ID: {}", textureId);
            }
        } catch (Exception e) {
            LOGGER.error("Failed to get current main texture: {}", e.getMessage());

            try {
                Minecraft mc = Minecraft.getInstance();
                if (mc != null) {
                    com.mojang.blaze3d.pipeline.RenderTarget mainTarget = frameGeneration$getMainRenderTarget(mc);
                    if (mainTarget != null) {
                        return com.framegeneration.util.RenderTargetHelper.getColorTextureId(mainTarget);
                    }
                }
            } catch (Exception e2) {
                LOGGER.error("Fallback method also failed: {}", e2.getMessage());
            }
        }
        return 0;
    }

    @Unique
    private com.mojang.blaze3d.pipeline.RenderTarget frameGeneration$getMainRenderTarget(Minecraft mc) {
        if (mc == null) {
            return null;
        }

        // Use public API directly instead of reflection
        try {
            com.mojang.blaze3d.pipeline.RenderTarget target = mc.getMainRenderTarget();
            if (target != null) {
                return target;
            }
        } catch (Exception e) {
            FSR3Logger.debug("getMainRenderTarget failed: {}", e.getMessage());
        }

        return null;
    }
}
