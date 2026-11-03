package com.framegeneration.config;

import net.minecraftforge.common.ForgeConfigSpec;

/**
 * Central configuration hub for the FSR3 mod, backed by Forge's config system.
 *
 * <p>Defines all user-facing configuration entries (enable/disable FSR3, quality presets,
 * render scale, sharpness, frame generation, CAS, zero-copy mode, debug logging, etc.)
 * via {@link ForgeConfigSpec}. Provides static accessor and mutator methods that
 * gracefully degrade to sensible defaults when the config system is not yet available.</p>
 *
 * <p>Also contains the {@link FSR3Quality} and {@link FSRVersion} enums used throughout
 * the codebase for quality mode and version selection.</p>
 *
 * @since 1.0.0
 * @author FrameGeneration Team
 */
public class FSR3Config {
    public static final ForgeConfigSpec.Builder CLIENT_BUILDER = new ForgeConfigSpec.Builder();
    public static final ForgeConfigSpec CLIENT_CONFIG;

    public enum FSR3Quality {
        ULTRA_QUALITY(0.77f, "Ultra Quality"),
        QUALITY(0.67f, "Quality"),
        BALANCED(0.59f, "Balanced"),
        PERFORMANCE(0.50f, "Performance"),
        ULTRA_PERFORMANCE(0.33f, "Ultra Performance"),
        NATIVE(1.0f, "Native Resolution"),
        CUSTOM(1.0f, "Custom");

        private final float renderScale;
        private final String displayName;

        FSR3Quality(float renderScale, String displayName) {
            this.renderScale = renderScale;
            this.displayName = displayName;
        }

        public float getRenderScale() {
            return renderScale;
        }

        public String getDisplayName() {
            return displayName;
        }

        @Override
        public String toString() {
            return displayName;
        }

        public int getScaledDimension(int dimension) {
            return (int) Math.max(1, Math.round(dimension * renderScale));
        }

        public static FSR3Quality fromRenderScale(float scale) {
            float tolerance = 0.02f;
            for (FSR3Quality quality : values()) {
                if (quality == CUSTOM) continue;
                if (Math.abs(quality.renderScale - scale) < tolerance) {
                    return quality;
                }
            }
            return CUSTOM;
        }
    }

    public enum FSRVersion {
        OFF(0, "Off", "Disabled"),
        FSR1(1, "FSR 1.0", "FSR 1.0 (Spatial upscaling)"),
        FSR2(2, "FSR 2.0", "FSR 2.0 (Temporal upscaling)"),
        FSR3(3, "FSR 3.0", "FSR 3.0 (Temporal upscaling + Frame Generation)"),
        FSR4(4, "FSR 4.0", "FSR 4.0 (AI-powered upscaling)"),
        FSR3_1(6, "FSR 3.1", "FSR 3.1 (Decoupled Frame Generation)"),
        FSR3_1_5(7, "FSR 3.1.5", "FSR 3.1.5 (Optimized Ghosting Reduction)"),
        FSR4_1(9, "FSR 4.1", "FSR 4.1 (ML Upscaler)");

        private final int version;
        private final String shortName;
        private final String description;

        FSRVersion(int version, String shortName, String description) {
            this.version = version;
            this.shortName = shortName;
            this.description = description;
        }

        public int getVersion() {
            return version;
        }

        public String getShortName() {
            return shortName;
        }

        public String getDescription() {
            return description;
        }

        @Override
        public String toString() {
            return shortName;
        }

        public static FSRVersion fromVersion(int version) {
            for (FSRVersion v : values()) {
                if (v.version == version) {
                    return v;
                }
            }
            return FSR3;
        }
    }

    public static final ForgeConfigSpec.BooleanValue ENABLE_FSR3;

    public static final ForgeConfigSpec.EnumValue<FSR3Quality> FSR3_QUALITY;

    public static final ForgeConfigSpec.DoubleValue FSR3_RENDER_SCALE;

    public static final ForgeConfigSpec.DoubleValue FSR3_SHARPNESS;

    public static final ForgeConfigSpec.BooleanValue ENABLE_FSR3_FRAME_GEN;

    public static final ForgeConfigSpec.BooleanValue FSR3_DEBUG;

    public static final ForgeConfigSpec.BooleanValue ENABLE_ZERO_COPY;

