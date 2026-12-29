package com.framegeneration.mixin;

import com.framegeneration.fsr3.FSR3CameraJitter;
import com.framegeneration.fsr3.OptimizedFSRRenderLoop;
import com.mojang.blaze3d.platform.GlStateManager;
import org.lwjgl.opengl.GL11;
import org.lwjgl.opengl.GL14;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;

/** Applies the current frame's FSR mip bias whenever the engine binds a scene texture. */
@Mixin(GlStateManager.class)
public final class MixinGlStateManager {
    private MixinGlStateManager() {
    }

    @Inject(method = "_bindTexture", at = @At("RETURN"))
    private static void frameGeneration$applyMipBias(int texture, CallbackInfo ci) {
        if (texture <= 0 || !OptimizedFSRRenderLoop.isFrameProcessing()) {
            return;
        }
        float mipBias = FSR3CameraJitter.getCurrentMipBias();
        if (mipBias != 0.0f) {
            GL11.glTexParameterf(GL11.GL_TEXTURE_2D, GL14.GL_TEXTURE_LOD_BIAS, mipBias);
        }
    }
}
