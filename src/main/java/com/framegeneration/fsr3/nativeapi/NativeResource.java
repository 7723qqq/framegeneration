package com.framegeneration.fsr3.nativeapi;

import com.framegeneration.fsr3.resource.SharedResourceManager;

import java.nio.ByteBuffer;

/**
 * Shared resource management facade - extracted from FSR3Native.ResourceFacade.
 * Delegates to {@link SharedResourceManager} for all operations.
 */
public final class NativeResource {

    public long createSharedImage(int width, int height, int format, int usage) {
        return SharedResourceManager.createSharedImage(width, height, format, usage);
    }

    public void destroySharedImage(long image) {
        SharedResourceManager.destroySharedImage(image);
    }

    public long getSharedImageHandle(long vkImageId) {
        return SharedResourceManager.getSharedImageHandle(vkImageId);
    }

    public long[] getSharedImageSize(long vkImageId) {
        return SharedResourceManager.getSharedImageSize(vkImageId);
    }

    public long getVulkanImageHandle(long image) {
        return SharedResourceManager.getVulkanImageHandle(image);
    }

    public long createSharedSemaphore() {
        return SharedResourceManager.createSharedSemaphore();
    }

    public void destroySharedSemaphore(long semaphore) {
        SharedResourceManager.destroySharedSemaphore(semaphore);
    }

    public long getSharedSemaphoreHandle(long semaphore) {
        return SharedResourceManager.getSharedSemaphoreHandle(semaphore);
    }

    public long createShaderModule(ByteBuffer spirvCode, int stage, int flags) {
        return SharedResourceManager.createShaderModule(spirvCode, stage, flags);
    }

    public void destroyShaderModule(long nativeHandle) {
        SharedResourceManager.destroyShaderModule(nativeHandle);
    }

    public byte[] compileGlslToSpirv(String source, int stage) {
        return SharedResourceManager.compileGlslToSpirv(source, stage);
    }

    public void registerGLMemoryObject(int glMemoryObject) {
        SharedResourceManager.registerGLMemoryObject(glMemoryObject);
    }

    public void registerGLSemaphore(int glSemaphore) {
        SharedResourceManager.registerGLSemaphore(glSemaphore);
    }

    public boolean importSemaphoreWin32Handle(int glSemaphore, long vkSemaphoreHandle) {
        return SharedResourceManager.importSemaphoreWin32Handle(glSemaphore, vkSemaphoreHandle);
    }
}
