package com.framegeneration.fsr3.resource;

import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Native;

public class SharedResourceManager {

    public static long createSharedImage(int width, int height, int format, int usage) {
        try {
            long image = FSR3Native.createVulkanSharedImage(width, height, format, usage);
            if (image != 0) {
                FSR3Logger.debug("[SharedResourceManager] Created shared image: {}", image);
            }
            return image;
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SharedResourceManager] createVulkanSharedImage native not found: {}", e.getMessage());
            return 0;
        } catch (Exception e) {
            FSR3Logger.error("[SharedResourceManager] Failed to create shared image", e);
            return 0;
        }
    }

    public static void destroySharedImage(long image) {
        try {
            FSR3Native.destroyVulkanSharedImage(image);
            FSR3Logger.debug("[SharedResourceManager] Destroyed shared image: {}", image);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SharedResourceManager] destroyVulkanSharedImage native not found: {}", e.getMessage());
        } catch (Exception e) {
            FSR3Logger.error("[SharedResourceManager] Failed to destroy shared image", e);
        }
    }

    public static long getSharedImageHandle(long vkImageId) {
        return vkImageId;
    }

    public static long[] getSharedImageSize(long vkImageId) {
        try {
            long size = FSR3Native.nativeGetVulkanSharedImageSize(vkImageId);
            return new long[]{size};
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SharedResourceManager] nativeGetVulkanSharedImageSize native not found: {}", e.getMessage());
            return new long[0];
        } catch (Exception e) {
            FSR3Logger.error("[SharedResourceManager] Failed to get shared image size", e);
            return new long[0];
        }
    }

    public static long getVulkanImageHandle(long image) {
        try {
            return FSR3Native.nativeGetVulkanImageHandle(image);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SharedResourceManager] nativeGetVulkanImageHandle native not found: {}", e.getMessage());
            return 0;
        } catch (Exception e) {
            FSR3Logger.error("[SharedResourceManager] Failed to get Vulkan image handle", e);
            return 0;
        }
    }

    public static long createSharedSemaphore() {
        try {
            return FSR3Native.createVulkanSharedSemaphore();
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SharedResourceManager] createVulkanSharedSemaphore native not found: {}", e.getMessage());
            return 0;
        } catch (Exception e) {
            FSR3Logger.error("[SharedResourceManager] Failed to create shared semaphore", e);
            return 0;
        }
    }

    public static void destroySharedSemaphore(long semaphore) {
        try {
            FSR3Native.destroyVulkanSharedSemaphore(semaphore);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SharedResourceManager] destroyVulkanSharedSemaphore native not found: {}", e.getMessage());
        } catch (Exception e) {
            FSR3Logger.error("[SharedResourceManager] Failed to destroy shared semaphore", e);
        }
    }

    public static long getSharedSemaphoreHandle(long semaphore) {
        try {
            return FSR3Native.getVulkanSharedSemaphoreHandle(semaphore);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SharedResourceManager] getVulkanSharedSemaphoreHandle native not found: {}", e.getMessage());
            return 0;
        } catch (Exception e) {
            FSR3Logger.error("[SharedResourceManager] Failed to get semaphore handle", e);
            return 0;
        }
    }

    public static long createShaderModule(java.nio.ByteBuffer spirvCode, int stage, int flags) {
        try {
            return FSR3Native.createShaderModule(spirvCode, stage, flags);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SharedResourceManager] createShaderModule native not found: {}", e.getMessage());
            return 0;
        } catch (Exception e) {
            FSR3Logger.error("[SharedResourceManager] Failed to create shader module", e);
            return 0;
        }
    }

    public static void destroyShaderModule(long nativeHandle) {
        try {
            FSR3Native.destroyShaderModule(nativeHandle);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SharedResourceManager] destroyShaderModule native not found: {}", e.getMessage());
        } catch (Exception e) {
            FSR3Logger.error("[SharedResourceManager] Failed to destroy shader module", e);
        }
    }

    public static byte[] compileGlslToSpirv(String source, int stage) {
        try {
            return FSR3Native.compileGlslToSpirv(source, stage);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SharedResourceManager] compileGlslToSpirv native not found: {}", e.getMessage());
            return null;
        } catch (Exception e) {
            FSR3Logger.error("[SharedResourceManager] Failed to compile GLSL to SPIR-V", e);
            return null;
        }
    }

    public static void registerGLMemoryObject(int glMemoryObject) {
        try {
            FSR3Native.registerGLMemoryObjectNative(glMemoryObject);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SharedResourceManager] registerGLMemoryObjectNative native not found: {}", e.getMessage());
        } catch (Exception e) {
            FSR3Logger.error("[SharedResourceManager] Failed to register GL memory object", e);
        }
    }

    public static void registerGLSemaphore(int glSemaphore) {
        try {
            FSR3Native.registerGLSemaphoreNative(glSemaphore);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SharedResourceManager] registerGLSemaphoreNative native not found: {}", e.getMessage());
        } catch (Exception e) {
            FSR3Logger.error("[SharedResourceManager] Failed to register GL semaphore", e);
        }
    }

    public static boolean importSemaphoreWin32Handle(int glSemaphore, long vkSemaphoreHandle) {
        try {
            return FSR3Native.importSemaphoreWin32HandleNative(glSemaphore, vkSemaphoreHandle);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SharedResourceManager] importSemaphoreWin32HandleNative native not found: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            FSR3Logger.error("[SharedResourceManager] Failed to import semaphore Win32 handle", e);
            return false;
        }
    }
}
