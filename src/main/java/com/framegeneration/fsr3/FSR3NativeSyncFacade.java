package com.framegeneration.fsr3;

import com.framegeneration.fsr3.nativeapi.NativeSync;

class FSR3NativeSyncFacade {
    private static final NativeSync IMPL = new NativeSync();

    public static boolean initializeSwapChain(long windowHandle, int width, int height, boolean vsync) { return IMPL.initializeSwapChain(windowHandle, width, height, vsync); }
    public static void recreateSwapChain(int width, int height) { IMPL.recreateSwapChain(width, height); }
    public static boolean recreateSwapChainWithResult(int width, int height) { return IMPL.recreateSwapChainWithResult(width, height); }
    public static void destroySwapChain() { IMPL.destroySwapChain(); }
    public static boolean setPresentMode(boolean enabled) { return IMPL.setPresentMode(enabled); }
    public static boolean isVSyncEnabled() { return IMPL.isVSyncEnabled(); }
    public static long getWindowHandle() { return IMPL.getWindowHandle(); }
    public static long createSharedSemaphore() { return IMPL.createSharedSemaphore(); }
    public static void destroySharedSemaphore(long semaphore) { IMPL.destroySharedSemaphore(semaphore); }
    public static long getSharedSemaphoreHandle(long semaphore) { return IMPL.getSharedSemaphoreHandle(semaphore); }
    public static boolean signalSemaphore(long semaphore, long signalValue) { return IMPL.signalSemaphore(semaphore, signalValue); }
    public static boolean waitSemaphore(long semaphore, long waitValue, long timeoutNs) { return IMPL.waitSemaphore(semaphore, waitValue, timeoutNs); }
    public static long getGLTimelineSemaphore() { return IMPL.getGLTimelineSemaphore(); }
    public static long getVkTimelineSemaphoreHandle() { return IMPL.getVkTimelineSemaphoreHandle(); }
    public static void beginFrameTiming() { IMPL.beginFrameTiming(); }
    public static void endFrameTiming() { IMPL.endFrameTiming(); }
    public static boolean dispatchWithSync(long colorTex, long depthTex, int width, int height,
                                            int displayW, int displayH, long waitSem, long signalSem) {
        return IMPL.dispatchWithSync(colorTex, depthTex, width, height, displayW, displayH, waitSem, signalSem);
    }
    public static boolean waitDeviceIdle() { return IMPL.waitDeviceIdle(); }
}
