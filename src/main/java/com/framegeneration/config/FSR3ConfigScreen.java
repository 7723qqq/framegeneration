package com.framegeneration.config;

import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.fsr3.EnhancedSemaphoreManager;
import com.framegeneration.fsr3.fallback.FSR3FallbackManager;
import net.minecraft.client.Minecraft;
import net.minecraft.client.gui.GuiGraphics;
import net.minecraft.client.gui.components.Button;
import net.minecraft.client.gui.components.EditBox;
import net.minecraft.client.gui.screens.Screen;
import net.minecraft.network.chat.Component;

/**
 * @brief FSR3ConfigScreen - screen for framegeneration
 * @details Provides functionality for the FSR3ConfigScreen module.
 */
public class FSR3ConfigScreen extends Screen {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/FSR3ConfigScreen");
    private final Screen parent;
    private long lastUpdateTime = 0;
    private static final long UPDATE_INTERVAL_MS = 500;

    private int currentFps = 0;
    private double currentFrameTime = 0.0;
    private String renderModeCache = "";
    private String hardwareSupportCache = "";

    public FSR3ConfigScreen(Screen parent) {
        super(Component.literal("FSR3 Advanced Settings"));
        this.parent = parent;
    }

    @Override
    protected void init() {
        super.init();

        int centerX = this.width / 2;
        int buttonWidth = 280;
        int buttonHeight = 20;
        int spacing = 24;
        int startY = 50;
        int currentY = startY;

        this.addRenderableWidget(Button.builder(
            Component.literal("FSR Enabled: " + (FSR3Config.isEnabled() ? "ON" : "OFF")),
            (btn) -> {
                FSR3Config.setEnabled(!FSR3Config.isEnabled());
                this.rebuildWidgets();
            }
        ).bounds(centerX - buttonWidth / 2, currentY, buttonWidth, buttonHeight).build());
        currentY += spacing;

        this.addRenderableWidget(Button.builder(
            Component.literal("FSR Version: " + FSR3Config.getFSRVersionEnum().toString()),
            (btn) -> {
                FSR3Config.FSRVersion[] versions = FSR3Config.FSRVersion.values();
                int currentIndex = FSR3Config.getFSRVersionEnum().ordinal();
                int nextIndex = (currentIndex + 1) % versions.length;
                FSR3Config.setFSRVersionEnum(versions[nextIndex]);
                this.rebuildWidgets();
            }
        ).bounds(centerX - buttonWidth / 2, currentY, buttonWidth, buttonHeight).build());
        currentY += spacing;

        this.addRenderableWidget(Button.builder(
            Component.literal("Frame Generation: " + (FSR3Config.isFrameGenerationEnabled() ? "ON" : "OFF")),
            (btn) -> {
                FSR3Config.setFrameGenerationEnabled(!FSR3Config.isFrameGenerationEnabled());
                this.rebuildWidgets();
            }
        ).bounds(centerX - buttonWidth / 2, currentY, buttonWidth, buttonHeight).build());
        currentY += spacing;

        this.addRenderableWidget(Button.builder(
            Component.literal("Quality: " + FSR3Config.getQuality().toString()),
            (btn) -> {
                FSR3Config.FSR3Quality[] values = FSR3Config.FSR3Quality.values();
                int currentIndex = FSR3Config.getQuality().ordinal();
                int nextIndex = (currentIndex + 1) % values.length;
                FSR3Config.setQuality(values[nextIndex]);
                this.rebuildWidgets();
            }
        ).bounds(centerX - buttonWidth / 2, currentY, buttonWidth, buttonHeight).build());
        currentY += spacing;

        this.addRenderableWidget(Button.builder(
            Component.literal("Render Scale: " + String.format("%.2f", FSR3Config.getRenderScale())),
            (btn) -> {
                double[] scales = {0.33, 0.50, 0.59, 0.67, 0.77, 1.0, 1.5, 2.0};
                double currentScale = FSR3Config.getRenderScale();
                int currentIndex = 0;
                for (int i = 0; i < scales.length; i++) {
                    if (Math.abs(scales[i] - currentScale) < 0.01) {
                        currentIndex = i;
                        break;
                    }
                }
                int nextIndex = (currentIndex + 1) % scales.length;
                FSR3Config.setRenderScale(scales[nextIndex]);
                FSR3Config.FSR3Quality matchedQuality = FSR3Config.FSR3Quality.fromRenderScale((float) scales[nextIndex]);
                if (matchedQuality != FSR3Config.getQuality()) {
                    FSR3Config.setQuality(matchedQuality);
                }
                this.rebuildWidgets();
            }
        ).bounds(centerX - buttonWidth / 2, currentY, buttonWidth, buttonHeight).build());
        currentY += spacing;

        this.addRenderableWidget(Button.builder(
            Component.literal("Sharpness: " + String.format("%.2f", FSR3Config.getSharpness())),
            (btn) -> {
                double[] sharpnessLevels = {0.0, 0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0};
                double currentSharpness = FSR3Config.getSharpness();
                int currentIndex = 0;
                for (int i = 0; i < sharpnessLevels.length; i++) {
                    if (Math.abs(sharpnessLevels[i] - currentSharpness) < 0.01) {
                        currentIndex = i;
                        break;
                    }
                }
                int nextIndex = (currentIndex + 1) % sharpnessLevels.length;
                FSR3Config.setSharpness(sharpnessLevels[nextIndex]);
                this.rebuildWidgets();
            }
        ).bounds(centerX - buttonWidth / 2, currentY, buttonWidth, buttonHeight).build());
        currentY += spacing;

        this.addRenderableWidget(Button.builder(
            Component.literal("CAS Sharpening: " + (FSR3Config.isCASEnabled() ? "ON" : "OFF")),
            (btn) -> {
                FSR3Config.setCASEnabled(!FSR3Config.isCASEnabled());
                this.rebuildWidgets();
            }
        ).bounds(centerX - buttonWidth / 2, currentY, buttonWidth, buttonHeight).build());
        currentY += spacing;

        this.addRenderableWidget(Button.builder(
            Component.literal("Auto Fallback: " + (FSR3Config.isAutoFallbackEnabled() ? "ON" : "OFF")),
            (btn) -> {
                FSR3Config.setAutoFallbackEnabled(!FSR3Config.isAutoFallbackEnabled());
                this.rebuildWidgets();
            }
        ).bounds(centerX - buttonWidth / 2, currentY, buttonWidth, buttonHeight).build());
        currentY += spacing;

        this.addRenderableWidget(Button.builder(
            Component.literal("Profiling: " + (FSR3Config.isProfilingEnabled() ? "ON" : "OFF")),
            (btn) -> {
                FSR3Config.setProfilingEnabled(!FSR3Config.isProfilingEnabled());
                this.rebuildWidgets();
            }
        ).bounds(centerX - buttonWidth / 2, currentY, buttonWidth, buttonHeight).build());
        currentY += spacing;

        this.addRenderableWidget(Button.builder(
            Component.literal("Motion Sensitivity: " + String.format("%.2f", FSR3Config.getMotionSensitivity())),
            (btn) -> {
                double[] sensitivities = {0.0, 0.25, 0.5, 0.75, 1.0};
                double currentSensitivity = FSR3Config.getMotionSensitivity();
                int currentIndex = 0;
                for (int i = 0; i < sensitivities.length; i++) {
                    if (Math.abs(sensitivities[i] - currentSensitivity) < 0.01) {
                        currentIndex = i;
                        break;
                    }
                }
                int nextIndex = (currentIndex + 1) % sensitivities.length;
                FSR3Config.setMotionSensitivity(sensitivities[nextIndex]);
                this.rebuildWidgets();
            }
        ).bounds(centerX - buttonWidth / 2, currentY, buttonWidth, buttonHeight).build());
        currentY += spacing;

        this.addRenderableWidget(Button.builder(
            Component.literal("Zero Copy: " + (FSR3Config.isZeroCopyEnabled() ? "ON" : "OFF")),
            (btn) -> {
                FSR3Config.setZeroCopyEnabled(!FSR3Config.isZeroCopyEnabled());
                this.rebuildWidgets();
            }
        ).bounds(centerX - buttonWidth / 2, currentY, buttonWidth, buttonHeight).build());
        currentY += spacing;

        this.addRenderableWidget(Button.builder(
            Component.literal("Debug Mode: " + (FSR3Config.isDebugEnabled() ? "ON" : "OFF")),
            (btn) -> {
                FSR3Config.setDebugEnabled(!FSR3Config.isDebugEnabled());
                this.rebuildWidgets();
            }
        ).bounds(centerX - buttonWidth / 2, currentY, buttonWidth, buttonHeight).build());
        currentY += spacing * 2;

        renderModeCache = getRenderModeString();
        hardwareSupportCache = getHardwareSupportString();
        String fallbackStatus = FSR3FallbackManager.isFSREnabled() ?
            "Normal (" + FSR3FallbackManager.getCurrentLevel().getName() + ")" :
            "Fallback: " + FSR3FallbackManager.getFallbackReason();

        Button renderModeLabel = Button.builder(
            Component.literal("Render Mode: " + renderModeCache),
            (btn) -> {}
        ).bounds(centerX - buttonWidth / 2, currentY, buttonWidth, buttonHeight).build();
        renderModeLabel.active = false;
        this.addRenderableWidget(renderModeLabel);
        currentY += spacing;

        Button hardwareLabel = Button.builder(
            Component.literal("Hardware: " + hardwareSupportCache),
            (btn) -> {}
        ).bounds(centerX - buttonWidth / 2, currentY, buttonWidth, buttonHeight).build();
        hardwareLabel.active = false;
        this.addRenderableWidget(hardwareLabel);
        currentY += spacing;

        Button fallbackLabel = Button.builder(
            Component.literal(fallbackStatus),
            (btn) -> {}
        ).bounds(centerX - buttonWidth / 2, currentY, buttonWidth, buttonHeight).build();
        fallbackLabel.active = false;
        this.addRenderableWidget(fallbackLabel);
        currentY += spacing;

        Button fpsLabel = Button.builder(
            Component.literal("FPS: " + currentFps + " | Frame Time: " + String.format("%.2f", currentFrameTime) + "ms"),
            (btn) -> {}
        ).bounds(centerX - buttonWidth / 2, currentY, buttonWidth, buttonHeight).build();
        fpsLabel.active = false;
        this.addRenderableWidget(fpsLabel);
        currentY += spacing * 2;

        this.addRenderableWidget(Button.builder(
            Component.literal("Reset to Defaults"),
            (btn) -> {
                resetToDefaults();
                this.rebuildWidgets();
            }
        ).bounds(centerX - buttonWidth / 2, currentY, buttonWidth, buttonHeight).build());
        currentY += spacing;

        this.addRenderableWidget(Button.builder(
            Component.literal("Done"),
            (btn) -> {
                this.minecraft.setScreen(parent);
            }
        ).bounds(centerX - buttonWidth / 2, currentY, buttonWidth, buttonHeight).build());
    }

