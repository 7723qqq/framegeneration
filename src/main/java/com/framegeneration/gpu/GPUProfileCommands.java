package com.framegeneration.gpu;

import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import java.util.Map;
import com.framegeneration.config.FSR3Constants;
import com.mojang.brigadier.CommandDispatcher;
import com.mojang.brigadier.builder.LiteralArgumentBuilder;
import com.mojang.brigadier.context.CommandContext;
import net.minecraft.commands.CommandSourceStack;
import net.minecraft.commands.Commands;
import net.minecraft.network.chat.Component;

/**
 * @brief GPUProfileCommands component for framegeneration
 * @details Provides functionality for the GPUProfileCommands module.
 */
public class GPUProfileCommands {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/Commands");

    public static void register(CommandDispatcher<CommandSourceStack> dispatcher) {
        LiteralArgumentBuilder<CommandSourceStack> builder = Commands.literal(FSR3Constants.MOD_ID);

        builder.then(Commands.literal("info")
            .executes(GPUProfileCommands::showGPUInfo));

        builder.then(Commands.literal("profile")
            .executes(GPUProfileCommands::listProfiles));

        builder.then(Commands.literal("fsr4")
            .executes(GPUProfileCommands::forceFSR4));

        builder.then(Commands.literal("fsr3")
            .executes(GPUProfileCommands::forceFSR3));

        builder.then(Commands.literal("force")
            .executes(GPUProfileCommands::toggleForceMode));

        builder.then(Commands.literal("stats")
            .executes(GPUProfileCommands::showStats));

        builder.then(Commands.literal("sharpness")
            .executes(GPUProfileCommands::setSharpnessDefault));

        builder.then(Commands.literal("reset")
            .executes(GPUProfileCommands::resetSettings));

        dispatcher.register(builder);
    }

    private static void sendFeedback(CommandSourceStack source, String message) {
        try {
            Component component = Component.literal(message);
            source.sendSuccess(() -> component, false);
        } catch (Exception e) {
            LOGGER.warn("Failed to send feedback: {}", e.getMessage());
        }
    }

    private static Component createTextComponent(String text) {
        return Component.literal(text);
    }

    private static Component createFallbackTextComponent(String text) {
        return Component.literal(text);
    }

    private static Component createEmptyComponent() {
        return Component.literal("");
    }

    private static int showGPUInfo(CommandContext<CommandSourceStack> context) {
        CommandSourceStack source = context.getSource();

        try {
            GPUProfileManager manager = GPUProfileManager.getInstance();

            if (!manager.isInitialized()) {
                manager.initialize();
            }

            GPUProfileManager.GPUInfo info = manager.getGPUInfo();

            if (info == null) {
                sendFeedback(source, "GPU: Failed to get GPU info - driver may not be supported");
                return 0;
            }

            sendFeedback(source, "=== GPU Information ===");
            sendFeedback(source, "Vendor: " + (info.vendor != null ? info.vendor.name : "unknown"));
            sendFeedback(source, "Name: " + (info.name != null ? info.name : "unknown"));
            sendFeedback(source, "VRAM: " + (info.vramMB > 0 ? info.vramMB + " MB" : "unknown"));
            sendFeedback(source, "Driver: " + (info.driverVersion != null ? info.driverVersion : "unknown"));
            sendFeedback(source, "FSR Support: " + (info.fsrSupported ? "Yes" : "No"));
            sendFeedback(source, "FSR4 Support: " + (info.fsr4Supported ? "Yes" : "No"));

            return 1;
        } catch (Exception e) {
            sendFeedback(source, "GPU: " + e.getMessage());
            return 0;
        }
    }

    private static int listProfiles(CommandContext<CommandSourceStack> context) {
        CommandSourceStack source = context.getSource();

        try {
            GPUProfileManager manager = GPUProfileManager.getInstance();
            Map<String, GPUProfileManager.GPUProfile> profiles = manager.getAvailableProfiles();

            sendFeedback(source, "=== GPU Profiles ===");

            for (Map.Entry<String, GPUProfileManager.GPUProfile> entry : profiles.entrySet()) {
                GPUProfileManager.GPUProfile profile = entry.getValue();
                sendFeedback(source, entry.getKey() + ": " + profile.name +
                    " (FSR" + profile.fsrVersion + ", Sharpness=" + profile.sharpness + ")");
            }

            return 1;
        } catch (Exception e) {
            sendFeedback(source, "Error: " + e.getMessage());
            return 0;
        }
    }

    private static int forceFSR4(CommandContext<CommandSourceStack> context) {
        CommandSourceStack source = context.getSource();

        try {
            GPUProfileManager manager = GPUProfileManager.getInstance();
            manager.forceFSR4();
            sendFeedback(source, "Switched to FSR4");
            return 1;
        } catch (Exception e) {
            sendFeedback(source, "Failed to switch to FSR4: " + e.getMessage());
            return 0;
        }
    }

    private static int forceFSR3(CommandContext<CommandSourceStack> context) {
        CommandSourceStack source = context.getSource();

        try {
            GPUProfileManager manager = GPUProfileManager.getInstance();
            manager.forceFSR3();
            sendFeedback(source, "Switched to FSR3");
            return 1;
        } catch (Exception e) {
            sendFeedback(source, "Failed to switch to FSR3: " + e.getMessage());
            return 0;
        }
    }

    private static int toggleForceMode(CommandContext<CommandSourceStack> context) {
        CommandSourceStack source = context.getSource();

        try {
            GPUProfileManager manager = GPUProfileManager.getInstance();
            boolean newState = !manager.isForceModeEnabled();
            manager.setForceMode(newState);
            sendFeedback(source, "Force mode: " + (newState ? "Enabled" : "Disabled"));
            return 1;
        } catch (Exception e) {
            sendFeedback(source, "Error: " + e.getMessage());
            return 0;
        }
    }

    private static int showStats(CommandContext<CommandSourceStack> context) {
        CommandSourceStack source = context.getSource();

        try {
            GPUProfileManager manager = GPUProfileManager.getInstance();
            GPUProfileManager.FrameStats stats = manager.getFrameStats();

            sendFeedback(source, "=== Frame Statistics ===");
            sendFeedback(source, "Total frames: " + stats.totalFrames);
            sendFeedback(source, "Average FPS: " + String.format("%.1f", stats.averageFPS));
            sendFeedback(source, "Min FPS: " + String.format("%.1f", stats.minFPS));
            sendFeedback(source, "Max FPS: " + String.format("%.1f", stats.maxFPS));
            sendFeedback(source, "Frame time: " + String.format("%.2f", stats.frameTime) + " ms");

            return 1;
        } catch (Exception e) {
            sendFeedback(source, "Error: " + e.getMessage());
            return 0;
        }
    }

    private static int setSharpnessDefault(CommandContext<CommandSourceStack> context) {
        CommandSourceStack source = context.getSource();

        try {
            GPUProfileManager manager = GPUProfileManager.getInstance();
            manager.setSharpness(0.8f);
            sendFeedback(source, "Sharpness reset to 0.8");
            return 1;
        } catch (Exception e) {
            sendFeedback(source, "Error: " + e.getMessage());
            return 0;
        }
    }

    private static int resetSettings(CommandContext<CommandSourceStack> context) {
        CommandSourceStack source = context.getSource();

        try {
            GPUProfileManager manager = GPUProfileManager.getInstance();
            manager.resetToDefaults();
            sendFeedback(source, "Settings reset to defaults");
            return 1;
        } catch (Exception e) {
            sendFeedback(source, "Error: " + e.getMessage());
            return 0;
        }
    }
}
