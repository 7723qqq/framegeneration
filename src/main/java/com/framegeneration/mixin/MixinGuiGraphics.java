package com.framegeneration.mixin;

import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.injection.At;
import org.spongepowered.asm.mixin.injection.Inject;
import org.spongepowered.asm.mixin.injection.callback.CallbackInfo;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.fsr3.FSR3Manager;
import com.framegeneration.fsr3.FSR3UISeparation;
import net.minecraft.client.gui.GuiGraphics;

/**
 * Mixin for GuiGraphics to support UI separation in FSR3.
 * When UI separation is enabled, GUI/HUD rendering is captured separately
 * and composited after FSR3 upscaling to prevent UI ghosting artifacts.
 */
@Mixin(GuiGraphics.class)
public abstract class MixinGuiGraphics {

    /**
     * Inject before GUI draw calls to redirect rendering to the UI separation buffer.
     * This captures the GUI layer into a separate render target so it can be
     * composited after FSR3 upscaling without ghosting.
     */
    @Inject(method = "drawManaged", at = @At("HEAD"))
    private void frameGeneration$onDrawManagedHead(Runnable runnable, CallbackInfo ci) {
        if (!FSR3Config.isEnabled() || !FSR3Config.isUISeparationEnabled()) {
            return;
        }

        FSR3UISeparation uiSep = FSR3UISeparation.getInstance();
        if (uiSep != null && uiSep.isInitialized()) {
            uiSep.beginUISeparation();
        }
    }

    /**
     * Inject after GUI draw calls to restore the main render target.
     */
    @Inject(method = "drawManaged", at = @At("TAIL"))
    private void frameGeneration$onDrawManagedTail(Runnable runnable, CallbackInfo ci) {
        if (!FSR3Config.isEnabled() || !FSR3Config.isUISeparationEnabled()) {
            return;
        }

        FSR3UISeparation uiSep = FSR3UISeparation.getInstance();
        if (uiSep != null && uiSep.isInitialized()) {
            uiSep.endUISeparation();
        }
    }
}