    public static final ForgeConfigSpec.EnumValue<FSRVersion> FSR_VERSION;

    public static final ForgeConfigSpec.BooleanValue ENABLE_CAS;

    public static final ForgeConfigSpec.BooleanValue ENABLE_AUTO_FALLBACK;

    public static final ForgeConfigSpec.BooleanValue ENABLE_PROFILING;

    public static final ForgeConfigSpec.DoubleValue MOTION_SENSITIVITY;

    public static final ForgeConfigSpec.BooleanValue ENABLE_REACTIVE_MASK;

    public static final ForgeConfigSpec.BooleanValue ENABLE_UI_SEPARATION;

    private static final java.util.concurrent.atomic.AtomicReference<FSRVersion> runtimeFSRVersion =
        new java.util.concurrent.atomic.AtomicReference<>(FSRVersion.FSR3);
    private static final java.util.concurrent.atomic.AtomicReference<Float> runtimeMotionSensitivity =
        new java.util.concurrent.atomic.AtomicReference<>(0.5f);
    private static volatile boolean configInitialized = false;

    private static boolean isConfigAvailable() {
        try {
            if (FSR_VERSION == null || MOTION_SENSITIVITY == null) {
                return false;
            }
            FSR_VERSION.get();
            MOTION_SENSITIVITY.get();
            return true;
        } catch (Exception e) {
            return false;
        }
    }

    static {
        CLIENT_BUILDER.push("fsr3");

        ENABLE_FSR3 = CLIENT_BUILDER
                .comment("Enable or disable FSR3 upscaling technology")
                .define("enableFSR3", true);

        FSR_VERSION = CLIENT_BUILDER
                .comment("FSR version to use (0=Off, 1=FSR1, 2=FSR2, 3=FSR3, 4=FSR4)")
                .defineEnum("fsrVersion", FSRVersion.FSR3);

        FSR3_QUALITY = CLIENT_BUILDER
                .comment("FSR3 quality preset")
                .defineEnum("fsr3Quality", FSR3Quality.ULTRA_QUALITY);

        FSR3_RENDER_SCALE = CLIENT_BUILDER
                .comment("Render scale factor (0.5 = 50% resolution, 1.0 = 100%, 2.0 = 200%)")
                .defineInRange("fsr3RenderScale", 0.77, 0.5, 2.0);

        FSR3_SHARPNESS = CLIENT_BUILDER
                .comment("Sharpness factor (0.0 = none, 1.0 = maximum). Recommended: 0.2-0.3 for Ultra Quality, 0.3-0.4 for Quality")
                .defineInRange("fsr3Sharpness", 0.25, 0.0, 1.0);

        ENABLE_CAS = CLIENT_BUILDER
                .comment("Enable CAS (Contrast Adaptive Sharpening) for improved image quality")
                .define("enableCAS", true);

        ENABLE_FSR3_FRAME_GEN = CLIENT_BUILDER
                .comment("Enable FSR3 frame generation (experimental)")
                .define("enableFSR3FrameGeneration", false);

        ENABLE_AUTO_FALLBACK = CLIENT_BUILDER
                .comment("Enable automatic fallback when GPU does not support required features")
                .define("enableAutoFallback", true);

        ENABLE_PROFILING = CLIENT_BUILDER
                .comment("Enable performance profiling and statistics collection")
                .define("enableProfiling", false);

        MOTION_SENSITIVITY = CLIENT_BUILDER
                .comment("Motion sensitivity for frame generation (0.0 = low, 1.0 = high)")
                .defineInRange("motionSensitivity", 0.5, 0.0, 1.0);

        ENABLE_ZERO_COPY = CLIENT_BUILDER
                .comment("Enable zero-copy mode for better performance (requires GL_EXT_memory_object and GL_EXT_semaphore extensions)")
                .define("enableZeroCopy", true);

        FSR3_DEBUG = CLIENT_BUILDER
                .comment("Enable debug logging for FSR3")
                .define("fsr3Debug", false);

        ENABLE_REACTIVE_MASK = CLIENT_BUILDER
                .comment("Enable reactive mask for transparency detection")
                .define("enableReactiveMask", true);

        ENABLE_UI_SEPARATION = CLIENT_BUILDER
                .comment("Enable UI separation for better UI rendering with FSR")
                .define("enableUISeparation", true);

        CLIENT_BUILDER.pop();

        CLIENT_CONFIG = CLIENT_BUILDER.build();
    }

