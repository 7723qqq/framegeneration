package com.framegeneration.fsr3.nativeapi;

import com.framegeneration.fsr3.interop.GLInterop;

/**
 * GL/Vulkan interop facade - extracted from FSR3Native.GLFacade.
 * Delegates to {@link GLInterop} for all operations.
 */
public final class NativeGL {

    public long importTexture(long contextHandle, int glTextureId, int width, int height, int format) {
        return GLInterop.importTexture(contextHandle, glTextureId, width, height, format);
    }

    public long importTexture(int glTextureId, int width, int height, int type) {
        return GLInterop.importTexture(glTextureId, width, height, type);
    }

    public void releaseTexture(long contextHandle, long texturePtr) {
        GLInterop.releaseTexture(contextHandle, texturePtr);
    }

    public void presentToScreen(int glTexture, int width, int height) {
        GLInterop.presentToScreen(glTexture, width, height);
    }

    public boolean presentToScreenWithResult(int glTexture, int width, int height) {
        return GLInterop.presentToScreenWithResult(glTexture, width, height);
    }

    public void registerMemoryObject(int glMemoryObject) {
        GLInterop.registerMemoryObject(glMemoryObject);
    }

    public void registerSemaphore(int glSemaphore) {
        GLInterop.registerSemaphore(glSemaphore);
    }

    public boolean importSemaphore(int glSemaphore, long win32Handle) {
        return GLInterop.importSemaphore(glSemaphore, win32Handle);
    }

    public long createGLFence(boolean signaled) {
        return GLInterop.createGLFence(signaled);
    }

    public void destroyGLFence(long fenceHandle) {
        GLInterop.destroyGLFence(fenceHandle);
    }

    public boolean waitForFence(long fenceHandle, long timeoutNanos) {
        return GLInterop.waitForFence(fenceHandle, timeoutNanos);
    }

    public boolean isSharingSupported() {
        return GLInterop.isSharingSupported();
    }
}
