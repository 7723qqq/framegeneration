package com.framegeneration.mixin;

import org.joml.Matrix4f;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Unique;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.fsr3.FSR3CameraJitter;
import com.framegeneration.fsr3.FSR3DataCollector;
import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Manager;
import com.framegeneration.fsr3.FSR3MotionVectorManager;
import com.framegeneration.fsr3.depth.FSR3DepthBuffer;
import com.framegeneration.fsr3.reactive.FSR3ReactiveMaskManager;
import com.framegeneration.fsr3.reactive.FSR3ReactiveMaskRenderer;
import com.framegeneration.fsr3.reactive.FSR3ReactiveMaskScanner;
import net.minecraft.client.Minecraft;
import net.minecraft.client.renderer.LevelRenderer;

/**
 * LevelRenderer hooks: per-frame reactive-mask collection and motion-vector capture.
 *
 * <p>Both concerns used to be injected separately (this class and the former
 * MixinMotionVectorGeneration), which put two independent HEAD/RETURN pairs on
 * the same target method. They are collected here in one pass so the frame
 * boundary is defined exactly once.</p>
 */
@Mixin(LevelRenderer.class)
public class MixinLevelRenderer {

    @Unique
    private static boolean frameGeneration$maskInitialized = false;

    @Unique
    private static boolean frameGeneration$motionVectorsInitialized = false;

    @Unique
    private static int frameGeneration$lastRenderWidth = 0;

    @Unique
    private static int frameGeneration$lastRenderHeight = 0;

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

        FSR3CameraJitter jitter = FSR3CameraJitter.getInstance();
        int frameId = com.framegeneration.fsr3.OptimizedGLVulkanFSR.getInstance().getCurrentFrameId();
        FSR3CameraJitter.FrameSnapshot frameSnapshot = FSR3CameraJitter.captureFrameSnapshot(
            frameId, projectionMatrix,
            camera.getPosition().x, camera.getPosition().y, camera.getPosition().z,
            camera.getUpVector(), new org.joml.Vector3f(camera.getLeftVector()).negate(),
            camera.getLookVector(), Minecraft.getInstance().level);

        Matrix4f jitteredProjection = FSR3CameraJitter.applyJitterToProjection(
            frameSnapshot.unjitteredProjection(), jitter.getRenderWidth(), jitter.getRenderHeight());
        projectionMatrix.set(jitteredProjection);
        // RenderSystem copied the matrix before LevelRenderer was entered, so
        // updating only the argument would leave the actual MC projection unjittered.
        gameRenderer.resetProjectionMatrix(jitteredProjection);

        frameGeneration$beginReactiveMaskFrame(poseStack, projectionMatrix);

        if (FSR3Config.isFSR3Enabled()) {
            frameGeneration$beginMotionVectorFrame(camera, frameSnapshot);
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

        if (FSR3Config.isFSR3Enabled()) {
            frameGeneration$endMotionVectorFrame();
        }
    }

    @Unique
    private void frameGeneration$beginReactiveMaskFrame(
            com.mojang.blaze3d.vertex.PoseStack poseStack, Matrix4f projectionMatrix) {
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

    @Unique
    private void frameGeneration$beginMotionVectorFrame(
            net.minecraft.client.Camera camera, FSR3CameraJitter.FrameSnapshot frameSnapshot) {
        if (camera == null || frameSnapshot == null || !frameSnapshot.camera().valid()) {
            return;
        }
        Matrix4f projectionMatrix = frameSnapshot.unjitteredProjection();

        try {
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

                motionManager.setJitterOffset(frameSnapshot.jitterX(), frameSnapshot.jitterY());

                FSR3DepthBuffer depthBuffer = FSR3DepthBuffer.getInstance();
                if (depthBuffer != null) {
                    motionManager.setDepthTexture(
                        com.framegeneration.fsr3.OptimizedGLVulkanFSR.getInstance().getDepthTexture());
                    motionManager.setDepthConfiguration(
                        depthBuffer.isDepthInverted(),
                        depthBuffer.isDepthInfinite(),
                        frameSnapshot.camera().nearPlane(),
                        frameSnapshot.camera().farPlane()
                    );
                }
            }
        } catch (Exception e) {
            FSR3Logger.error("Motion vector frame start failed", e);
        }
    }

    @Unique
    private void frameGeneration$endMotionVectorFrame() {
        try {
            FSR3MotionVectorManager motionManager = FSR3MotionVectorManager.getInstance();
            if (motionManager != null && motionManager.isInitialized()) {
                motionManager.generateMotionVectors();
            }
        } catch (Exception e) {
            FSR3Logger.error("Motion vector generation failed", e);
            FSR3MotionVectorManager motionManager = FSR3MotionVectorManager.getInstance();
            if (motionManager != null) {
                motionManager.cleanup();
            }
            frameGeneration$motionVectorsInitialized = false;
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
