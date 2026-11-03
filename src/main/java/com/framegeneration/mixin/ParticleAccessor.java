package com.framegeneration.mixin;

import org.spongepowered.asm.mixin.Mixin;
import org.spongepowered.asm.mixin.gen.Accessor;
import net.minecraft.client.particle.Particle;

/**
 * @brief ParticleAccessor component for framegeneration
 * @details Provides functionality for the ParticleAccessor module.
 */
@Mixin(Particle.class)
public interface ParticleAccessor {

    @Accessor("x")
    double getX();

    @Accessor("y")
    double getY();

    @Accessor("z")
    double getZ();

    @Accessor("xd")
    double getXd();

    @Accessor("yd")
    double getYd();

    @Accessor("zd")
    double getZd();
}
