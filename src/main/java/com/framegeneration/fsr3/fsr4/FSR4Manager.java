package com.framegeneration.fsr3.fsr4;

import com.framegeneration.config.FSR3Config;
import com.framegeneration.fsr3.FSR3CameraJitter;
import com.framegeneration.fsr3.FSR3Native;
import com.mojang.logging.LogUtils;
import org.slf4j.Logger;

/** Owns the FSR4 Vulkan context used by the zero-copy render pipeline. */
public class FSR4Manager {
    private static final Logger LOGGER = LogUtils.getLogger();
    private static volatile FSR4Manager instance;
    private static final Object LOCK = new Object();

    public static FSR4Manager getInstance() {
        if (instance == null) {
            synchronized (LOCK) {
                if (instance == null) {
                    instance = new FSR4Manager();
                }
            }
        }
        return instance;
    }

    private volatile boolean initialized;
    private int requestedVersion;
    private int srcWidth;
    private int srcHeight;
    private int dstWidth;
    private int dstHeight;
    private volatile FSR4Mode currentMode = FSR4Mode.DISABLED;
    private volatile String fallbackReason = "";
    private final FSR4Config config = new FSR4Config();

    protected FSR4Manager() {
    }

    public enum FSR4Mode {
        DISABLED(0, "Disabled"),
        VULKAN(1, "Vulkan (ML or non-ML shader fallback)");

        private final int id;
        private final String name;

        FSR4Mode(int id, String name) {
            this.id = id;
            this.name = name;
        }

        public int getId() {
            return id;
        }

        public String getName() {
            return name;
        }
    }

    public static class FSR4Config {
        public boolean useOfficialSDK = true;
        public boolean enableEdgeEnhancement = true;
        public boolean enableColorCorrection = true;
        public boolean enableDetailBoost = true;
        public float sharpness = 0.5f;
        public float denoiseStrength = 0.3f;
        public float detailBoost = 0.2f;
        public float aiConfidence = 0.8f;
        public int qualityMode = 1;

        public void updateFromFSR3Config() {
            this.sharpness = FSR3Config.getSharpness();
            this.qualityMode = FSR3Config.getQualityMode().ordinal();
        }
    }

    /** All image handles and dimensions consumed by either FSR4 entry point. */
    public record TextureSet(
            long colorTexture,
            long depthTexture,
            long motionTexture,
            long exposureTexture,
            long reactiveTexture,
            long transparencyTexture,
            long outputTexture,
            int reactiveGlTexture,
            int transparencyGlTexture,
            int srcWidth,
            int srcHeight,
            int dstWidth,
            int dstHeight) {
        private boolean hasRequiredTextures() {
            return colorTexture != 0 && depthTexture != 0 && motionTexture != 0
                && reactiveTexture != 0 && transparencyTexture != 0 && outputTexture != 0;
        }

        private boolean hasValidDimensions() {
            return srcWidth > 0 && srcHeight > 0 && dstWidth > 0 && dstHeight > 0;
        }
    }

    /** The same frame description is accepted by zero-copy dispatch and the independent AI API. */
    public record FrameDescription(
            TextureSet textures,
            long frameIndex,
            float jitterX,
            float jitterY,
            float motionVectorScaleX,
            float motionVectorScaleY,
            float deltaTimeMs,
            float preExposure,
            float sharpness,
            boolean reset,
            FSR3CameraJitter.CameraParameters camera,
            FSR3CameraJitter.CameraTransform transform,
            boolean enableEdgeEnhancement,
            boolean enableColorCorrection) {

        public static FrameDescription fromSnapshot(
                TextureSet textures,
                FSR3CameraJitter.FrameSnapshot snapshot,
                float motionVectorScaleX,
                float motionVectorScaleY,
                float deltaTimeMs,
                float preExposure,
                float sharpness,
                boolean enableEdgeEnhancement,
                boolean enableColorCorrection) {
            if (snapshot == null) {
                throw new IllegalArgumentException("Frame snapshot is required");
            }
            return new FrameDescription(
                textures, snapshot.frameId(), snapshot.jitterX(), snapshot.jitterY(),
                motionVectorScaleX, motionVectorScaleY, deltaTimeMs, preExposure, sharpness,
                snapshot.reset(), snapshot.camera(), snapshot.transform(),
                enableEdgeEnhancement, enableColorCorrection);
        }

        private boolean hasValidCamera() {
            return camera != null && camera.valid()
                && Float.isFinite(camera.nearPlane()) && camera.nearPlane() > 0.0f
                && (camera.farPlane() > camera.nearPlane() || camera.farPlane() == Float.POSITIVE_INFINITY)
                && camera.verticalFovRadians() > 0.0f && camera.verticalFovRadians() < (float) Math.PI
                && transform != null && transform.position() != null && transform.up() != null
                && transform.right() != null && transform.forward() != null;
        }

        private boolean isValidCommon() {
            return textures != null && textures.hasRequiredTextures() && textures.hasValidDimensions()
                && frameIndex >= 0
                && Float.isFinite(jitterX) && Float.isFinite(jitterY)
                && Float.isFinite(motionVectorScaleX) && Float.isFinite(motionVectorScaleY)
                && motionVectorScaleX != 0.0f && motionVectorScaleY != 0.0f
                && Float.isFinite(deltaTimeMs) && deltaTimeMs >= 0.0f
                && Float.isFinite(preExposure) && preExposure > 0.0f
                && Float.isFinite(sharpness) && sharpness >= 0.0f
                && hasValidCamera();
        }

        public boolean isValidForZeroCopy() {
            return isValidCommon() && textures.reactiveGlTexture() > 0 && textures.transparencyGlTexture() > 0;
        }

        public boolean isValidForAI() {
            return isValidCommon();
        }
    }

