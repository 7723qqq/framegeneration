package com.framegeneration.command;

import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Config;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Manager;
import com.framegeneration.fsr3.FSR3Native;
import com.mojang.brigadier.CommandDispatcher;
import com.mojang.brigadier.arguments.FloatArgumentType;
import com.mojang.brigadier.arguments.IntegerArgumentType;
import com.mojang.brigadier.builder.LiteralArgumentBuilder;
import com.mojang.brigadier.context.CommandContext;
import net.minecraft.commands.CommandSourceStack;
import net.minecraft.commands.Commands;
import net.minecraft.network.chat.Component;

/**
 * @brief FSR3Commands component for framegeneration
 * @details Provides functionality for the FSR3Commands module.
 */
public class FSR3Commands {

    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/Commands");

    public static void register(CommandDispatcher<CommandSourceStack> dispatcher) {
        LiteralArgumentBuilder<CommandSourceStack> root = Commands.literal(FSR3Constants.MOD_ID);

        root.then(Commands.literal("status")
            .executes(FSR3Commands::showStatus));

        root.then(Commands.literal("enable")
            .executes(FSR3Commands::enableFSR3));

        root.then(Commands.literal("disable")
            .executes(FSR3Commands::disableFSR3));

        root.then(Commands.literal("framegen")
            .then(Commands.literal("on").executes(ctx -> setFrameGen(ctx, true)))
            .then(Commands.literal("off").executes(ctx -> setFrameGen(ctx, false))));

        root.then(Commands.literal("quality")
            .then(Commands.argument("level", IntegerArgumentType.integer(1, 4))
                .executes(FSR3Commands::setQuality)));

        root.then(Commands.literal("sharpness")
            .then(Commands.argument("value", FloatArgumentType.floatArg(0.0f, 1.0f))
                .executes(FSR3Commands::setSharpness)));

        root.then(Commands.literal("version")
            .then(Commands.argument("ver", IntegerArgumentType.integer(1, 9))
                .executes(FSR3Commands::setFSRVersion)));

        root.then(Commands.literal("debug")
            .then(Commands.literal("on").executes(ctx -> setDebug(ctx, true)))
            .then(Commands.literal("off").executes(ctx -> setDebug(ctx, false))));

        root.then(Commands.literal("reset")
            .executes(FSR3Commands::resetDefaults));

        dispatcher.register(root);
        LOGGER.info("FSR3 commands registered");
    }

    private static int showStatus(CommandContext<CommandSourceStack> ctx) {
        CommandSourceStack source = ctx.getSource();
        try {
            boolean enabled = FSR3Config.isFSR3Enabled();
            boolean frameGen = FSR3Config.isFrameGenerationEnabled();
            boolean nativeLoaded = FSR3Native.isNativeLibraryLoaded();
            boolean zeroCopy = FSR3Config.isZeroCopyEnabled();
            boolean reactiveMask = FSR3Config.isReactiveMaskEnabled();
            boolean uiSeparation = FSR3Config.isUISeparationEnabled();
            float sharpness = FSR3Config.getSharpness();
            float renderScale = FSR3Config.getRenderScale();
            int fsrVersion = FSR3Config.getFSRVersion();
            String quality = FSR3Config.getQuality().getDisplayName();

            sendFeedback(source, "=== FrameGeneration Status ===");
            sendFeedback(source, "Enabled: " + yesNo(enabled));
            sendFeedback(source, "Frame generation: " + yesNo(frameGen));
            sendFeedback(source, "FSR version: FSR" + fsrVersion + " (current: FSR" + safeCurrentVersion() + ")");
            sendFeedback(source, "Supported FSR: " + formatSupportedVersions(safeSupportedVersions()));
            sendFeedback(source, "Quality: " + quality + " (scale " + String.format("%.2f", renderScale) + ")");
            sendFeedback(source, "Sharpness: " + String.format("%.2f", sharpness));
            sendFeedback(source, "Native loaded: " + yesNo(nativeLoaded));
            sendFeedback(source, "Native path: " + safeString(FSR3Native.getLastLoadedPath(), "not loaded"));
            sendFeedback(source, "Backend: " + safeBackendName() + " (initialized: " + yesNo(safeVulkanBackendInitialized()) + ")");
            sendFeedback(source, "Zero-copy: " + yesNo(zeroCopy));
            sendFeedback(source, "FSR4 available: " + yesNo(safeFSR4Available()));
            sendFeedback(source, "Reactive mask: " + yesNo(reactiveMask));
            sendFeedback(source, "UI separation: " + yesNo(uiSeparation));
            sendFeedback(source, "Resolution: render " + FSR3Config.getRenderWidth() + "x" + FSR3Config.getRenderHeight()
                + ", display " + FSR3Config.getDisplayWidth() + "x" + FSR3Config.getDisplayHeight());
            sendFeedback(source, "Fallback reason: " + safeString(FSR3Native.getFallbackReason(), "none"));
            sendFeedback(source, "Last native error: " + safeString(FSR3Native.Safe.getLastError(), "none"));
            return 1;
        } catch (Exception e) {
            LOGGER.error("showStatus error: {}", e.getMessage(), e);
            sendFeedback(source, "Error: " + e.getMessage());
            return 0;
        }
    }

