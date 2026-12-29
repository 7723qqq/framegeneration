package com.framegeneration.fsr3;

import com.framegeneration.fsr3.nativeapi.NativeResource;
import java.nio.ByteBuffer;

class FSR3NativeResourceFacade {
    private static final NativeResource IMPL = new NativeResource();

    public static long createSharedImage(int width, int height, int format, int usage) { return IMPL.createSharedImage(width, height, format, usage); }
    public static void destroySharedImage(long image) { IMPL.destroySharedImage(image); }
    public static long getSharedImageHandle(long vkImageId) { return IMPL.getSharedImageHandle(vkImageId); }
    public static long getSharedImageSize(long vkImageId) { return IMPL.getSharedImageSize(vkImageId); }
    public static long getVulkanImageHandle(long image) { return IMPL.getVulkanImageHandle(image); }
    public static long createSharedSemaphore() { return IMPL.createSharedSemaphore(); }
    public static void destroySharedSemaphore(long semaphore) { IMPL.destroySharedSemaphore(semaphore); }
    public static long getSharedSemaphoreHandle(long semaphore) { return IMPL.getSharedSemaphoreHandle(semaphore); }
    public static long createShaderModule(ByteBuffer spirvCode, int stage, int flags) { return IMPL.createShaderModule(spirvCode, stage, flags); }
    public static void destroyShaderModule(long nativeHandle) { IMPL.destroyShaderModule(nativeHandle); }
    public static byte[] compileGlslToSpirv(String source, int stage) { return IMPL.compileGlslToSpirv(source, stage); }
    public static void registerGLMemoryObject(int glMemoryObject) { IMPL.registerGLMemoryObject(glMemoryObject); }
    public static void registerGLSemaphore(int glSemaphore) { IMPL.registerGLSemaphore(glSemaphore); }
    public static boolean importSemaphoreWin32Handle(int glSemaphore, long vkSemaphoreHandle) { return IMPL.importSemaphoreWin32Handle(glSemaphore, vkSemaphoreHandle); }
}