    public static void register(net.minecraftforge.fml.ModLoadingContext context) {
        context.registerConfig(net.minecraftforge.fml.config.ModConfig.Type.CLIENT, CLIENT_CONFIG);
    }

    public static float getRenderScaleForQuality(FSR3Quality quality) {
        return quality.getRenderScale();
    }

    public static float getSharpnessForQuality(FSR3Quality quality) {
        switch (quality) {
            case ULTRA_PERFORMANCE:
                return 0.60f;
            case PERFORMANCE:
                return 0.50f;
            case BALANCED:
                return 0.40f;
            case QUALITY:
                return 0.30f;
            case ULTRA_QUALITY:
                return 0.20f;
            case NATIVE:
                return 0.10f;
            case CUSTOM:
            default:
                return 0.25f;
        }
    }

    public static boolean isFSR3Enabled() {
        if (isConfigAvailable()) {
            return ENABLE_FSR3.get();
        }
        return true;
    }

    public static boolean isEnabled() {
        return isFSR3Enabled();
    }

    public static boolean isZeroCopyEnabled() {
        if (isConfigAvailable()) {
            return ENABLE_ZERO_COPY.get();
        }
        return true;
    }

    public static FSR3Quality getQuality() {
        if (isConfigAvailable()) {
            return FSR3_QUALITY.get();
        }
        return FSR3Quality.QUALITY;
    }

    public static float getRenderScale() {
        if (isConfigAvailable()) {
            return (float) (double) FSR3_RENDER_SCALE.get();
        }
        return 0.77f;
    }

    public static float getSharpness() {
        if (isConfigAvailable()) {
            return (float) (double) FSR3_SHARPNESS.get();
        }
        return 0.25f;
    }

    public static boolean isFrameGenerationEnabled() {
        if (isConfigAvailable()) {
            return ENABLE_FSR3_FRAME_GEN.get();
        }
        return false;
    }

    public static boolean isDebugEnabled() {
        if (isConfigAvailable()) {
            return FSR3_DEBUG.get();
        }
        return false;
    }

    public static boolean isCASEnabled() {
        if (isConfigAvailable()) {
            return ENABLE_CAS.get();
        }
        return true;
    }

    public static boolean isAutoFallbackEnabled() {
        if (isConfigAvailable()) {
            return ENABLE_AUTO_FALLBACK.get();
        }
        return true;
    }

    public static boolean isProfilingEnabled() {
        if (isConfigAvailable()) {
            return ENABLE_PROFILING.get();
        }
        return false;
    }

    public static boolean isReactiveMaskEnabled() {
        if (isConfigAvailable()) {
            return ENABLE_REACTIVE_MASK.get();
        }
        return true;
    }

    public static boolean isUISeparationEnabled() {
        if (isConfigAvailable()) {
            return ENABLE_UI_SEPARATION.get();
        }
        return true;
    }

    public static float getMotionSensitivity() {
        if (isConfigAvailable()) {
            return (float) (double) MOTION_SENSITIVITY.get();
        }
        return runtimeMotionSensitivity.get();
    }

    public static FSRVersion getFSRVersionEnum() {
        if (isConfigAvailable()) {
            return FSR_VERSION.get();
        }
        return runtimeFSRVersion.get();
    }

    public static FSR3Quality getQualityMode() {
        return getQuality();
    }

    public static boolean isDepthInverted() {
        return true;
    }

    private FSR3Config() {
    }

    private static final class InstanceHolder {
        private static final FSR3Config INSTANCE = new FSR3Config();
    }

    public static FSR3Config getInstance() {
        return InstanceHolder.INSTANCE;
    }

    public static void setEnabled(boolean enabled) {
        setFSR3Enabled(enabled);
    }

    public static void setFSR3Enabled(boolean enabled) {
        if (isConfigAvailable()) {
            ENABLE_FSR3.set(enabled);
        }
    }

    public static void setFrameGenerationEnabled(boolean enabled) {
        if (isConfigAvailable()) {
            ENABLE_FSR3_FRAME_GEN.set(enabled);
        }
    }

    public static void setQuality(FSR3Quality quality) {
        if (isConfigAvailable()) {
            FSR3_QUALITY.set(quality);
        }
    }

