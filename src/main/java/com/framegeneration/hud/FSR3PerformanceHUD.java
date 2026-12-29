package com.framegeneration.hud;

import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import org.joml.Matrix4f;
import org.lwjgl.opengl.GL11;
import com.framegeneration.config.FSR3Constants;
import com.framegeneration.fsr3.FSR3Manager;
import com.framegeneration.fsr3.FSR3Native;
import com.framegeneration.fsr3.FSR3Upscaler;
import com.framegeneration.fsr3.backend.VulkanBackend;
import com.framegeneration.fsr3.performance.CounterInfo;
import com.framegeneration.fsr3.performance.CounterResult;
import com.framegeneration.fsr3.performance.FrameMetrics;
import com.mojang.blaze3d.systems.RenderSystem;
import net.minecraft.client.Minecraft;
import net.minecraft.client.gui.GuiGraphics;
import net.minecraft.network.chat.Component;

/**
 * @brief FSR3PerformanceHUD component for framegeneration
 * @details Provides functionality for the FSR3PerformanceHUD module.
 */
public class FSR3PerformanceHUD {
    private static final Logger LOGGER = LogManager.getLogger("FSR3PerformanceHUD");
    private static volatile FSR3PerformanceHUD instance;
    private static final Object LOCK = new Object();

    private volatile boolean enabled = false;
    private int posX = 10;
    private int posY = 10;
    private float scale = 1.0f;

    private float currentFPS = 0.0f;
    private float averageFPS = 0.0f;
    private float frameTime = 0.0f;
    private float upscalingTime = 0.0f;
    private float frameGenTime = 0.0f;
    private float renderScale = 1.0f;

    private long lastUpdateTime = 0;
    private static final float EMA_ALPHA = 0.1f; // smoothing factor for exponential moving average
    private static final long UPDATE_INTERVAL_MS = 500;

    private static final int COLOR_WHITE = 0xFFFFFFFF;
    private static final int COLOR_GREEN = 0xFF00FF00;
    private static final int COLOR_YELLOW = 0xFFFFFF00;
    private static final int COLOR_ORANGE = 0xFFFF8800;
    private static final int COLOR_RED = 0xFFFF0000;
    private static final int COLOR_CYAN = 0xFF00FFFF;

    private boolean gpuPerfInitialized = false;
    private String deviceName = "Unknown";
    private FrameMetrics lastFrameMetrics = null;

    private static native boolean nativeInitialize(long vkInstance, long vkPhysicalDevice, long vkDevice);
    private static native void nativeShutdown();
    private static native boolean nativeBeginFrame();
    private static native boolean nativeEndFrame();
    private static native boolean nativeBeginSample(int sampleId, long cmdBuffer);
    private static native boolean nativeEndSample(long cmdBuffer);
    private static native FrameMetrics nativeGetFrameMetrics();
    private static native CounterResult[] nativeGetCounterResults();
    private static native boolean nativeEnableCounter(String counterName);
    private static native CounterInfo[] nativeGetAvailableCounters();
    private static native String nativeGetDeviceName();
    private static native boolean nativeIsSupported();
    private static native boolean nativeIsAMDGPU();
    private static native void nativeSetEnabled(boolean enabled);
    private static native String nativeGetLastError();

    private FSR3PerformanceHUD() {
        initializeGPUPerfAPI();
    }

