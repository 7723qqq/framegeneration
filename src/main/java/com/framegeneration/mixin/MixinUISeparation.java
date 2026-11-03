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
    private static int frameGeneration$frameCount = 0;

    @Unique
    private static int frameGeneration$uiWidth = 0;

    @Unique
    private static int frameGeneration$uiHeight = 0;

    @Inject(method = "render", at = @At("RETURN"))
    private void frameGeneration$afterRenderComplete(float partialTick, long nanoTime, boolean renderLevel, CallbackInfo ci) {
        if (!renderLevel) {
            return;
        }

        if (!FSR3Manager.isFSR3EnabledStatic()) {
            return;
        }

        FSR3UISeparation uiSeparation = frameGeneration$ensureInitialized();
        if (uiSeparation == null || !uiSeparation.shouldRenderUISeparately()) {
            return;
        }

        if (!uiSeparation.hasUI()) {
            return;
        }

        frameGeneration$compositeUIToMainTarget(uiSeparation);

        if (frameGeneration$frameCount++ % 60 == 0) {
            LOGGER.info("FSR3  | :{} FPS",
                (int)(1.0 / partialTick));
        }
    }

    @Unique
    private FSR3UISeparation frameGeneration$ensureInitialized() {
        Minecraft mc = Minecraft.getInstance();
        if (mc == null || mc.getWindow() == null) {
            return null;
        }

        int width = mc.getWindow().getWidth();
        int height = mc.getWindow().getHeight();
        if (width <= 0 || height <= 0) {
            return null;
        }

        FSR3UISeparation uiSeparation = FSR3UISeparation.getInstance();
        if (!uiSeparation.isInitialized() || width != frameGeneration$uiWidth || height != frameGeneration$uiHeight) {
            uiSeparation.initialize(width, height);
            frameGeneration$uiWidth = width;
            frameGeneration$uiHeight = height;
        }
        return uiSeparation;
    }

    /**
     * Composites the captured UI layer onto the final presented image.
     *
     * <p>By the time this runs, the FSR runtime has already blitted its upscaled
     * output back into the main render target, so the colour attachment of that
     * target is the final on-screen image. Earlier revisions sampled whatever FBO
     * happened to be bound here, which during the low-resolution path is the
     * FSR low-res buffer rather than the presented target.</p>
     */
    @Unique
    private void frameGeneration$compositeUIToMainTarget(FSR3UISeparation uiSeparation) {
        Minecraft mc = Minecraft.getInstance();
        if (mc == null) {
            return;
        }

        com.mojang.blaze3d.pipeline.RenderTarget mainTarget = frameGeneration$getMainRenderTarget(mc);
        if (mainTarget == null) {
            return;
        }

        int previousFbo = GL11.glGetInteger(GL30.GL_FRAMEBUFFER_BINDING);
        int[] previousViewport = new int[4];
        GL11.glGetIntegerv(GL11.GL_VIEWPORT, previousViewport);

        try {
            mainTarget.bindWrite(false);
            uiSeparation.compositeUIToOutput(0);
        } catch (Exception e) {
            LOGGER.error("UI composite failed: {}", e.getMessage());
        } finally {
            GL30.glBindFramebuffer(GL30.GL_FRAMEBUFFER, previousFbo);
            GL11.glViewport(previousViewport[0], previousViewport[1],
                previousViewport[2], previousViewport[3]);
        }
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