    public static void setRenderScale(double scale) {
        if (isConfigAvailable()) {
            FSR3_RENDER_SCALE.set(scale);
        }
    }

    public static void setSharpness(double sharpness) {
        if (isConfigAvailable()) {
            FSR3_SHARPNESS.set(sharpness);
        }
    }

    public static void setDebugEnabled(boolean debug) {
        if (isConfigAvailable()) {
            FSR3_DEBUG.set(debug);
        }
    }

    public static void setZeroCopyEnabled(boolean enabled) {
        if (isConfigAvailable()) {
            ENABLE_ZERO_COPY.set(enabled);
        }
    }

    public static void setCASEnabled(boolean enabled) {
        if (isConfigAvailable()) {
            ENABLE_CAS.set(enabled);
        }
    }

    public static void setAutoFallbackEnabled(boolean enabled) {
        if (isConfigAvailable()) {
            ENABLE_AUTO_FALLBACK.set(enabled);
        }
    }

    public static void setProfilingEnabled(boolean enabled) {
        if (isConfigAvailable()) {
            ENABLE_PROFILING.set(enabled);
        }
    }

    public static void setReactiveMaskEnabled(boolean enabled) {
        if (isConfigAvailable()) {
            ENABLE_REACTIVE_MASK.set(enabled);
        }
    }

    public static void setUISeparationEnabled(boolean enabled) {
        if (isConfigAvailable()) {
            ENABLE_UI_SEPARATION.set(enabled);
        }
    }

    public static void setMotionSensitivity(double sensitivity) {
        double clamped = Math.max(0.0, Math.min(1.0, sensitivity));
        runtimeMotionSensitivity.set((float) clamped);
        if (isConfigAvailable()) {
            MOTION_SENSITIVITY.set(clamped);
        }
    }

    public static void setFSRVersionEnum(FSRVersion version) {
        runtimeFSRVersion.set(version);
        if (isConfigAvailable()) {
            FSR_VERSION.set(version);
        }
    }

    public static boolean isDebugMode() {
        return isDebugEnabled();
    }

    public FSR3Quality getQualityPreset() {
        return getQuality();
    }

    public void setQualityPreset(FSR3Quality quality) {
        setQuality(quality);
    }

    // Resolution state - thread safety contract:
    // - All WRITERS must use synchronized(resolutionLock) (see setRenderResolution/setDisplayResolution)
    // - All READERS must use synchronized(resolutionLock) (see getRenderWidth/getRenderHeight/etc.)
    // - synchronized already provides happens-before guarantees, so volatile is not needed here.
    private static int renderWidth = 0;
    private static int renderHeight = 0;
    private static int displayWidth = 0;
    private static int displayHeight = 0;
    private static final Object resolutionLock = new Object();

    public static void setRenderResolution(int width, int height) {
        synchronized (resolutionLock) {
            renderWidth = width;
            renderHeight = height;
        }
    }

    public static void setDisplayResolution(int width, int height) {
        synchronized (resolutionLock) {
            displayWidth = width;
            displayHeight = height;
        }
    }

    public static int getRenderWidth() {
        synchronized (resolutionLock) {
            return renderWidth;
        }
    }

    public static int getRenderHeight() {
        synchronized (resolutionLock) {
            return renderHeight;
        }
    }

    public static int getDisplayWidth() {
        synchronized (resolutionLock) {
            return displayWidth;
        }
    }

    public static int getDisplayHeight() {
        synchronized (resolutionLock) {
            return displayHeight;
        }
    }

    private static volatile boolean vulkanPresentEnabled = true;
    private static volatile boolean vsyncEnabled = true;
    private static final Object vulkanLock = new Object();

    public static boolean isVulkanPresentEnabled() {
        return vulkanPresentEnabled;
    }

    public static void setVulkanPresentEnabled(boolean enabled) {
        vulkanPresentEnabled = enabled;
    }

    public static boolean isVSyncEnabled() {
        return vsyncEnabled;
    }

    public static void setVSyncEnabled(boolean enabled) {
        vsyncEnabled = enabled;
    }

    public static int getFSRVersion() {
        return getFSRVersionEnum().getVersion();
    }

    public static void setFSRVersion(int version) {
        setFSRVersionEnum(FSRVersion.fromVersion(version));
    }

    public static String getFSRVersionName() {
        return getFSRVersionEnum().getDescription();
    }
}