    private static int enableFSR3(CommandContext<CommandSourceStack> ctx) {
        CommandSourceStack source = ctx.getSource();
        try {
            FSR3Config.setFSR3Enabled(true);
            sendFeedback(source, "FSR3 enabled");
            LOGGER.info("FSR3 enabled");
            return 1;
        } catch (Exception e) {
            LOGGER.error("enableFSR3 error: {}", e.getMessage(), e);
            sendFeedback(source, "Error enabling FSR3: " + e.getMessage());
            return 0;
        }
    }

    private static int disableFSR3(CommandContext<CommandSourceStack> ctx) {
        CommandSourceStack source = ctx.getSource();
        try {
            FSR3Config.setFSR3Enabled(false);
            sendFeedback(source, "FSR3 disabled");
            LOGGER.info("FSR3 disabled");
            return 1;
        } catch (Exception e) {
            LOGGER.error("disableFSR3 error: {}", e.getMessage(), e);
            sendFeedback(source, "Error disabling FSR3: " + e.getMessage());
            return 0;
        }
    }

    private static int setFrameGen(CommandContext<CommandSourceStack> ctx, boolean enabled) {
        CommandSourceStack source = ctx.getSource();
        try {
            FSR3Config.setFrameGenerationEnabled(enabled);
            FSR3Native.setFrameGenerationEnabled(enabled);
            sendFeedback(source, "Frame generation: " + (enabled ? "ON" : "OFF"));
            LOGGER.info("Frame generation: {}", enabled ? "ON" : "OFF");
            return 1;
        } catch (Exception e) {
            LOGGER.error("setFrameGen : {}", e.getMessage(), e);
            sendFeedback(source, "Error: " + e.getMessage());
            return 0;
        }
    }

    private static int setQuality(CommandContext<CommandSourceStack> ctx) {
        CommandSourceStack source = ctx.getSource();
        try {
            int level = IntegerArgumentType.getInteger(ctx, "level");
            float[] scales = {0.5f, 0.59f, 0.67f, 0.77f};
            String[] names = {"Performance", "Balanced", "Quality", "Ultra Quality"};
            float scale = scales[level - 1];
            FSR3Config.setRenderScale(scale);
            sendFeedback(source, "Quality: " + names[level - 1] + " (scale: " + scale + ")");
            LOGGER.info("Quality set to {} (scale={})", names[level - 1], scale);
            return 1;
        } catch (Exception e) {
            LOGGER.error("setQuality error: {}", e.getMessage(), e);
            sendFeedback(source, "Error: " + e.getMessage());
            return 0;
        }
    }

    private static int setSharpness(CommandContext<CommandSourceStack> ctx) {
        CommandSourceStack source = ctx.getSource();
        try {
            float value = FloatArgumentType.getFloat(ctx, "value");
            FSR3Config.setSharpness(value);
            sendFeedback(source, "Sharpness set to: " + String.format("%.2f", value));
            LOGGER.info("Sharpness set to {}", value);
            return 1;
        } catch (Exception e) {
            LOGGER.error("setSharpness error: {}", e.getMessage(), e);
            sendFeedback(source, "Error: " + e.getMessage());
            return 0;
        }
    }

