package com.framegeneration.fsr3;

import com.framegeneration.fsr3.nativeapi.NativeDepth;

class FSR3NativeDepthFacade {
    private static final NativeDepth IMPL = new NativeDepth();

    public static boolean initialize(int width, int height, boolean useReverseZParam) { return IMPL.initialize(width, height, useReverseZParam); }
    public static void cleanup() { IMPL.cleanup(); }
    public static void setDepthPlanes(float near, float far) { IMPL.setDepthPlanes(near, far); }
    public static void setDepthConfiguration(boolean depthInvertedParam, boolean depthInfiniteParam,
                                              float nearPlaneParam, float farPlaneParam) {
        IMPL.setDepthConfiguration(depthInvertedParam, depthInfiniteParam, nearPlaneParam, farPlaneParam);
    }
    public static void setDepthVisualization(boolean enabled) { IMPL.setDepthVisualization(enabled); }
    public static void storeFrameToHistory(long frameImage, int width, int height) { IMPL.storeFrameToHistory(frameImage, width, height); }
    public static boolean isInitialized() { return IMPL.isInitialized(); }
    public static boolean isDepthInverted() { return IMPL.isDepthInverted(); }
    public static boolean isDepthInfinite() { return IMPL.isDepthInfinite(); }
    public static float getNearPlane() { return IMPL.getNearPlane(); }
    public static float getFarPlane() { return IMPL.getFarPlane(); }
}
