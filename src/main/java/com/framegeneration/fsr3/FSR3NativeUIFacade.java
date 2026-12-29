package com.framegeneration.fsr3;

import com.framegeneration.fsr3.nativeapi.NativeUI;

class FSR3NativeUIFacade {
    private static final NativeUI IMPL = new NativeUI();

    public static boolean initialize(int width, int height) { return IMPL.initialize(width, height); }
    public static void cleanup() { IMPL.cleanup(); }
    public static boolean composite(long sceneImage, long outputImage, int width, int height) { return IMPL.composite(sceneImage, outputImage, width, height); }
    public static void setOpacity(float opacity) { IMPL.setOpacity(opacity); }
    public static float getOpacity() { return IMPL.getOpacity(); }
    public static void setUseAlphaBlend(boolean enabled) { IMPL.setUseAlphaBlend(enabled); }
    public static boolean isUsingAlphaBlend() { return IMPL.isUsingAlphaBlend(); }
    public static void clearBuffer() { IMPL.clearBuffer(); }
    public static void beginTiming() { IMPL.beginTiming(); }
    public static void endTiming() { IMPL.endTiming(); }
}