    private static int setFSRVersion(CommandContext<CommandSourceStack> ctx) {
        CommandSourceStack source = ctx.getSource();
        try {
            int ver = IntegerArgumentType.getInteger(ctx, "ver");
            // Reject native-internal codes that don't map to a user-facing version.
            if (ver == 5 || ver == 8 || ver == 0 || ver > 9) {
                sendFeedback(source, "Invalid FSR version: " + ver
                    + " (valid: 1=FSR1, 2=FSR2, 3=FSR3, 4=FSR4, 6=FSR3.1, 7=FSR3.1.5, 9=FSR4.1)");
                return 0;
            }
            // Route through FSR3Manager so the context is rebuilt on the native side.
            FSR3Manager.getInstance().setFSRVersion(ver);
            FSR3Config.setFSRVersion(ver);
            String name = FSR3Config.FSRVersion.fromVersion(ver).getShortName();
            sendFeedback(source, "FSR version set to: " + name + " (code=" + ver + ")");
            LOGGER.info("FSR version set to {} ({})", ver, name);
            return 1;
        } catch (Exception e) {
            LOGGER.error("setFSRVersion error: {}", e.getMessage(), e);
            sendFeedback(source, "Error setting FSR version: " + e.getMessage());
            return 0;
        }
    }

    private static int setDebug(CommandContext<CommandSourceStack> ctx, boolean enabled) {
        CommandSourceStack source = ctx.getSource();
        try {
            FSR3Config.setDebugEnabled(enabled);
            FSR3Native.setDebugMode(enabled);
            sendFeedback(source, "Frame generation: " + (enabled ? "ON" : "OFF"));
            LOGGER.info("Frame generation: {}", enabled ? "ON" : "OFF");
            return 1;
        } catch (Exception e) {
            LOGGER.error("setDebug error: {}", e.getMessage(), e);
            sendFeedback(source, "Error: " + e.getMessage());
            return 0;
        }
    }

    private static int resetDefaults(CommandContext<CommandSourceStack> ctx) {
        CommandSourceStack source = ctx.getSource();
        try {
            FSR3Config.setFSR3Enabled(true);
            FSR3Config.setFrameGenerationEnabled(false);
            FSR3Config.setRenderScale(0.67);
            FSR3Config.setSharpness(0.8);
            FSR3Config.setDebugEnabled(false);
            FSR3Config.setFSRVersion(3);
            sendFeedback(source, "FSR3 reset to defaults");
            LOGGER.info("FSR3 reset to defaults");
            return 1;
        } catch (Exception e) {
            LOGGER.error("resetDefaults error: {}", e.getMessage(), e);
            sendFeedback(source, "Error: " + e.getMessage());
            return 0;
        }
    }

    private static void sendFeedback(CommandSourceStack source, String message) {
        try {
            Component component = Component.literal(message);
            source.sendSuccess(() -> component, false);
        } catch (Exception e) {
            LOGGER.warn("Failed to send feedback: {}", e.getMessage());
        }
    }

    private static String yesNo(boolean value) {
        return value ? "yes" : "no";
    }

    private static String safeString(String value, String fallback) {
        if (value == null || value.isBlank()) {
            return fallback;
        }
        return value;
    }

    @SuppressWarnings("removal")
    private static String safeBackendName() {
        try {
            return safeString(FSR3Native.getBackendName(), "unknown");
        } catch (Throwable t) {
            return "unavailable: " + t.getMessage();
        }
    }

    @SuppressWarnings("removal")
    private static boolean safeVulkanBackendInitialized() {
        try {
            return FSR3Native.isVulkanBackendInitialized();
        } catch (Throwable t) {
            return false;
        }
    }

    @SuppressWarnings("removal")
    private static boolean safeFSR4Available() {
        try {
            return FSR3Native.isFSR4Available();
        } catch (Throwable t) {
            return false;
        }
    }

    private static int safeCurrentVersion() {
        try {
            return FSR3Native.getCurrentFSRVersion();
        } catch (Throwable t) {
            return FSR3Config.getFSRVersion();
        }
    }

    private static boolean[] safeSupportedVersions() {
        try {
            boolean[] supported = FSR3Native.getSupportedFSRVersions();
            if (supported != null && supported.length >= 4) {
                return supported;
            }
        } catch (Throwable t) {
            LOGGER.debug("Failed to query supported FSR versions: {}", t.getMessage());
        }
        return new boolean[]{true, true, true, false};
    }

    private static String formatSupportedVersions(boolean[] supported) {
        StringBuilder builder = new StringBuilder();
        for (int i = 0; i < Math.min(supported.length, 4); i++) {
            if (supported[i]) {
                if (builder.length() > 0) {
                    builder.append(", ");
                }
                builder.append("FSR").append(i + 1);
            }
        }
        return builder.length() > 0 ? builder.toString() : "none";
    }
}
