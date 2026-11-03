package com.framegeneration.input;

import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Manager;
import net.minecraft.client.Minecraft;
import net.minecraftforge.api.distmarker.Dist;
import net.minecraftforge.client.event.InputEvent;
import net.minecraftforge.client.event.ViewportEvent;
import net.minecraftforge.eventbus.api.SubscribeEvent;
import net.minecraftforge.fml.common.Mod;

/**
 * @brief FSRInputHandler - handler for framegeneration
 * @details Provides functionality for the FSRInputHandler module.
 */
@Mod.EventBusSubscriber(modid = FSR3Constants.MOD_ID, bus = Mod.EventBusSubscriber.Bus.FORGE, value = Dist.CLIENT)
public class FSRInputHandler {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/FSRInputHandler");
    private static boolean isShiftHeld = false;

    private static FSR3Manager cachedManager = null;

    private static float lastFovMultiplier = 1.0F;
    private static FSR3Config.FSR3Quality lastFsrQuality = null;

    @SubscribeEvent
    public static void onKeyInput(InputEvent.Key event) {
        Minecraft mc = Minecraft.getInstance();
        if (mc == null || mc.player == null) return;

        try {
            isShiftHeld = mc.options.keyShift.isDown();
        } catch (Exception e) {
            LOGGER.debug("Failed to get shift key state: {}", e.getMessage());
        }
    }

    @SubscribeEvent
    public static void onFOVUpdate(ViewportEvent.ComputeFov event) {
        if (!isShiftHeld) return;

        Minecraft mc = Minecraft.getInstance();
        if (mc == null || mc.player == null) return;

        if (cachedManager == null) {
            cachedManager = FSR3Manager.getInstance();
        }

        float fovMultiplier = getCachedFOVMultiplier();

        if (fovMultiplier != 1.0F) {
            event.setFOV(event.getFOV() * fovMultiplier);
        }
    }

    private static float getCachedFOVMultiplier() {
        if (cachedManager == null) {
            cachedManager = FSR3Manager.getInstance();
            if (cachedManager == null) {
                return 1.0F;
            }
        }
        if (cachedManager.isFSR3Enabled()) {
            FSR3Config.FSR3Quality quality = FSR3Config.getQuality();
            if (quality != lastFsrQuality) {
                lastFsrQuality = quality;
                lastFovMultiplier = getFSRFOVMultiplier(quality);
            }
            return lastFovMultiplier;
        }

        return 1.0F;
    }

    private static float getFSRFOVMultiplier(FSR3Config.FSR3Quality quality) {
        switch (quality) {
            case ULTRA_QUALITY:
                return 1.05F;
            case QUALITY:
                return 1.0F;
            case BALANCED:
                return 0.95F;
            case PERFORMANCE:
                return 0.9F;
            default:
                return 1.0F;
        }
    }
}