    public static FSR3PerformanceHUD getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR3PerformanceHUD();
                }
            }
        }
        return instance;
    }

    public void setEnabled(boolean enabled) {
        this.enabled = enabled;
        if (enabled) {
            lastUpdateTime = System.currentTimeMillis();
        }
    }

    public boolean isEnabled() {
        return enabled;
    }

    public void setPosition(int x, int y) {
        this.posX = x;
        this.posY = y;
    }

    public void setScale(float scale) {
        this.scale = Math.max(0.5f, Math.min(2.0f, scale));
    }

    private void initializeGPUPerfAPI() {
        if (gpuPerfInitialized) {
            return;
        }
        if (!VulkanBackend.isInitialized()) {
            LOGGER.warn("GPUPerfAPI initialization skipped: Vulkan is not initialized");
            return;
        }

        long vkInstance = VulkanBackend.getInstance();
        long vkPhysicalDevice = VulkanBackend.getPhysicalDevice();
        long vkDevice = VulkanBackend.getDevice();
        if (vkInstance == 0 || vkPhysicalDevice == 0 || vkDevice == 0) {
            LOGGER.error("GPUPerfAPI initialization failed: incomplete Vulkan handles");
            return;
        }

        try {
            if (nativeInitialize(vkInstance, vkPhysicalDevice, vkDevice)) {
                gpuPerfInitialized = true;
                deviceName = nativeGetDeviceName();
                LOGGER.info("GPUPerfAPI initialized: {}", deviceName);

                CounterInfo[] counters = nativeGetAvailableCounters();
                if (counters != null && counters.length > 0) {
                    LOGGER.info("Available counters: {}", counters.length);
                    nativeEnableCounter("GPU Time");
                    nativeEnableCounter("VALU Util %");
                    nativeEnableCounter("L2 Cache Hit Rate");
                }
            } else {
                LOGGER.error("GPUPerfAPI initialization failed: {}", nativeGetLastError());
            }
        } catch (UnsatisfiedLinkError e) {
            LOGGER.error("Native library not loaded: {}", e.getMessage());
        } catch (Exception e) {
            LOGGER.error("GPUPerfAPI initialization error: {}", e.getMessage());
        }
    }

    public static void shutdownInstance() {
        FSR3PerformanceHUD current = instance;
        if (current != null) {
            current.shutdown();
        }
    }

    public void shutdown() {
        if (!gpuPerfInitialized) {
            return;
        }
        try {
            nativeShutdown();
        } catch (UnsatisfiedLinkError e) {
            LOGGER.warn("GPUPerfAPI shutdown failed: {}", e.getMessage());
        } finally {
            gpuPerfInitialized = false;
            lastFrameMetrics = null;
        }
    }

    public void updatePerformanceData() {
        long currentTime = System.currentTimeMillis();

        if (currentTime - lastUpdateTime < UPDATE_INTERVAL_MS) {
            return;
        }

        lastUpdateTime = currentTime;

        FSR3Manager manager = FSR3Manager.getInstance();
        if (manager != null && manager.isInitialized()) {
            currentFPS = manager.getCurrentFPS();
            averageFPS = (currentFPS > 0) ? (EMA_ALPHA * currentFPS + (1.0f - EMA_ALPHA) * averageFPS) : averageFPS;
            frameTime = currentFPS > 0 ? 1000.0f / currentFPS : 0.0f;
            renderScale = manager.getRenderScale();
        }

        if (manager != null && manager.isInitialized()) {
            float[] upscalingStats = FSR3Upscaler.getUpscalingStats();
            if (upscalingStats != null && upscalingStats.length >= 1) {
                upscalingTime = upscalingStats[0];
            }

            float[] frameGenStats = FSR3Native.getFrameGenStats();
            if (frameGenStats != null && frameGenStats.length >= 1) {
                frameGenTime = frameGenStats[0];
            }
        }

        if (gpuPerfInitialized) {
            try {
                if (nativeBeginFrame()) {
                    lastFrameMetrics = nativeGetFrameMetrics();
                    nativeEndFrame();
                }
            } catch (Exception e) {
                LOGGER.error("Error collecting GPU metrics: {}", e.getMessage());
            }
        }
    }

    public void render(GuiGraphics guiGraphics, float partialTick) {
        if (!enabled) {
            return;
        }

        updatePerformanceData();

        renderBackground(guiGraphics);

        renderPerformanceStats(guiGraphics);
    }

    private void renderBackground(GuiGraphics guiGraphics) {
        int height = gpuPerfInitialized && lastFrameMetrics != null ? 165 : 140;

        fillGradient(guiGraphics, posX - 5, posY - 5,
                    posX + 220 + 5, posY + height + 5,
                    0xC0000000, 0xD0000000);

        fill(guiGraphics, posX - 5, posY - 5, posX + 220 + 5, posY + 15, 0xFF303030);
    }

    private void renderPerformanceStats(GuiGraphics guiGraphics) {
        int lineHeight = 12;
        int startY = posY + 20;

        drawText(guiGraphics, "FSR3 ", posX, posY + 2, COLOR_CYAN, true);

        int fpsColor = getFPSColor(currentFPS);
        drawText(guiGraphics, String.format("FPS: %.1f", currentFPS),
                posX, startY, fpsColor);

        drawText(guiGraphics, String.format(" FPS: %.1f", averageFPS),
                posX, startY + lineHeight, COLOR_WHITE);

        int frameTimeColor = getFrameTimeColor(frameTime);
        drawText(guiGraphics, String.format("FrameTime: %.2f ms", frameTime),
                posX, startY + lineHeight * 2, frameTimeColor);

        drawText(guiGraphics, String.format("Scale: %.0f%%", renderScale * 100),
                posX, startY + lineHeight * 3, COLOR_YELLOW);

        drawText(guiGraphics, String.format("Upscale: %.2f ms", upscalingTime),
                posX, startY + lineHeight * 4, COLOR_CYAN);

        String frameGenText = String.format("FrameGen: %.2f ms", frameGenTime);
        drawText(guiGraphics, frameGenText,
                posX, startY + lineHeight * 5, COLOR_GREEN);

        if (gpuPerfInitialized && lastFrameMetrics != null) {
            drawText(guiGraphics, String.format("GPU: %.2f ms", lastFrameMetrics.getGpuTime()),
                    posX, startY + lineHeight * 6, COLOR_CYAN);
            drawText(guiGraphics, String.format("VALU: %.0f%%", lastFrameMetrics.getValuUtilization() * 100),
                    posX, startY + lineHeight * 7, COLOR_CYAN);
        }

        String assessment = getPerformanceAssessment();
        int assessmentColor = getAssessmentColor(assessment);
        int statusLine = gpuPerfInitialized && lastFrameMetrics != null ? lineHeight * 8 : lineHeight * 6;
        drawText(guiGraphics, "Status: " + assessment,
                posX, startY + statusLine, assessmentColor);
    }

    private int getFPSColor(float fps) {
        if (fps >= 60) return COLOR_GREEN;
        if (fps >= 30) return COLOR_YELLOW;
        return COLOR_RED;
    }

    private int getFrameTimeColor(float frameTime) {
        if (frameTime <= FSR3Constants.FRAME_TIME_60FPS) return COLOR_GREEN;
        if (frameTime <= FSR3Constants.FRAME_TIME_30FPS) return COLOR_YELLOW;
        return COLOR_RED;
    }

    private String getPerformanceAssessment() {
        if (currentFPS >= 60) return "Excellent";
        if (currentFPS >= 30) return "Good";
        if (currentFPS >= 20) return "Fair";
        return "Poor";
    }

    private int getAssessmentColor(String assessment) {
        switch (assessment) {
            case "Excellent": return COLOR_GREEN;
            case "Good": return COLOR_YELLOW;
            case "Fair": return COLOR_ORANGE;
            default: return COLOR_RED;
        }
    }

    private void drawText(GuiGraphics guiGraphics, String text, int x, int y, int color) {
        drawText(guiGraphics, text, x, y, color, false);
    }

    private void drawText(GuiGraphics guiGraphics, String text, int x, int y, int color, boolean shadow) {
        guiGraphics.drawString(Minecraft.getInstance().font, text, x, y, color, shadow);
    }

    private void fill(GuiGraphics guiGraphics, int x1, int y1, int x2, int y2, int color) {
        guiGraphics.fill(x1, y1, x2, y2, color);
    }

    private void fillGradient(GuiGraphics guiGraphics, int x1, int y1, int x2, int y2, int color1, int color2) {
        guiGraphics.fillGradient(x1, y1, x2, y2, color1, color2);
    }

    public void toggle() {
        setEnabled(!enabled);
    }

    public void resetPosition() {
        setPosition(10, 10);
        setScale(1.0f);
    }

    public FrameMetrics getLastFrameMetrics() {
        return lastFrameMetrics;
    }

    public boolean isGPUPerfInitialized() {
        return gpuPerfInitialized;
    }

    public String getDeviceName() {
        return deviceName;
    }
}
