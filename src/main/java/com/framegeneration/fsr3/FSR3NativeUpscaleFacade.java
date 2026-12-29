package com.framegeneration.fsr3;

import com.framegeneration.fsr3.nativeapi.NativeUpscale;

class FSR3NativeUpscaleFacade {
    private static final NativeUpscale IMPL = new NativeUpscale();

    public static boolean upscale(long colorTex, long depthTex, long motionTex, long outputTex,
                                 float jitterX, float jitterY, float sharpness) {
        return IMPL.upscale(colorTex, depthTex, motionTex, outputTex, jitterX, jitterY, sharpness);
    }
    public static boolean dispatch(long contextHandle, long colorTexture, long depthTexture,
                                   long motionVectorTexture, long outputTexture) {
        return IMPL.dispatch(contextHandle, colorTexture, depthTexture, motionVectorTexture, outputTexture);
    }
    public static boolean dispatchWithReactive(long contextHandle, long colorTexture,
                                               long depthTexture, long motionVectorTexture,
                                               long reactiveMask, long outputTexture) {
        return IMPL.dispatchWithReactive(contextHandle, colorTexture, depthTexture, motionVectorTexture, reactiveMask, outputTexture);
    }
    public static boolean initializeReactiveMaskSystem(int width, int height) { return IMPL.initializeReactiveMaskSystem(width, height); }
    public static void setReactiveMaskThresholds(float high, float low) { IMPL.setReactiveMaskThresholds(high, low); }
    public static void clearReactiveMask() { IMPL.clearReactiveMask(); }
    public static void setSharpnessZeroCopy(float sharpness) { IMPL.setSharpnessZeroCopy(sharpness); }
    public static float getSharpness() { return IMPL.getSharpness(); }
    public static boolean isSupported() { return IMPL.isSupported(); }
    public static void cleanupHistorySystem() { IMPL.cleanupHistorySystem(); }
    public static void cleanupReactiveMask() { IMPL.cleanupReactiveMask(); }
    public static boolean initializeReactiveMask(int width, int height) { return IMPL.initializeReactiveMask(width, height); }
}
