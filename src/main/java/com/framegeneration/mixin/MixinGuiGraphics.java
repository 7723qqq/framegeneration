package com.framegeneration.mixin;

import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.Unique;
import org.spongepowered.asm.mixin.injection.At;
import com.llamalad7.mixinextras.injector.wrapoperation.Operation;
import com.llamalad7.mixinextras.injector.wrapoperation.WrapOperation;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.fsr3.FSR3UISeparation;
import net.minecraft.client.gui.GuiGraphics;

/**
 * Mixin for GuiGraphics to support UI separation in FSR3.
 * When UI separation is enabled, GUI/HUD rendering is captured separately
 * and composited after FSR3 upscaling to prevent UI ghosting artifacts.
 */
@Mixin(GuiGraphics.class)
public abstract class MixinGuiGraphics {

    @Unique
    private static final ThreadLocal<Integer> FRAMEGENERATION$DRAW_DEPTH = ThreadLocal.withInitial(() -> 0);

    /**
     * Wraps the actual managed draw so exceptional exits restore the UI framebuffer.
     * Only the outermost nested draw owns capture; the depth is restored in finally.
     */
    @WrapOperation(method = "drawManaged", at = @At(value = "INVOKE", target = "Ljava/lang/Runnable;run()V"))
    private void frameGeneration$wrapDrawManaged(Runnable runnable, Operation<Void> original) {
        int depth = FRAMEGENERATION$DRAW_DEPTH.get();
        FSR3UISeparation captureOwner = null;
        try {
            if (depth == 0 && FSR3Config.isEnabled() && FSR3Config.isUISeparationEnabled()) {
                FSR3UISeparation uiSep = FSR3UISeparation.getInstance();
                if (uiSep != null && uiSep.isInitialized()) {
                    captureOwner = uiSep;
                    uiSep.beginUISeparation();
                }
            }
            FRAMEGENERATION$DRAW_DEPTH.set(depth + 1);
            original.call(runnable);
        } finally {
            if (depth == 0) {
                FRAMEGENERATION$DRAW_DEPTH.remove();
            } else {
                FRAMEGENERATION$DRAW_DEPTH.set(depth);
            }
            if (captureOwner != null) {
                captureOwner.endUISeparation();
            }
        }
    }
}