    private void resetToDefaults() {
        FSR3Config.setEnabled(true);
        FSR3Config.setFSRVersionEnum(FSR3Config.FSRVersion.FSR3);
        FSR3Config.setQuality(FSR3Config.FSR3Quality.QUALITY);
        FSR3Config.setRenderScale(0.67);
        FSR3Config.setSharpness(0.1);
        FSR3Config.setCASEnabled(true);
        FSR3Config.setFrameGenerationEnabled(false);
        FSR3Config.setAutoFallbackEnabled(true);
        FSR3Config.setProfilingEnabled(false);
        FSR3Config.setMotionSensitivity(0.5);
        FSR3Config.setZeroCopyEnabled(true);
        FSR3Config.setDebugEnabled(false);
    }

    private String getRenderModeString() {
        try {
            EnhancedSemaphoreManager.RenderMode mode = EnhancedSemaphoreManager.getInstance().getCurrentMode();
            switch (mode) {
                case ZERO_COPY: return "Zero Copy";
                case FALLBACK_COPY: return "Fallback Copy";
                case PURE_OPENGL_FSR1: return "Pure FSR1";
                case NATIVE_RENDER: return "Native";
                default: return "Unknown";
            }
        } catch (Exception e) {
            return "Unknown";
        }
    }

    private String getHardwareSupportString() {
        StringBuilder sb = new StringBuilder();
        try {
            if (FSR3FallbackManager.supportsFSR4()) {
                sb.append("AI+");
            }
            if (FSR3FallbackManager.supportsFrameGeneration()) {
                sb.append("FG+");
            }
            if (sb.length() == 0) {
                sb.append("Basic");
            }
        } catch (Exception e) {
            sb.append("Unknown");
        }
        return sb.toString();
    }

    @Override
    public void tick() {
        super.tick();
        long currentTime = System.currentTimeMillis();
        if (currentTime - lastUpdateTime >= UPDATE_INTERVAL_MS) {
            lastUpdateTime = currentTime;
            updatePerformanceMetrics();
        }
    }

    private void updatePerformanceMetrics() {
        try {
            Minecraft mc = Minecraft.getInstance();
            currentFps = mc.getFps();
            if (currentFps > 0) {
                currentFrameTime = 1000.0 / currentFps;
            }
        } catch (Exception e) {
            currentFps = 0;
            currentFrameTime = 0.0;
        }
    }

    @Override
    public void render(GuiGraphics graphics, int mouseX, int mouseY, float partialTick) {
        this.renderBackground(graphics);
        graphics.drawCenteredString(this.font, "FSR3 Vulkan Mod Settings", this.width / 2, 20, 0xFFFFFF);
        graphics.drawCenteredString(this.font, "FSR Version: " + FSR3Config.getFSRVersionName(), this.width / 2, 32, 0xAAAAAA);
        super.render(graphics, mouseX, mouseY, partialTick);
    }

    @Override
    public void onClose() {
        this.minecraft.setScreen(parent);
    }
}
