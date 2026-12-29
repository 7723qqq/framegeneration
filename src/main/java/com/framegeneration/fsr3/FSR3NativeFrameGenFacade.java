package com.framegeneration.fsr3;

import com.framegeneration.fsr3.nativeapi.NativeFrameGen;
import org.jetbrains.annotations.NotNull;

class FSR3NativeFrameGenFacade {
    private static final NativeFrameGen IMPL = new NativeFrameGen();

    public static boolean initialize(int renderWidth, int renderHeight, int displayWidth, int displayHeight) { return IMPL.initialize(renderWidth, renderHeight, displayWidth, displayHeight); }
    public static int initializeSimple(int width, int height) { return IMPL.initializeSimple(width, height); }
    public static void cleanup() { IMPL.cleanup(); }
    public static void setEnabled(boolean enabled) { IMPL.setEnabled(enabled); }
    public static boolean isEnabled() { return IMPL.isEnabled(); }
    public static void setInterpolationRatio(int ratio) { IMPL.setInterpolationRatio(ratio); }
    public static int getInterpolationRatio() { return IMPL.getInterpolationRatio(); }
    public static boolean isSupported() { return IMPL.isSupported(); }
    public static boolean isFallbackActive() { return IMPL.isFallbackActive(); }
    public static String getFallbackReason() { return IMPL.getFallbackReason(); }
    public static long generateFrame(long currFrame, long prevFrame, long depthFrame) { return IMPL.generateFrame(currFrame, prevFrame, depthFrame); }
    public static void beginTiming() { IMPL.beginTiming(); }
    public static void endTiming() { IMPL.endTiming(); }
    @NotNull
    public static float[] getStats() { return IMPL.getStats(); }
}
