package com.framegeneration.mixin;

import org.joml.Matrix4f;
import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.gen.Invoker;
import net.minecraft.client.renderer.GameRenderer;

/**
 * Accessor interface for GameRenderer fields.
 * Replaces reflection-based field access for better performance and reliability.
 */
@Mixin(GameRenderer.class)
public interface GameRendererAccessor {

    @Invoker("getProjectionMatrix")
    Matrix4f framegeneration$getProjectionMatrix(double partialTicks);
}
