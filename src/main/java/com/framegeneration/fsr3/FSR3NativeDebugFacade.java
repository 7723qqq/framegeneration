package com.framegeneration.fsr3;

import com.framegeneration.fsr3.nativeapi.NativeDebug;

class FSR3NativeDebugFacade {
    private static final NativeDebug IMPL = new NativeDebug();

    public static boolean initialize(int width, int height) { return IMPL.initialize(width, height); }
    public static void cleanup() { IMPL.cleanup(); }
    public static void setMotionVectorVisualization(boolean enabled) { IMPL.setMotionVectorVisualization(enabled); }
    public static void setDepthVisualization(boolean enabled) { IMPL.setDepthVisualization(enabled); }
    public static void setReactiveMaskVisualization(boolean enabled) { IMPL.setReactiveMaskVisualization(enabled); }
    public static void setPerformanceOverlay(boolean enabled) { IMPL.setPerformanceOverlay(enabled); }
    public static void setDebugMode(boolean enabled) { IMPL.setDebugMode(enabled); }
    public static void setFSR3Debug(boolean enabled) { IMPL.setFSR3Debug(enabled); }
    public static String getPerformanceStats() { return IMPL.getPerformanceStats(); }
}
