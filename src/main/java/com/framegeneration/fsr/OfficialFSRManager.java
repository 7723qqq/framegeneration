package com.framegeneration.fsr;

import com.framegeneration.config.FSR3Config;
import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Manager;
import com.framegeneration.render.FSRRenderer;
import net.minecraft.client.Minecraft;

/**
 * Official FSR Manager - Integrates AMD FidelityFX SDK into Minecraft
 *
 * This class manages the integration of the official AMD FidelityFX SDK
 * that we've directly integrated into our codebase, providing a seamless
 * bridge between Minecraft's rendering pipeline and the official FSR algorithms.
 *
 * Copyright (c) 2023 Advanced Micro Devices, Inc. All rights reserved.
 * Modified for Minecraft FSR integration by framegeneration project
 */
public class OfficialFSRManager {

    private static class Holder {
        private static final OfficialFSRManager INSTANCE = new OfficialFSRManager();
    }

    private FSRAdapter fsrAdapter;
    private boolean enabled = false;
    private boolean initialized = false;
    private FSRAdapter.FSRVersion currentVersion;
    private FSRAdapter.FSRQuality currentQuality;
    private float currentSharpness;

    private long totalFramesProcessed = 0;
    private float averageFrameTime = 0.0f;
    private float maxFrameTime = 0.0f;
    private float minFrameTime = Float.MAX_VALUE;

    private boolean syncWithFSR3Config = true;

    public static OfficialFSRManager getInstance() {
        return Holder.INSTANCE;
    }

    private OfficialFSRManager() {
        // Initialize with default settings
        currentVersion = FSRAdapter.FSRVersion.AUTO;
        currentQuality = FSRAdapter.FSRQuality.BALANCED;
        currentSharpness = 0.5f;

        // Create FSR adapter instance
        fsrAdapter = new FSRAdapter();

        // Set up event listener
        fsrAdapter.setListener(new FSRAdapter.FSRAdapterListener() {
            @Override
            public void onError(String message) {
                FSR3Logger.error("[OfficialFSR] " + message);
            }

            @Override
            public void onInfo(String message) {
                FSR3Logger.info("[OfficialFSR] " + message);
            }

            @Override
            public void onFrameProcessed(float frameTimeMs) {
                updatePerformanceStats(frameTimeMs);
                totalFramesProcessed++;
            }
        });
    }

    /**
     * Initialize the official FSR integration
     */
    public boolean initialize() {
        if (initialized) {
            return true;
        }

        FSR3Logger.info("Initializing Official FSR Manager...");

        // Check Vulkan support
        if (!FSRAdapter.checkVulkanSupport()) {
            FSR3Logger.warn("Vulkan not supported, falling back to software rendering");
            // We can still initialize but with limited functionality
        }

        // Auto-detect best settings if needed
        if (currentVersion == FSRAdapter.FSRVersion.AUTO) {
            currentVersion = FSRAdapter.detectBestVersion();
            FSR3Logger.info("Auto-detected FSR version: " + currentVersion);
        }

        if (currentQuality == FSRAdapter.FSRQuality.BALANCED) {
            currentQuality = FSRAdapter.getRecommendedQuality();
            FSR3Logger.info("Auto-detected quality: " + currentQuality);
        }

        // Initialize the FSR adapter
        boolean success = fsrAdapter.initialize(currentVersion, currentQuality, currentSharpness);

        if (success) {
            initialized = true;
            enabled = true;
            FSR3Logger.info("Official FSR Manager initialized successfully");

            // Sync with existing FSR3 configuration if available
            if (syncWithFSR3Config) {
                syncWithFSR3Configuration();
            }
        } else {
            FSR3Logger.error("Failed to initialize Official FSR Manager");
        }

        return success;
    }

    /**
     * Process a frame with official FSR upscaling
     */
    public boolean processFrame(int inputTexture, int outputTexture, int width, int height) {
        if (!enabled || !initialized || !fsrAdapter.isInitialized()) {
            return false;
        }

        try {
            return fsrAdapter.processFrame(inputTexture, outputTexture);
        } catch (Exception e) {
            FSR3Logger.error("Error processing frame with official FSR: " + e.getMessage());
            return false;
        }
    }

    /**
     * Enable or disable official FSR processing
     */
    public void setEnabled(boolean enabled) {
        this.enabled = enabled;

        if (enabled && !initialized) {
            initialize();
        }

        FSR3Logger.info("Official FSR " + (enabled ? "enabled" : "disabled"));
    }

    /**
     * Update FSR configuration
     */
    public boolean updateConfiguration(FSRAdapter.FSRVersion version, FSRAdapter.FSRQuality quality, float sharpness) {
        this.currentVersion = version;
        this.currentQuality = quality;
        this.currentSharpness = sharpness;

        if (initialized && fsrAdapter.isInitialized()) {
            boolean result = fsrAdapter.updateConfig(version, quality, sharpness);
            if (!result) {
                FSR3Logger.warn("Failed to update FSR adapter configuration");
                return false;
            }
        }

        FSR3Logger.info("Official FSR configuration updated: Version=" + version +
                       ", Quality=" + quality + ", Sharpness=" + sharpness);
        return true;
    }

