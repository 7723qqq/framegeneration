package com.framegeneration.mixin;

import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.gen.Accessor;
import com.mojang.blaze3d.pipeline.RenderTarget;

/**
 * Accessor interface for RenderTarget fields.
 * Replaces reflection-based field access for performance and reliability.
 */
@Mixin(RenderTarget.class)
public interface RenderTargetAccessor {

    @Accessor("width")
    int getWidth();

    @Accessor("height")
    int getHeight();

    @Accessor("frameBufferId")
    int getFrameBufferId();
}