package com.framegeneration.mixin;

import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.fsr3.FSR3Manager;
import com.framegeneration.fsr3.reactive.FSR3ReactiveMaskManager;
import net.minecraft.client.renderer.entity.EntityRenderer;
import net.minecraft.world.entity.Entity;

/**
 * Mixin for EntityRenderer to support reactive mask generation.
 * Marks entities that require special handling in FSR3 frame generation
 * (e.g., transparent/particle entities that cause ghosting artifacts).
 */
@Mixin(EntityRenderer.class)
public abstract class MixinEntityRenderer<T extends Entity> {

    /**
     * Inject before entity rendering to notify the reactive mask system.
     * This allows the reactive mask to mark pixels affected by entity rendering
     * as requiring reactive treatment, preventing ghosting in FSR3 upscaling.
     */
    @Inject(method = "render", at = @At("HEAD"))
    private void frameGeneration$onRenderEntityHead(CallbackInfo ci) {
        if (!FSR3Config.isEnabled() || !FSR3Config.isReactiveMaskEnabled()) {
            return;
        }

        FSR3ReactiveMaskManager maskManager = FSR3ReactiveMaskManager.getInstance();
        if (maskManager != null && maskManager.isInitialized()) {
            maskManager.notifyEntityRenderStart();
        }
    }

    /**
     * Inject after entity rendering to restore reactive mask state.
     */
    @Inject(method = "render", at = @At("TAIL"))
    private void frameGeneration$onRenderEntityTail(CallbackInfo ci) {
        if (!FSR3Config.isEnabled() || !FSR3Config.isReactiveMaskEnabled()) {
            return;
        }

        FSR3ReactiveMaskManager maskManager = FSR3ReactiveMaskManager.getInstance();
        if (maskManager != null && maskManager.isInitialized()) {
            maskManager.notifyEntityRenderEnd();
        }
    }
}
