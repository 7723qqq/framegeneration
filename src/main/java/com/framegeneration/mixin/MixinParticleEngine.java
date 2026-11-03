package com.framegeneration.mixin;

import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Unique;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;
import com.framegeneration.fsr3.FSR3Manager;
import com.framegeneration.fsr3.reactive.FSR3ReactiveMaskManager;
import com.framegeneration.fsr3.reactive.FSR3ReactiveMaskScanner;
import com.mojang.blaze3d.vertex.PoseStack;
import net.minecraft.client.Camera;
import net.minecraft.client.particle.ParticleEngine;
import net.minecraft.client.renderer.LightTexture;
import net.minecraft.client.renderer.MultiBufferSource;

/**
 * @brief MixinParticleEngine component for framegeneration
 * @details Provides functionality for the MixinParticleEngine module.
 */
@Mixin(ParticleEngine.class)
public class MixinParticleEngine {

    @Unique
    private static int frameGeneration$particleCount = 0;

    @Unique
    private static boolean frameGeneration$inParticleRender = false;

    @Inject(method = "tick", at = @At("HEAD"))
    private void frameGeneration$onTickStart(CallbackInfo ci) {
        if (!FSR3Manager.isFSR3EnabledStatic()) {
            return;
        }

        FSR3ReactiveMaskScanner scanner = FSR3ReactiveMaskScanner.getInstance();
        if (scanner != null) {
            scanner.beginParticleFrame();
        }
    }

    @Inject(method = "tick", at = @At("RETURN"))
    private void frameGeneration$onTickEnd(CallbackInfo ci) {
        if (!FSR3Manager.isFSR3EnabledStatic()) {
            return;
        }

        FSR3ReactiveMaskScanner scanner = FSR3ReactiveMaskScanner.getInstance();
        if (scanner != null) {
            scanner.endParticleFrame();
        }
    }

    @Inject(method = "render", at = @At("HEAD"))
    private void frameGeneration$onRenderStart(
            PoseStack poseStack,
            MultiBufferSource.BufferSource bufferSource,
            LightTexture lightTexture,
            Camera camera,
            float partialTick,
            CallbackInfo ci) {

        if (!FSR3Manager.isFSR3EnabledStatic()) {
            return;
        }

        frameGeneration$particleCount = 0;
        frameGeneration$inParticleRender = true;

        FSR3ReactiveMaskManager maskManager = FSR3ReactiveMaskManager.getInstance();
        if (maskManager != null && maskManager.isInitialized()) {
            maskManager.beginRenderingParticles();
        }
    }

    @Inject(method = "render", at = @At("RETURN"))
    private void frameGeneration$onRenderEnd(
            PoseStack poseStack,
            MultiBufferSource.BufferSource bufferSource,
            LightTexture lightTexture,
            Camera camera,
            float partialTick,
            CallbackInfo ci) {

        if (!FSR3Manager.isFSR3EnabledStatic()) {
            return;
        }

        frameGeneration$inParticleRender = false;

        FSR3ReactiveMaskManager maskManager = FSR3ReactiveMaskManager.getInstance();
        if (maskManager != null && maskManager.isInitialized()) {
            maskManager.endRenderingParticles();
        }

        if (frameGeneration$particleCount > 0 && frameGeneration$particleCount % 100 == 0) {
            FSR3ReactiveMaskScanner scanner = FSR3ReactiveMaskScanner.getInstance();
            if (scanner != null && scanner.isEnabled()) {
                scanner.setParticleCount(frameGeneration$particleCount);
            }
        }
    }

    @Unique
    private static void frameGeneration$markParticleRegion(int screenX, int screenY, int width, int height, float alpha) {
        if (!FSR3Manager.isFSR3EnabledStatic()) {
            return;
        }

        FSR3ReactiveMaskManager maskManager = FSR3ReactiveMaskManager.getInstance();
        if (maskManager != null && maskManager.isInitialized()) {
            float maskValue = alpha < 0.9f ? 1.0f : 0.5f;
            maskManager.markRegion(screenX, screenY, width, height, maskValue);
        }
    }

    @Unique
    private static boolean frameGeneration$isInParticleRender() {
        return frameGeneration$inParticleRender;
    }

    @Unique
    private static int frameGeneration$getParticleCount() {
        return frameGeneration$particleCount;
    }
}
