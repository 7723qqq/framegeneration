package com.framegeneration.mixin;

import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Unique;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.fsr3.FSR3CameraJitter;
import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Manager;
import net.minecraft.client.Camera;
import net.minecraft.world.entity.Entity;
import net.minecraft.world.level.BlockGetter;

/**
 * @brief MixinCamera component for framegeneration
 * @details Provides functionality for the MixinCamera module.
 */
@Mixin(Camera.class)
public class MixinCamera {

    @Unique
    private static int frameGeneration$frameIndex = 0;

    @Unique
    private static boolean frameGeneration$jitterInitialized = false;

    @Unique
    private static int frameGeneration$lastRenderWidth = 0;

    @Unique
    private static int frameGeneration$lastRenderHeight = 0;

    @Inject(method = "setup", at = @At("RETURN"))
    private void frameGeneration$onCameraSetup(
            BlockGetter level,
            Entity entity,
            boolean detached,
            boolean mirrored,
            float partialTick,
            CallbackInfo ci) {

        if (!FSR3Config.isFSR3Enabled()) {
            return;
        }

        try {
            int renderWidth = FSR3Manager.getRenderWidthStatic();
            int renderHeight = FSR3Manager.getRenderHeightStatic();

            if (renderWidth <= 0 || renderHeight <= 0) {
                return;
            }

            if (!frameGeneration$jitterInitialized ||
                frameGeneration$lastRenderWidth != renderWidth ||
                frameGeneration$lastRenderHeight != renderHeight) {

                FSR3CameraJitter jitter = FSR3CameraJitter.getInstance();
                if (jitter != null) {
                    jitter.initialize(renderWidth, renderHeight);
                    frameGeneration$jitterInitialized = true;
                }
                frameGeneration$lastRenderWidth = renderWidth;
                frameGeneration$lastRenderHeight = renderHeight;
            }

            frameGeneration$applyJitter();

        } catch (Exception e) {
            FSR3Logger.error("Camera jitter setup failed", e);
        }
    }

    @Unique
    private static void frameGeneration$applyJitter() {
        FSR3CameraJitter.updateJitter(frameGeneration$frameIndex);
        frameGeneration$frameIndex++;
    }

    @Unique
    private static float frameGeneration$getJitterX() {
        return FSR3CameraJitter.getJitterX();
    }

    @Unique
    private static float frameGeneration$getJitterY() {
        return FSR3CameraJitter.getJitterY();
    }

    @Unique
    private static void frameGeneration$resetJitter() {
        frameGeneration$frameIndex = 0;
        FSR3CameraJitter.updateJitter(0);
    }

    @Unique
    private static int frameGeneration$getFrameIndex() {
        return frameGeneration$frameIndex;
    }
}
