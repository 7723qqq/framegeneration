package com.framegeneration.config;

import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import net.minecraft.client.Minecraft;
import net.minecraft.client.gui.components.Button;
import net.minecraft.client.gui.screens.Screen;
import net.minecraft.network.chat.Component;
import net.minecraftforge.api.distmarker.Dist;
import net.minecraftforge.api.distmarker.OnlyIn;
import net.minecraftforge.client.event.ScreenEvent;
import net.minecraftforge.eventbus.api.SubscribeEvent;
import net.minecraftforge.fml.common.Mod;

/**
 * @brief VideoSettingsIntegration - integration for framegeneration
 * @details Provides functionality for the VideoSettingsIntegration module.
 */
@Mod.EventBusSubscriber(value = Dist.CLIENT)
@OnlyIn(Dist.CLIENT)
public class VideoSettingsIntegration {

    private static final Logger LOGGER = LogManager.getLogger("FSR3/VideoSettingsIntegration");

    @SubscribeEvent
    public static void onScreenInit(ScreenEvent.Init event) {
        Screen screen = event.getScreen();
        if (screen.getClass().getName().contains("VideoSettingsScreen")) {
            try {
                int buttonX = 10;
                int screenHeight = getScreenHeight(screen);
                int buttonY = screenHeight - 30;

                Object button = createFSR3Button(screen, buttonX, buttonY);
                if (button != null) {
                    event.addListener((net.minecraft.client.gui.components.AbstractWidget) button);
                }
            } catch (Exception e) {
                LOGGER.error("Failed to add FSR3 button to VideoSettingsScreen: {} - {}",
                    e.getClass().getName(), e.getMessage(), e);
            }
        }
    }

    private static int getScreenHeight(Screen screen) {
        return Minecraft.getInstance().getWindow().getGuiScaledHeight();
    }

    private static Object createFSR3Button(Screen parentScreen, int x, int y) {
        try {
            Component buttonText = Component.literal("FSR3 Settings");
            return Button.builder(buttonText, btn ->
                Minecraft.getInstance().setScreen(new FSR3ConfigScreen(parentScreen))
            ).bounds(x, y, 150, 20).build();
        } catch (Exception e) {
            LOGGER.warn("Failed to create FSR3 button via primary method, trying fallback: {} - {}",
                e.getClass().getName(), e.getMessage());
            return createFSR3ButtonFallback(parentScreen, x, y);
        }
    }

    private static Object createFSR3ButtonFallback(Screen parentScreen, int x, int y) {
        try {
            Component buttonText = Component.literal("FSR3 Settings");
            java.lang.reflect.Constructor<?> ctor = FSR3ConfigScreen.class.getDeclaredConstructor(Screen.class);
            Screen configScreen = (Screen) ctor.newInstance(parentScreen);
            return Button.builder(buttonText, btn ->
                Minecraft.getInstance().setScreen(configScreen)
            ).bounds(x, y, 150, 20).build();
        } catch (Exception e) {
            LOGGER.error("Failed to create FSR3 button via fallback method: {} - {}",
                e.getClass().getName(), e.getMessage(), e);
        }
        return null;
    }
}
