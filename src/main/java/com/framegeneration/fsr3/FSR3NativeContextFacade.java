package com.framegeneration.fsr3;

import com.framegeneration.fsr3.nativeapi.NativeContext;
import org.jetbrains.annotations.NotNull;

class FSR3NativeContextFacade {
    private static final NativeContext IMPL = new NativeContext();

    public static long createContext(long vkInstance, long physicalDevice, long device,
                                    int renderWidth, int renderHeight,
                                    int displayWidth, int displayHeight,
                                    boolean frameGenEnabled) {
        return IMPL.createContext(vkInstance, physicalDevice, device, renderWidth, renderHeight, displayWidth, displayHeight, frameGenEnabled);
    }
    public static void destroyContext() { IMPL.destroyContext(); }
    public static void destroyContext(long handle) { IMPL.destroyContext(handle); }
    public static long getCurrentContext() { return IMPL.getCurrentContext(); }
    public static boolean isContextInitialized() { return IMPL.isContextInitialized(); }
    public static void updateContext(int frameIndex, float jitterX, float jitterY) { IMPL.updateContext(frameIndex, jitterX, jitterY); }
    public static void updateContext(long handle, int frameIndex, float jitterX, float jitterY) { IMPL.updateContext(handle, frameIndex, jitterX, jitterY); }
    public static float[] getJitterOffset(long handle, int frameIndex) { return IMPL.getJitterOffset(handle, frameIndex); }
    public static void updateResolution(int renderWidth, int renderHeight, int displayWidth, int displayHeight) { IMPL.updateResolution(renderWidth, renderHeight, displayWidth, displayHeight); }
    public static void setSharpness(float sharpness) { IMPL.setSharpness(sharpness); }
    public static float getSharpness() { return IMPL.getSharpness(); }
    public static void resetHistory() { IMPL.resetHistory(); }
    public static void shutdown() { IMPL.shutdown(); }
    public static String getVersion() { return IMPL.getVersion(); }
    @NotNull
    public static float[] getStats() { return IMPL.getStats(); }
    @NotNull
    public static float[] getStats(long contextHandle) { return IMPL.getStats(contextHandle); }
}
