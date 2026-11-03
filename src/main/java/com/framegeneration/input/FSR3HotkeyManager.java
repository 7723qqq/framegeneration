package com.framegeneration.input;

import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import org.lwjgl.glfw.GLFW;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Manager;
import com.framegeneration.hud.FSR3PerformanceHUD;
import com.framegeneration.render.FSRRenderer;
import com.mojang.blaze3d.platform.InputConstants;
import net.minecraft.client.KeyMapping;
import net.minecraft.client.Minecraft;
import net.minecraftforge.client.event.RegisterKeyMappingsEvent;


/**
 * @brief FSR3HotkeyManager - manager for framegeneration
 * @details Provides functionality for the FSR3HotkeyManager module.
 */
public class FSR3HotkeyManager {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/FSR3HotkeyManager");

    private static final String KEY_CATEGORY_FSR3 = "key.categories.fsr3";

    private static KeyMapping keyPresetPerformance;
    private static KeyMapping keyPresetBalanced;
    private static KeyMapping keyPresetQuality;
    private static KeyMapping keyPresetUltraQuality;

    private static KeyMapping keyToggleHUD;
    private static KeyMapping keyToggleFSR3;
    private static KeyMapping keyCompareMode;

    private static Runnable onPresetPerformance;
    private static Runnable onPresetBalanced;
    private static Runnable onPresetQuality;
    private static Runnable onPresetUltraQuality;
    private static Runnable onToggleHUD;
    private static Runnable onToggleFSR3;
    private static Runnable onCompareMode;

    public static void registerKeyMappings(RegisterKeyMappingsEvent event) {
        keyPresetPerformance = new KeyMapping(
            "key.fsr3.preset.performance",
            InputConstants.Type.KEYSYM,
            GLFW.GLFW_KEY_F1,
            KEY_CATEGORY_FSR3
        );

        keyPresetBalanced = new KeyMapping(
            "key.fsr3.preset.balanced",
            InputConstants.Type.KEYSYM,
            GLFW.GLFW_KEY_F2,
            KEY_CATEGORY_FSR3
        );

        keyPresetQuality = new KeyMapping(
            "key.fsr3.preset.quality",
            InputConstants.Type.KEYSYM,
            GLFW.GLFW_KEY_F3,
            KEY_CATEGORY_FSR3
        );

        keyPresetUltraQuality = new KeyMapping(
            "key.fsr3.preset.ultra_quality",
            InputConstants.Type.KEYSYM,
            GLFW.GLFW_KEY_F4,
            KEY_CATEGORY_FSR3
        );

        keyToggleHUD = new KeyMapping(
            "key.fsr3.toggle_hud",
            InputConstants.Type.KEYSYM,
            GLFW.GLFW_KEY_F5,
            KEY_CATEGORY_FSR3
        );

        keyToggleFSR3 = new KeyMapping(
            "key.fsr3.toggle_fsr3",
            InputConstants.Type.KEYSYM,
            GLFW.GLFW_KEY_F6,
            KEY_CATEGORY_FSR3
        );

        keyCompareMode = new KeyMapping(
            "key.fsr3.compare_mode",
            InputConstants.Type.KEYSYM,
            GLFW.GLFW_KEY_F7,
            KEY_CATEGORY_FSR3
        );

        event.register(keyPresetPerformance);
        event.register(keyPresetBalanced);
        event.register(keyPresetQuality);
        event.register(keyPresetUltraQuality);
        event.register(keyToggleHUD);
        event.register(keyToggleFSR3);
        event.register(keyCompareMode);
    }

    public static void setCallbacks(
        Runnable onPerformance,
        Runnable onBalanced,
        Runnable onQuality,
        Runnable onUltraQuality,
        Runnable onToggleHUD,
        Runnable onToggleFSR3,
        Runnable onCompareMode
    ) {
        onPresetPerformance = onPerformance;
        onPresetBalanced = onBalanced;
        onPresetQuality = onQuality;
        onPresetUltraQuality = onUltraQuality;
        FSR3HotkeyManager.onToggleHUD = onToggleHUD;
        FSR3HotkeyManager.onToggleFSR3 = onToggleFSR3;
        FSR3HotkeyManager.onCompareMode = onCompareMode;
    }

