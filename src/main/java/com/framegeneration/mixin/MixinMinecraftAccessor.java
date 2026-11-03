package com.framegeneration.mixin;

import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.gen.Accessor;
import net.minecraft.client.Minecraft;
import com.mojang.blaze3d.platform.Window;

/**
 * Accessor interface for Minecraft client fields.
 *
 * ✅ P0-05: Replaces reflection in MixinGameRenderer
 */
@Mixin(Minecraft.class)
public interface MixinMinecraftAccessor {

    /**
     * Get the Minecraft singleton instance.
     * @return Minecraft instance
     */
    @Accessor("instance")
    static Minecraft getInstance() {
        throw new AssertionError("Should be overridden by Mixin");
    }

    /**
     * Get the Window instance from Minecraft.
     * @return Minecraft's Window instance
     */
    @Accessor("window")
    Window getWindow();
}
