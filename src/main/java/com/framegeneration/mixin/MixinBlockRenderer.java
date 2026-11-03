package com.framegeneration.mixin;

import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Unique;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;
import com.framegeneration.fsr3.FSR3Manager;
import com.framegeneration.fsr3.reactive.FSR3ReactiveMaskManager;
import com.mojang.blaze3d.vertex.PoseStack;
import net.minecraft.client.renderer.block.BlockRenderDispatcher;
import net.minecraft.core.BlockPos;
import net.minecraft.world.level.Level;
import net.minecraft.world.level.block.state.BlockState;

/**
 * @brief MixinBlockRenderer component for framegeneration
 * @details Provides functionality for the MixinBlockRenderer module.
 */
@Mixin(BlockRenderDispatcher.class)
public class MixinBlockRenderer {

    @Unique
    private static boolean frameGeneration$inTransparentBlockRender = false;

    @Inject(method = "renderSingleBlock", at = @At("HEAD"))
    private void frameGeneration$onRenderBlockStart(
            BlockState state,
            PoseStack poseStack,
            net.minecraft.client.renderer.MultiBufferSource bufferSource,
            int packedLight,
            int packedOverlay,
            CallbackInfo ci) {

        if (!FSR3Manager.isFSR3EnabledStatic()) {
            return;
        }

        if (frameGeneration$isTransparentBlock(state)) {
            frameGeneration$inTransparentBlockRender = true;

            FSR3ReactiveMaskManager maskManager = FSR3ReactiveMaskManager.getInstance();
            if (maskManager != null && maskManager.isInitialized()) {
                maskManager.beginRenderingTransparent();
            }
        }
    }

    @Inject(method = "renderSingleBlock", at = @At("RETURN"))
    private void frameGeneration$onRenderBlockEnd(
            BlockState state,
            PoseStack poseStack,
            net.minecraft.client.renderer.MultiBufferSource bufferSource,
            int packedLight,
            int packedOverlay,
            CallbackInfo ci) {

        if (!FSR3Manager.isFSR3EnabledStatic()) {
            return;
        }

        if (frameGeneration$inTransparentBlockRender) {
            frameGeneration$inTransparentBlockRender = false;

            FSR3ReactiveMaskManager maskManager = FSR3ReactiveMaskManager.getInstance();
            if (maskManager != null && maskManager.isInitialized()) {
                maskManager.endRenderingTransparent();
            }
        }
    }

    @Unique
    private static boolean frameGeneration$isTransparentBlock(BlockState state) {
        if (state == null) {
            return false;
        }

        net.minecraft.world.level.block.Block block = state.getBlock();

        if (!state.canOcclude()) {
            return true;
        }

        if (block instanceof net.minecraft.world.level.block.StainedGlassBlock) {
            return true;
        }

        if (block instanceof net.minecraft.world.level.block.LeavesBlock) {
            return true;
        }

        if (block instanceof net.minecraft.world.level.block.IronBarsBlock) {
            return true;
        }

        if (block instanceof net.minecraft.world.level.block.GlassBlock) {
            return true;
        }

        if (block instanceof net.minecraft.world.level.block.BeaconBeamBlock) {
            return true;
        }

        if (block instanceof net.minecraft.world.level.block.HalfTransparentBlock) {
            return true;
        }

        if (block instanceof net.minecraft.world.level.block.SlimeBlock) {
            return true;
        }

        if (block instanceof net.minecraft.world.level.block.HoneyBlock) {
            return true;
        }

        if (block instanceof net.minecraft.world.level.block.TintedGlassBlock) {
            return true;
        }

        String blockName = block.getDescriptionId();
        if (blockName != null) {
            String lowerName = blockName.toLowerCase();
            if (lowerName.contains("glass") ||
                lowerName.contains("water") ||
                lowerName.contains("ice") ||
                lowerName.contains("leaves") ||
                lowerName.contains("slime") ||
                lowerName.contains("honey")) {
                return true;
            }
        }

        return !state.isSolid();
    }

    @Unique
    private static float frameGeneration$getBlockAlpha(BlockState state) {
        if (state == null) {
            return 1.0f;
        }

        net.minecraft.world.level.block.Block block = state.getBlock();

        if (block instanceof net.minecraft.world.level.block.LeavesBlock) {
            return 0.7f;
        }

        if (block instanceof net.minecraft.world.level.block.GlassBlock ||
            block instanceof net.minecraft.world.level.block.StainedGlassBlock ||
            block instanceof net.minecraft.world.level.block.TintedGlassBlock) {
            return 0.3f;
        }

        if (block instanceof net.minecraft.world.level.block.IronBarsBlock) {
            return 0.5f;
        }

        if (block instanceof net.minecraft.world.level.block.SlimeBlock ||
            block instanceof net.minecraft.world.level.block.HoneyBlock) {
            return 0.6f;
        }

        return state.isSolid() ? 1.0f : 0.8f;
    }

    @Unique
    private static void frameGeneration$markTransparentBlock(BlockPos pos, BlockState state) {
        if (!FSR3Manager.isFSR3EnabledStatic()) {
            return;
        }

        if (!frameGeneration$isTransparentBlock(state)) {
            return;
        }

        FSR3ReactiveMaskManager maskManager = FSR3ReactiveMaskManager.getInstance();
        if (maskManager != null && maskManager.isInitialized()) {
            float alpha = frameGeneration$getBlockAlpha(state);
            maskManager.detectAndMarkTransparentBlocks(pos.getX(), pos.getY(), pos.getZ(), alpha);
        }
    }

    @Unique
    private static boolean frameGeneration$isInTransparentBlockRender() {
        return frameGeneration$inTransparentBlockRender;
    }
}
