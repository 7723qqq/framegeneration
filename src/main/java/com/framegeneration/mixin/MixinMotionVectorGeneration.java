package com.framegeneration.mixin;

import org.joml.Matrix4f;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Unique;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.fsr3.FSR3CameraJitter;
import com.framegeneration.fsr3.depth.FSR3DepthBuffer;
import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Manager;
import com.framegeneration.fsr3.FSR3MotionVectorManager;
import com.mojang.blaze3d.vertex.PoseStack;
import net.minecraft.client.Minecraft;
import net.minecraft.client.renderer.LevelRenderer;

/**
 * @brief MixinMotionVectorGeneration component for framegeneration
 * @details Provides functionality for the MixinMotionVectorGeneration module.
 */
@Mixin(LevelRenderer.class)
public class MixinMotionVectorGeneration {

    @Unique
    private static boolean frameGeneration$motionVectorsInitialized = false;

    @Unique
    private static int frameGeneration$lastRenderWidth = 0;

    @Unique
    private static int frameGeneration$lastRenderHeight = 0;

    @Unique
    private static long frameGeneration$lastFrameTime = 0;

    @Unique
    private static Minecraft frameGeneration$getMinecraft() {
        return Minecraft.getInstance();
    }

    @Inject(method = "renderLevel", at = @At("HEAD"))
    private void frameGeneration$onRenderLevelStart(
        PoseStack poseStack,
        float partialTick,
        long finishNanoTime,
        boolean renderBlockOutline,
        net.minecraft.client.Camera camera,
        net.minecraft.client.renderer.GameRenderer gameRenderer,
        net.minecraft.client.renderer.LightTexture lightTexture,
        Matrix4f projectionMatrix,
        CallbackInfo ci
    ) {
        if (!FSR3Config.isFSR3Enabled()) {
            return;
        }

        try {
            Minecraft mc = frameGeneration$getMinecraft();
            if (mc == null) {
                return;
            }

            int renderWidth = FSR3Manager.getRenderWidthStatic();
            int renderHeight = FSR3Manager.getRenderHeightStatic();

            if (renderWidth <= 0 || renderHeight <= 0) {
                renderWidth = Minecraft.getInstance().getWindow().getWidth();
                renderHeight = Minecraft.getInstance().getWindow().getHeight();
            }

            if (!frameGeneration$motionVectorsInitialized ||
                frameGeneration$lastRenderWidth != renderWidth ||
                frameGeneration$lastRenderHeight != renderHeight) {

                FSR3MotionVectorManager motionManager = FSR3MotionVectorManager.getInstance();
                if (motionManager != null) {
                    motionManager.initialize();
                }
                frameGeneration$motionVectorsInitialized = true;
                frameGeneration$lastRenderWidth = renderWidth;
                frameGeneration$lastRenderHeight = renderHeight;
            }

            if (camera != null && projectionMatrix != null) {
                frameGeneration$beginMotionVectorFrame(camera, projectionMatrix, partialTick);
            }

        } catch (Exception e) {
            FSR3Logger.error("Motion vector frame start failed", e);
        }
    }

    @Inject(method = "renderLevel", at = @At("RETURN"))
    private void frameGeneration$onRenderLevelEnd(
        PoseStack poseStack,
        float partialTick,
        long finishNanoTime,
        boolean renderBlockOutline,
        net.minecraft.client.Camera camera,
        net.minecraft.client.renderer.GameRenderer gameRenderer,
        net.minecraft.client.renderer.LightTexture lightTexture,
        Matrix4f projectionMatrix,
        CallbackInfo ci
    ) {
        if (!FSR3Config.isFSR3Enabled()) {
            return;
        }

        try {
            FSR3MotionVectorManager motionManager = FSR3MotionVectorManager.getInstance();
            if (motionManager != null && motionManager.isInitialized()) {
                motionManager.generateMotionVectors();
            }

        } catch (Exception e) {
            FSR3Logger.error("Motion vector generation failed", e);
            frameGeneration$cleanupMotionVectors();
        }
    }

    @Unique
    private void frameGeneration$beginMotionVectorFrame(
            net.minecraft.client.Camera camera, Matrix4f projectionMatrix, float partialTick) {

        Matrix4f viewMatrix = new Matrix4f();
        viewMatrix.setLookAt(
            (float)camera.getPosition().x,
            (float)camera.getPosition().y,
            (float)camera.getPosition().z,
            (float)(camera.getPosition().x + camera.getLookVector().x),
            (float)(camera.getPosition().y + camera.getLookVector().y),
            (float)(camera.getPosition().z + camera.getLookVector().z),
            camera.getUpVector().x,
            camera.getUpVector().y,
            camera.getUpVector().z
        );

        FSR3MotionVectorManager motionManager = FSR3MotionVectorManager.getInstance();
        if (motionManager != null) {
            motionManager.beginFrame(viewMatrix, projectionMatrix);

            FSR3CameraJitter jitter = FSR3CameraJitter.getInstance();
            if (jitter != null) {
                motionManager.setJitterOffset(jitter.getCurrentJitterX(), jitter.getCurrentJitterY());
            }

            FSR3DepthBuffer depthBuffer = FSR3DepthBuffer.getInstance();
            if (depthBuffer != null) {
                motionManager.setDepthTexture(depthBuffer.getDepthTexture());
                motionManager.setDepthConfiguration(
                    depthBuffer.isDepthInverted(),
                    depthBuffer.isDepthInfinite(),
                    depthBuffer.getNearPlane(),
                    depthBuffer.getFarPlane()
                );
            }
        }
    }

    @Unique
    private void frameGeneration$cleanupMotionVectors() {
        FSR3MotionVectorManager motionManager = FSR3MotionVectorManager.getInstance();
        if (motionManager != null) {
            motionManager.cleanup();
        }
        frameGeneration$motionVectorsInitialized = false;
    }
}