    /**
     * Sync with existing FSR3 configuration
     */
    private void syncWithFSR3Configuration() {
        try {
            // Get current FSR3 configuration
            FSR3Config config = FSR3Config.getInstance();
            if (config != null) {
                // Map FSR3 quality settings to official FSR quality
                FSRAdapter.FSRQuality mappedQuality = mapFSR3QualityToOfficial(config.getQualityMode().ordinal());

                // Map FSR3 config version to adapter version
                FSRAdapter.FSRVersion mappedVersion = mapConfigVersionToAdapter(config.getFSRVersionEnum());

                // Update our configuration
                updateConfiguration(mappedVersion, mappedQuality, config.getSharpness());

                FSR3Logger.info("Synced Official FSR with FSR3 configuration");
            }
        } catch (Exception e) {
            FSR3Logger.warn("Could not sync with FSR3 configuration: " + e.getMessage());
        }
    }

    private FSRAdapter.FSRVersion mapConfigVersionToAdapter(com.framegeneration.config.FSR3Config.FSRVersion configVersion) {
        switch (configVersion) {
            case FSR1: return FSRAdapter.FSRVersion.FSR1;
            case FSR2: return FSRAdapter.FSRVersion.FSR2;
            case FSR3: return FSRAdapter.FSRVersion.FSR3;
            default: return FSRAdapter.FSRVersion.AUTO;
        }
    }

    /**
     * Map FSR3 quality settings to official FSR quality
     */
    private FSRAdapter.FSRQuality mapFSR3QualityToOfficial(int fsr3Quality) {
        switch (fsr3Quality) {
            case 0: // Ultra Quality
                return FSRAdapter.FSRQuality.ULTRA_QUALITY;
            case 1: // Quality
                return FSRAdapter.FSRQuality.QUALITY;
            case 2: // Balanced
                return FSRAdapter.FSRQuality.BALANCED;
            case 3: // Performance
                return FSRAdapter.FSRQuality.PERFORMANCE;
            default:
                return FSRAdapter.FSRQuality.BALANCED;
        }
    }

    /**
     * Update performance statistics
     */
    private void updatePerformanceStats(float frameTimeMs) {
        // Update average (moving average)
        averageFrameTime = (averageFrameTime * 0.9f) + (frameTimeMs * 0.1f);

        // Update min/max
        if (frameTimeMs < minFrameTime) {
            minFrameTime = frameTimeMs;
        }
        if (frameTimeMs > maxFrameTime) {
            maxFrameTime = frameTimeMs;
        }
    }

    /**
     * Get performance statistics
     */
    public PerformanceStats getPerformanceStats() {
        return new PerformanceStats(
            totalFramesProcessed,
            averageFrameTime,
            minFrameTime,
            maxFrameTime,
            fsrAdapter.getLastFrameTime(),
            fsrAdapter.getFrameCount()
        );
    }

    /**
     * Check if official FSR is available and ready
     */
    public boolean isAvailable() {
        return initialized && fsrAdapter.isInitialized() && fsrAdapter.isVulkanAvailable();
    }

    /**
     * Cleanup resources
     */
    public void cleanup() {
        if (fsrAdapter != null) {
            fsrAdapter.destroy();
        }
        initialized = false;
        enabled = false;
        FSR3Logger.info("Official FSR Manager cleaned up");
    }

    // Getters
    public boolean isEnabled() {
        return enabled && initialized;
    }

    public boolean isInitialized() {
        return initialized;
    }

    public FSRAdapter.FSRVersion getCurrentVersion() {
        return currentVersion;
    }

    public FSRAdapter.FSRQuality getCurrentQuality() {
        return currentQuality;
    }

    public float getCurrentSharpness() {
        return currentSharpness;
    }

    /**
     * Performance statistics container
     */
    public static class PerformanceStats {
        public final long totalFrames;
        public final float averageTimeMs;
        public final float minTimeMs;
        public final float maxTimeMs;
        public final float lastFrameTimeMs;
        public final int frameCount;

        public PerformanceStats(long totalFrames, float averageTimeMs, float minTimeMs,
                               float maxTimeMs, float lastFrameTimeMs, int frameCount) {
            this.totalFrames = totalFrames;
            this.averageTimeMs = averageTimeMs;
            this.minTimeMs = minTimeMs;
            this.maxTimeMs = maxTimeMs;
            this.lastFrameTimeMs = lastFrameTimeMs;
            this.frameCount = frameCount;
        }

        @Override
        public String toString() {
            return String.format(
                "Frames: %d, Avg: %.2fms, Min: %.2fms, Max: %.2fms, Last: %.2fms",
                totalFrames, averageTimeMs, minTimeMs, maxTimeMs, lastFrameTimeMs
            );
        }
    }
}