    /** Initializes FSR4 after the shared zero-copy images and timeline exist. */
    public synchronized boolean initialize(
            int version, int srcWidth, int srcHeight, int dstWidth, int dstHeight) {
        if (initialized) {
            return requestedVersion == version
                && this.srcWidth == srcWidth && this.srcHeight == srcHeight
                && this.dstWidth == dstWidth && this.dstHeight == dstHeight;
        }
        if ((version != 4 && version != 9)
                || srcWidth <= 0 || srcHeight <= 0 || dstWidth <= 0 || dstHeight <= 0) {
            fallbackReason = "Invalid FSR4 version or dimensions";
            LOGGER.error("[FSR4] {}", fallbackReason);
            return false;
        }

        try {
            if (!FSR3Native.isFSR4VersionSupported(version)) {
                fallbackReason = version == 4
                    ? "FSR4 requires an AMD RDNA4 GPU"
                    : "FSR4.1 requires an AMD RDNA4 or RDNA3 GPU";
                LOGGER.warn("[FSR4] {}", fallbackReason);
                return false;
            }
            if (!FSR3Native.FSR4Facade.initializeZeroCopy(srcWidth, srcHeight, dstWidth, dstHeight)) {
                fallbackReason = "Native FSR4 Vulkan context initialization failed";
                LOGGER.error("[FSR4] {}", fallbackReason);
                return false;
            }
        } catch (UnsatisfiedLinkError | RuntimeException e) {
            fallbackReason = "FSR4 initialization failed: " + e.getMessage();
            LOGGER.error("[FSR4] {}", fallbackReason, e);
            return false;
        }

        this.requestedVersion = version;
        this.srcWidth = srcWidth;
        this.srcHeight = srcHeight;
        this.dstWidth = dstWidth;
        this.dstHeight = dstHeight;
        this.currentMode = FSR4Mode.VULKAN;
        this.fallbackReason = "";
        this.initialized = true;
        config.updateFromFSR3Config();
        LOGGER.info("[FSR4] Active version={}, {}x{} -> {}x{}",
            version == 9 ? "4.1" : "4.0", srcWidth, srcHeight, dstWidth, dstHeight);
        return true;
    }

    /** Records FSR4 work in the existing zero-copy command buffer and timeline submission. */
    public boolean dispatchUpscale(FrameDescription description) {
        if (!initialized || currentMode != FSR4Mode.VULKAN || description == null
                || !description.isValidForZeroCopy()) {
            fallbackReason = "FSR4 zero-copy dispatch inputs are incomplete";
            LOGGER.error("[FSR4] {}", fallbackReason);
            return false;
        }

        try {
            boolean success = FSR3Native.FSR4Facade.dispatchZeroCopy(description);
            if (!success) {
                fallbackReason = "Native FSR4 zero-copy dispatch failed";
                LOGGER.error("[FSR4] {}", fallbackReason);
            }
            return success;
        } catch (UnsatisfiedLinkError | RuntimeException e) {
            fallbackReason = "FSR4 zero-copy dispatch failed: " + e.getMessage();
            LOGGER.error("[FSR4] {}", fallbackReason, e);
            return false;
        }
    }

    /** Uses the independent ML context without substituting the zero-copy Vulkan context. */
    public boolean executeAIUpscale(FrameDescription description) {
        if (description == null || !description.isValidForAI()) {
            LOGGER.error("[FSR4] Independent AI dispatch inputs are incomplete");
            return false;
        }
        try {
            return FSR3Native.FSR4Facade.executeAIUpscale(description);
        } catch (UnsatisfiedLinkError | RuntimeException e) {
            LOGGER.error("[FSR4] Independent AI dispatch failed: {}", e.getMessage(), e);
            return false;
        }
    }

    /** Keeps ownership and dimensions intact when native cleanup fails. */
    public synchronized boolean cleanup() {
        if (!initialized) {
            return true;
        }
        final boolean released;
        try {
            released = FSR3Native.FSR4Facade.cleanupZeroCopy();
        } catch (UnsatisfiedLinkError | RuntimeException e) {
            fallbackReason = "FSR4 cleanup failed: " + e.getMessage();
            LOGGER.error("[FSR4] {}", fallbackReason, e);
            return false;
        }
        if (!released) {
            fallbackReason = "Native FSR4 Vulkan context cleanup failed";
            LOGGER.error("[FSR4] {}", fallbackReason);
            return false;
        }

        initialized = false;
        requestedVersion = 0;
        srcWidth = srcHeight = dstWidth = dstHeight = 0;
        currentMode = FSR4Mode.DISABLED;
        fallbackReason = "";
        LOGGER.info("[FSR4] Vulkan context released before zero-copy teardown");
        return true;
    }

    public FSR4Mode getCurrentMode() {
        return currentMode;
    }

    public FSR4Mode getBestAvailableMode() {
        return currentMode;
    }

    public String getFallbackReason() {
        return fallbackReason;
    }

    public boolean isInitialized() {
        return initialized;
    }

    public int getRequestedVersion() {
        return requestedVersion;
    }

    public void updateConfig() {
        config.updateFromFSR3Config();
    }
}
