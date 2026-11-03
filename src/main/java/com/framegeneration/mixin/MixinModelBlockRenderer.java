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
import com.mojang.blaze3d.vertex.VertexConsumer;
import net.minecraft.client.renderer.RenderType;
import net.minecraft.client.renderer.block.BlockRenderDispatcher;
import net.minecraft.client.renderer.block.ModelBlockRenderer;
import net.minecraft.client.resources.model.BakedModel;
import net.minecraft.core.BlockPos;
import net.minecraft.util.RandomSource;
import net.minecraft.world.level.BlockAndTintGetter;
import net.minecraft.world.level.block.state.BlockState;

/**
 * @brief MixinModelBlockRenderer component for framegeneration
 * @details Provides functionality for the MixinModelBlockRenderer module.
 */
@Mixin(ModelBlockRenderer.class)
public class MixinModelBlockRenderer {

    @Unique
    private static final float frameGeneration$transparencyThreshold = 0.95f;

    @Unique
    private static int frameGeneration$transparentBlockCount = 0;

    @Unique
    private static boolean frameGeneration$isRenderingTransparent = false;

    @Inject(
        method = "tesselateBlock",
        at = @At("HEAD")
    )
    private void frameGeneration$onTesselateBlockStart(
            BlockAndTintGetter level,
            BakedModel model,
            BlockState state,
            BlockPos pos,
            PoseStack poseStack,
            VertexConsumer consumer,
            boolean checkSides,
            RandomSource random,
            long seed,
            int packedOverlay,
            CallbackInfo ci) {

        if (!FSR3Manager.isFSR3EnabledStatic()) {
            return;
        }

        if (isTransparentBlock(state)) {
            frameGeneration$isRenderingTransparent = true;
            frameGeneration$transparentBlockCount++;

            FSR3ReactiveMaskScanner scanner = FSR3ReactiveMaskScanner.getInstance();
            if (scanner != null && scanner.isEnabled()) {
                String blockType = state.getBlock().getClass().getSimpleName();
                float alpha = getBlockAlpha(state);

                scanner.registerTransparentBlock(pos.getX(), pos.getY(), pos.getZ(), blockType, alpha);
            }

            FSR3ReactiveMaskManager maskManager = FSR3ReactiveMaskManager.getInstance();
            if (maskManager != null && maskManager.isInitialized() && !maskManager.isRenderingTransparent()) {
                maskManager.beginRenderingTransparent();
            }
        }
    }

    @Inject(
        method = "tesselateBlock",
        at = @At("RETURN")
    )
    private void frameGeneration$onTesselateBlockEnd(
            BlockAndTintGetter level,
            BakedModel model,
            BlockState state,
            BlockPos pos,
            PoseStack poseStack,
            VertexConsumer consumer,
            boolean checkSides,
            RandomSource random,
            long seed,
            int packedOverlay,
            CallbackInfo ci) {

        if (!FSR3Manager.isFSR3EnabledStatic()) {
            return;
        }

        if (frameGeneration$isRenderingTransparent && isTransparentBlock(state)) {
            frameGeneration$isRenderingTransparent = false;

            FSR3ReactiveMaskManager maskManager = FSR3ReactiveMaskManager.getInstance();
            if (maskManager != null && maskManager.isInitialized() && maskManager.isRenderingTransparent()) {
                maskManager.endRenderingTransparent();
            }
        }
    }

    @Unique
    private boolean isTransparentBlock(BlockState state) {
        if (state == null) {
            return false;
        }

        if (!state.canOcclude()) {
            return true;
        }

        String blockName = state.getBlock().getClass().getSimpleName().toLowerCase();

        if (blockName.contains("glass") || blockName.contains("window")) {
            return true;
        }
        if (blockName.contains("leave") || blockName.contains("leaves")) {
            return true;
        }
        if (blockName.contains("water") || blockName.contains("lava")) {
            return true;
        }
        if (blockName.contains("ice") || blockName.contains("snow")) {
            return true;
        }
        if (blockName.contains("slime") || blockName.contains("honey")) {
            return true;
        }
        if (blockName.contains("sapling") || blockName.contains("mushroom")) {
            return true;
        }
        if (blockName.contains("torch") || blockName.contains("lantern")) {
            return true;
        }
        if (blockName.contains("door") || blockName.contains("trapdoor")) {
            return true;
        }
        if (blockName.contains("fence") || blockName.contains("bars")) {
            return true;
        }
        if (blockName.contains("chain") || blockName.contains("rope")) {
            return true;
        }
        if (blockName.contains("cobweb") || blockName.contains("vine")) {
            return true;
        }
        if (blockName.contains("crop") || blockName.contains("stem")) {
            return true;
        }

        return false;
    }

    @Unique
    private float getBlockAlpha(BlockState state) {
        if (state == null) {
            return 1.0f;
        }

        String blockName = state.getBlock().getClass().getSimpleName().toLowerCase();

        if (blockName.contains("glass") || blockName.contains("window")) {
            return 0.3f;
        }
        if (blockName.contains("water")) {
            return 0.65f;
        }
        if (blockName.contains("leave") || blockName.contains("leaves")) {
            return 0.5f;
        }
        if (blockName.contains("ice")) {
            return 0.8f;
        }

        return 1.0f;
    }

    @Unique
    private static int frameGeneration$getTransparentBlockCount() {
        return frameGeneration$transparentBlockCount;
    }

    @Unique
    private static void frameGeneration$resetTransparentBlockCount() {
        frameGeneration$transparentBlockCount = 0;
    }
}
