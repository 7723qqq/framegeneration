package com.framegeneration.mixin;

import org.joml.Matrix4f;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Unique;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;
import com.framegeneration.fsr3.FSR3DataCollector;
import com.framegeneration.fsr3.FSR3Manager;
import com.framegeneration.fsr3.reactive.FSR3ReactiveMaskManager;
import com.framegeneration.fsr3.reactive.FSR3ReactiveMaskRenderer;
import com.framegeneration.fsr3.reactive.FSR3ReactiveMaskScanner;
import net.minecraft.client.Minecraft;
import net.minecraft.client.renderer.LevelRenderer;

/**
 * @brief MixinLevelRenderer component for framegeneration
 * @details Provides functionality for the MixinLevelRenderer module.
 */
@Mixin(LevelRenderer.class)
public class MixinLevelRenderer {

    @Unique
    private static boolean frameGeneration$maskInitialized = false;

    @Inject(method = "renderLevel", at = @At("HEAD"))
    private void frameGeneration$onRenderLevelStart(
        com.mojang.blaze3d.vertex.PoseStack poseStack,
        float partialTick,
        long finishNanoTime,
        boolean renderBlockOutline,
        net.minecraft.client.Camera camera,
        net.minecraft.client.renderer.GameRenderer gameRenderer,
        net.minecraft.client.renderer.LightTexture lightTexture,
        Matrix4f projectionMatrix,
        CallbackInfo ci
    ) {
        if (!FSR3Manager.isFSR3EnabledStatic()) {
            return;
        }

        FSR3DataCollector dataCollector = FSR3DataCollector.getInstance();
        if (dataCollector != null) {
            dataCollector.beginFrame();
            dataCollector.collectTransparentBlocks();
        }
        FSR3Manager.setRenderStateStatic(true);

        FSR3ReactiveMaskRenderer maskRenderer = FSR3ReactiveMaskRenderer.getInstance();
        if (maskRenderer != null) {
            if (!frameGeneration$maskInitialized) {
                int renderWidth = FSR3Manager.getRenderWidthStatic();
                int renderHeight = FSR3Manager.getRenderHeightStatic();

                if (renderWidth <= 0 || renderHeight <= 0) {
                    renderWidth = Minecraft.getInstance().getWindow().getWidth();
                    renderHeight = Minecraft.getInstance().getWindow().getHeight();
                }

                maskRenderer.initialize(renderWidth, renderHeight);
                if (maskRenderer.isInitialized()) {
                    frameGeneration$maskInitialized = true;
                }
            }

            Matrix4f viewMatrix = poseStack.last().pose();
            Matrix4f viewProj = new Matrix4f(projectionMatrix);
            viewProj.mul(viewMatrix);

            maskRenderer.setViewProjectionMatrix(viewProj);
            maskRenderer.beginFrame();
        }

        FSR3ReactiveMaskScanner scanner = FSR3ReactiveMaskScanner.getInstance();
        if (scanner != null) {
            Matrix4f viewMatrix = poseStack.last().pose();
            Matrix4f viewProj = new Matrix4f(projectionMatrix);
            viewProj.mul(viewMatrix);
            scanner.setViewProjectionMatrix(viewProj);
        }
    }

    @Inject(method = "renderLevel", at = @At("RETURN"))
    private void frameGeneration$onRenderLevelEnd(
        com.mojang.blaze3d.vertex.PoseStack poseStack,
        float partialTick,
        long finishNanoTime,
        boolean renderBlockOutline,
        net.minecraft.client.Camera camera,
        net.minecraft.client.renderer.GameRenderer gameRenderer,
        net.minecraft.client.renderer.LightTexture lightTexture,
        Matrix4f projectionMatrix,
        CallbackInfo ci
    ) {
        if (!FSR3Manager.isFSR3EnabledStatic()) {
            return;
        }

        FSR3DataCollector dataCollector = FSR3DataCollector.getInstance();
        if (dataCollector != null) {
            dataCollector.endFrame();
        }
        FSR3Manager.setRenderStateStatic(false);

        FSR3ReactiveMaskRenderer maskRenderer = FSR3ReactiveMaskRenderer.getInstance();
        if (maskRenderer != null && maskRenderer.isInitialized()) {
            maskRenderer.endFrame();
        }
    }

    @Inject(method = "renderSky", at = @At("HEAD"))
    private void frameGeneration$onRenderSkyStart(
        com.mojang.blaze3d.vertex.PoseStack poseStack,
        Matrix4f projectionMatrix,
        float partialTick,
        net.minecraft.client.Camera camera,
        boolean bl,
        Runnable runnable,
        CallbackInfo ci
    ) {
        if (!FSR3Manager.isFSR3EnabledStatic()) {
            return;
        }
        FSR3Manager.setSkyRenderingStatic(true);
    }

    @Inject(method = "renderSky", at = @At("RETURN"))
    private void frameGeneration$onRenderSkyEnd(
        com.mojang.blaze3d.vertex.PoseStack poseStack,
        Matrix4f projectionMatrix,
        float partialTick,
        net.minecraft.client.Camera camera,
        boolean bl,
        Runnable runnable,
        CallbackInfo ci
    ) {
        if (!FSR3Manager.isFSR3EnabledStatic()) {
            return;
        }
        FSR3Manager.setSkyRenderingStatic(false);
    }

    @Inject(method = "renderClouds", at = @At("HEAD"))
    private void frameGeneration$onRenderCloudsStart(
        com.mojang.blaze3d.vertex.PoseStack poseStack,
        Matrix4f projectionMatrix,
        float partialTick,
        double cameraX,
        double cameraY,
        double cameraZ,
        CallbackInfo ci
    ) {
        if (!FSR3Manager.isFSR3EnabledStatic()) {
            return;
        }
        FSR3Manager.setCloudRenderingStatic(true);
    }

    @Inject(method = "renderClouds", at = @At("RETURN"))
    private void frameGeneration$onRenderCloudsEnd(
        com.mojang.blaze3d.vertex.PoseStack poseStack,
        Matrix4f projectionMatrix,
        float partialTick,
        double cameraX,
        double cameraY,
        double cameraZ,
        CallbackInfo ci
    ) {
        if (!FSR3Manager.isFSR3EnabledStatic()) {
            return;
        }
        FSR3Manager.setCloudRenderingStatic(false);
    }

    @Unique
    private static void frameGeneration$resetMaskInitialized() {
        frameGeneration$maskInitialized = false;
    }
}
