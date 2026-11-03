package com.framegeneration.mixin;

import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.gen.Accessor;
import org.spongepowered.asm.mixin.gen.Invoker;
import com.mojang.blaze3d.platform.Window;

/**
 * @brief MixinWindowAccessor component for framegeneration
 * @details Provides functionality for the MixinWindowAccessor module.
 */
@Mixin(Window.class)
public interface MixinWindowAccessor {

    @Accessor("width")
    int getWidth();

    @Accessor("height")
    int getHeight();

    @Accessor("guiScale")
    double getGuiScale();

    @Accessor("framerateLimit")
    int getFramerateLimit();

    @Invoker("setTitle")
    void invokeSetTitle(String title);

    @Accessor("x")
    int getX();

    @Accessor("y")
    int getY();

    @Accessor("fullscreen")
    boolean isFullscreen();
}
