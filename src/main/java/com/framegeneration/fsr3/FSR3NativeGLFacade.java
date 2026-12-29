package com.framegeneration.fsr3;

import com.framegeneration.fsr3.nativeapi.NativeGL;

class FSR3NativeGLFacade {
    private static final NativeGL IMPL = new NativeGL();

    public static long importTexture(long contextHandle, int glTextureId, int width, int height, int format) { return IMPL.importTexture(contextHandle, glTextureId, width, height, format); }
    public static long importTexture(int glTextureId, int width, int height, int type) { return IMPL.importTexture(glTextureId, width, height, type); }
    public static void releaseTexture(long contextHandle, long texturePtr) { IMPL.releaseTexture(contextHandle, texturePtr); }
    public static void presentToScreen(int glTexture, int width, int height) { IMPL.presentToScreen(glTexture, width, height); }
    public static boolean presentToScreenWithResult(int glTexture, int width, int height) { return IMPL.presentToScreenWithResult(glTexture, width, height); }
    public static void registerMemoryObject(int glMemoryObject) { IMPL.registerMemoryObject(glMemoryObject); }
    public static void registerSemaphore(int glSemaphore) { IMPL.registerSemaphore(glSemaphore); }
    public static boolean importSemaphore(int glSemaphore, long win32Handle) { return IMPL.importSemaphore(glSemaphore, win32Handle); }
    public static long createGLFence(boolean signaled) { return IMPL.createGLFence(signaled); }
    public static void destroyGLFence(long fenceHandle) { IMPL.destroyGLFence(fenceHandle); }
    public static boolean waitForFence(long fenceHandle, long timeoutNanos) { return IMPL.waitForFence(fenceHandle, timeoutNanos); }
    public static boolean isSharingSupported() { return IMPL.isSharingSupported(); }
}
