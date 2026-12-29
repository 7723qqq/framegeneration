package com.framegeneration.fsr3;

import com.framegeneration.fsr3.nativeapi.NativeFSR4;

class FSR3NativeFSR4Facade {
    private static final NativeFSR4 IMPL = new NativeFSR4();

    public static boolean initializeSystem() { return IMPL.initializeSystem(); }
    public static void cleanupSystem() { IMPL.cleanupSystem(); }
    public static boolean isSupported() { return IMPL.isSupported(); }
    public static boolean isAvailable() { return IMPL.isAvailable(); }
    public static long initialize(int width, int height, boolean useVulkan) { return IMPL.initialize(width, height, useVulkan); }
    public static void cleanup() { IMPL.cleanup(); }

    public static boolean executeAIUpscale(long colorTexture, long outputTexture,
                                          int srcWidth, int srcHeight,
                                          int dstWidth, int dstHeight) {
        return IMPL.executeAIUpscale(colorTexture, outputTexture, srcWidth, srcHeight, dstWidth, dstHeight);
    }

    public static boolean executeAIUpscale(long colorTexture, long outputTexture,
                                          int srcWidth, int srcHeight,
                                          int dstWidth, int dstHeight,
                                          boolean enableEdgeEnhancement, boolean enableColorCorrection) {
        return FSR3Native.nativeExecuteFSR4AIUpscale(colorTexture, outputTexture,
                                                     srcWidth, srcHeight,
                                                     dstWidth, dstHeight,
                                                     enableEdgeEnhancement, enableColorCorrection);
    }

    public static boolean initializeZeroCopy(int renderWidth, int renderHeight, int displayWidth, int displayHeight) {
        return FSR3Native.nativeInitializeFSR4ZeroCopy(renderWidth, renderHeight, displayWidth, displayHeight);
    }

    public static boolean cleanupZeroCopy() {
        return FSR3Native.nativeCleanupFSR4ZeroCopy();
    }

    public static boolean dispatchZeroCopy(com.framegeneration.fsr3.fsr4.FSR4Manager.FrameDescription description) {
        if (description == null) return false;
        var textures = description.textures();
        var camera = description.camera();
        return FSR3Native.dispatchFSR4ZeroCopy(
            textures.colorTexture(), textures.depthTexture(), textures.motionTexture(),
            textures.reactiveTexture(), textures.transparencyTexture(), textures.outputTexture(),
            textures.reactiveGlTexture(), textures.transparencyGlTexture(),
            description.jitterX(), description.jitterY(),
            description.motionVectorScaleX(), description.motionVectorScaleY(),
            description.sharpness(), description.deltaTimeMs(), description.reset(),
            description.preExposure(), camera.nearPlane(), camera.farPlane(),
            camera.verticalFovRadians(), description.frameIndex());
    }

    public static boolean executeAIUpscale(com.framegeneration.fsr3.fsr4.FSR4Manager.FrameDescription description) {
        if (description == null) return false;
        var textures = description.textures();
        var camera = description.camera();
        var transform = description.transform();
        return FSR3Native.executeFSR4AIUpscale(
            textures.colorTexture(), textures.depthTexture(), textures.motionTexture(),
            textures.exposureTexture(), textures.reactiveTexture(), textures.transparencyTexture(),
            textures.outputTexture(), textures.srcWidth(), textures.srcHeight(),
            textures.dstWidth(), textures.dstHeight(), description.jitterX(), description.jitterY(),
            description.motionVectorScaleX(), description.motionVectorScaleY(), description.frameIndex(),
            description.deltaTimeMs(), description.preExposure(), description.reset(),
            camera.nearPlane(), camera.farPlane(), camera.verticalFovRadians(),
            transform.position().x, transform.position().y, transform.position().z,
            transform.up().x, transform.up().y, transform.up().z,
            transform.right().x, transform.right().y, transform.right().z,
            transform.forward().x, transform.forward().y, transform.forward().z,
            description.enableEdgeEnhancement(), description.enableColorCorrection());
    }

    public static long dispatchPipeline(long pipeline, long colorTexture, long outputTexture) { return IMPL.dispatchPipeline(pipeline, colorTexture, outputTexture); }
    public static long createLightweightNNPipeline(int srcWidth, int srcHeight, int dstWidth, int dstHeight) { return IMPL.createLightweightNNPipeline(srcWidth, srcHeight, dstWidth, dstHeight); }
    public static boolean dispatchLightweightNN(long pipeline, long colorTexture, long outputTexture) { return IMPL.dispatchLightweightNN(pipeline, colorTexture, outputTexture); }
    public static boolean dispatchLightweightNN(long pipeline, long colorTexture, long outputTexture,
                                                  boolean enableEdgeEnhancement, boolean enableColorCorrection) {
        return FSR3Native.dispatchLightweightNN(pipeline, colorTexture, outputTexture,
                                                enableEdgeEnhancement, enableColorCorrection);
    }
    public static void destroyLightweightNNPipeline(long pipeline) { IMPL.destroyLightweightNNPipeline(pipeline); }
    public static long blendOutputs(long colorTexture, long outputTexture, float blendFactor) { return IMPL.blendOutputs(colorTexture, outputTexture, blendFactor); }
}
