package com.framegeneration.fsr3.state;

import com.framegeneration.config.FSR3Config;

/**
 * Immutable snapshot of FSR3 subsystem state.
 * Thread-safe via immutable + volatile reference swap pattern.
 * All Managers read from this single source of truth.
 */
public final class FSR3State {
    // Rendering configuration
    public final int renderWidth;
    public final int renderHeight;
    public final int displayWidth;
    public final int displayHeight;
    public final float sharpness;
    public final float renderScale;
    public final FSR3Config.FSR3Quality qualityMode;
    public final int fsrVersion;

    // State flags
    public final boolean enabled;
    public final boolean initialized;
    public final boolean frameGenerationEnabled;

    // Vulkan handles
    public final long vkInstance;
    public final long vkPhysicalDevice;
    public final long vkDevice;
    public final long fsr3Context;

    // Performance stats (snapshot)
    public final float averageFrameTime;
    public final float currentFPS;

    public static final FSR3State DEFAULT = new Builder().build();

    private FSR3State(Builder b) {
        this.renderWidth = b.renderWidth;
        this.renderHeight = b.renderHeight;
        this.displayWidth = b.displayWidth;
        this.displayHeight = b.displayHeight;
        this.sharpness = b.sharpness;
        this.renderScale = b.renderScale;
        this.qualityMode = b.qualityMode;
        this.fsrVersion = b.fsrVersion;
        this.enabled = b.enabled;
        this.initialized = b.initialized;
        this.frameGenerationEnabled = b.frameGenerationEnabled;
        this.vkInstance = b.vkInstance;
        this.vkPhysicalDevice = b.vkPhysicalDevice;
        this.vkDevice = b.vkDevice;
        this.fsr3Context = b.fsr3Context;
        this.averageFrameTime = b.averageFrameTime;
        this.currentFPS = b.currentFPS;
    }

    public static Builder builder() { return new Builder(); }

    public Builder toBuilder() {
        return new Builder()
            .renderWidth(this.renderWidth)
            .renderHeight(this.renderHeight)
            .displayWidth(this.displayWidth)
            .displayHeight(this.displayHeight)
            .sharpness(this.sharpness)
            .renderScale(this.renderScale)
            .qualityMode(this.qualityMode)
            .fsrVersion(this.fsrVersion)
            .enabled(this.enabled)
            .initialized(this.initialized)
            .frameGenerationEnabled(this.frameGenerationEnabled)
            .vkInstance(this.vkInstance)
            .vkPhysicalDevice(this.vkPhysicalDevice)
            .vkDevice(this.vkDevice)
            .fsr3Context(this.fsr3Context)
            .averageFrameTime(this.averageFrameTime)
            .currentFPS(this.currentFPS);
    }

    /** Returns true when FSR3 is enabled, initialized, and has a valid native context. */
    public boolean isReady() { return enabled && initialized && fsr3Context != 0; }

    /** Returns true when all three Vulkan handles are non-zero. */
    public boolean hasValidVulkan() { return vkInstance != 0 && vkPhysicalDevice != 0 && vkDevice != 0; }

    public static class Builder {
        // All fields with defaults
        int renderWidth = 1280, renderHeight = 720;
        int displayWidth = 1920, displayHeight = 1080;
        float sharpness = 0.0f;
        float renderScale = 0.67f;
        FSR3Config.FSR3Quality qualityMode = FSR3Config.FSR3Quality.QUALITY;
        int fsrVersion = 3;
        boolean enabled = false, initialized = false, frameGenerationEnabled = false;
        long vkInstance = 0, vkPhysicalDevice = 0, vkDevice = 0, fsr3Context = 0;
        float averageFrameTime = 0.0f, currentFPS = 0.0f;

        public Builder renderWidth(int v) { this.renderWidth = v; return this; }
        public Builder renderHeight(int v) { this.renderHeight = v; return this; }
        public Builder displayWidth(int v) { this.displayWidth = v; return this; }
        public Builder displayHeight(int v) { this.displayHeight = v; return this; }
        public Builder sharpness(float v) { this.sharpness = v; return this; }
        public Builder renderScale(float v) { this.renderScale = v; return this; }
        public Builder qualityMode(FSR3Config.FSR3Quality v) { this.qualityMode = v; return this; }
        public Builder fsrVersion(int v) { this.fsrVersion = v; return this; }
        public Builder enabled(boolean v) { this.enabled = v; return this; }
        public Builder initialized(boolean v) { this.initialized = v; return this; }
        public Builder frameGenerationEnabled(boolean v) { this.frameGenerationEnabled = v; return this; }
        public Builder vkInstance(long v) { this.vkInstance = v; return this; }
        public Builder vkPhysicalDevice(long v) { this.vkPhysicalDevice = v; return this; }
        public Builder vkDevice(long v) { this.vkDevice = v; return this; }
        public Builder fsr3Context(long v) { this.fsr3Context = v; return this; }
        public Builder averageFrameTime(float v) { this.averageFrameTime = v; return this; }
        public Builder currentFPS(float v) { this.currentFPS = v; return this; }

        public FSR3State build() { return new FSR3State(this); }
    }
}