    public static void initializeDefaultCallbacks() {
        // FSR standard quality presets:
        // Performance = 50%, Balanced = 59%, Quality = 67%, Ultra Quality = 77%
        setCallbacks(
            () -> {
                applyPreset("Performance", 0.50f, 0.5f);
                showNotification("Preset: Performance (50% scale)");
            },
            () -> {
                applyPreset("Balanced", 0.59f, 0.4f);
                showNotification("Preset: Balanced (59% scale)");
            },
            () -> {
                applyPreset("Quality", 0.67f, 0.3f);
                showNotification("Preset: Quality (67% scale)");
            },
            () -> {
                applyPreset("Ultra Quality", 0.77f, 0.2f);
                showNotification("Preset: Ultra Quality (77% scale)");
            },
            () -> {
                FSR3PerformanceHUD hud = FSR3PerformanceHUD.getInstance();
                hud.toggle();
                showNotification(hud.isEnabled() ? "HUD: Shown" : "HUD: Hidden");
            },
            () -> {
                toggleFSR3();
            },
            () -> {
                toggleCompareMode();
            }
        );
    }

    private static void applyPreset(String name, float renderScale, float sharpness) {
        FSR3Config.FSR3_RENDER_SCALE.set((double) renderScale);
        FSR3Config.FSR3_SHARPNESS.set((double) sharpness);

        FSR3Manager manager = FSR3Manager.getInstance();
        if (manager != null) {
            manager.setRenderScale(renderScale);
            manager.setSharpness(sharpness);
        }
    }

    private static void toggleFSR3() {
        FSR3Manager manager = FSR3Manager.getInstance();
        if (manager != null) {
            boolean currentState = manager.isFSR3Enabled();
            FSR3Config.setFSR3Enabled(!currentState);
            showNotification("FSR3: " + (!currentState ? "Enabled" : "Disabled"));
        }
    }

    private static boolean compareModeActive = false;
    private static boolean fsrStateBeforeCompare = false;

    private static void toggleCompareMode() {
        compareModeActive = !compareModeActive;
        if (compareModeActive) {
            // Save current state and disable FSR for native comparison
            fsrStateBeforeCompare = FSR3Config.isFSR3Enabled();
            FSR3Config.setFSR3Enabled(false);
            showNotification("Compare mode: ON (showing native rendering)");
        } else {
            // Restore previous FSR state
            FSR3Config.setFSR3Enabled(fsrStateBeforeCompare);
            showNotification("Compare mode: OFF (FSR restored)");
        }
    }

    private static void showNotification(String message) {
        try {
            Minecraft minecraft = getMinecraftInstance();
            if (minecraft != null && minecraft.player != null) {
                minecraft.player.displayClientMessage(
                    createTextComponent("§6[FSR3] §f" + message),
                    true
                );
            }
        } catch (Exception e) {
            LOGGER.warn("Failed to show notification: {}", e.getMessage());
        }
    }

    private static Minecraft getMinecraftInstance() {
        return Minecraft.getInstance();
    }

    private static net.minecraft.network.chat.Component createTextComponent(String text) {
        return net.minecraft.network.chat.Component.literal(text);
    }

    public static void tick() {
        if (checkKeyClick(keyPresetPerformance)) {
            LOGGER.info("F1 key pressed - Performance mode");
            if (onPresetPerformance != null) onPresetPerformance.run();
        }

        if (checkKeyClick(keyPresetBalanced)) {
            LOGGER.info("F2 key pressed - Balanced mode");
            if (onPresetBalanced != null) onPresetBalanced.run();
        }

        if (checkKeyClick(keyPresetQuality)) {
            LOGGER.info("F3 key pressed - Quality mode");
            if (onPresetQuality != null) onPresetQuality.run();
        }

        if (checkKeyClick(keyPresetUltraQuality)) {
            LOGGER.info("F4 key pressed - Ultra Quality mode");
            if (onPresetUltraQuality != null) onPresetUltraQuality.run();
        }

        if (checkKeyClick(keyToggleHUD)) {
            LOGGER.info("F5 key pressed - Toggle HUD");
            if (onToggleHUD != null) onToggleHUD.run();
        }

        if (checkKeyClick(keyToggleFSR3)) {
            LOGGER.info("F6 key pressed - Toggle FSR3");
            if (onToggleFSR3 != null) onToggleFSR3.run();
        }

        if (checkKeyClick(keyCompareMode)) {
            LOGGER.info("F7 key pressed - Compare mode");
            if (onCompareMode != null) onCompareMode.run();
        }
    }

    private static boolean checkKeyClick(KeyMapping keyMapping) {
        if (keyMapping == null) {
            LOGGER.warn("Key mapping is null!");
            return false;
        }

        return keyMapping.consumeClick();
    }

    public static KeyMapping[] getAllKeyMappings() {
        return new KeyMapping[] {
            keyPresetPerformance,
            keyPresetBalanced,
            keyPresetQuality,
            keyPresetUltraQuality,
            keyToggleHUD,
            keyToggleFSR3,
            keyCompareMode
        };
    }
}
