package com.framegeneration.fsr3.interop;

import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Native;

public class GLInterop {

    public static long importTexture(long contextHandle, int glTextureId, int width, int height, int format) {
        try {
            long handle = FSR3Native.nativeImportGLTexture(glTextureId, width, height, format);
            if (handle != 0) {
                FSR3Logger.debug("[GLInterop] Imported GL texture {} as {}", glTextureId, handle);
            }
            return handle;
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[GLInterop] nativeImportGLTexture native not found: {}", e.getMessage());
            return 0;
        } catch (Exception e) {
            FSR3Logger.error("[GLInterop] Failed to import GL texture", e);
            return 0;
        }
    }

    public static long importTexture(int glTextureId, int width, int height, int type) {
        try {
            return FSR3Native.nativeImportGLTexture(glTextureId, width, height, type);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[GLInterop] nativeImportGLTexture native not found: {}", e.getMessage());
            return 0;
        } catch (Exception e) {
            FSR3Logger.error("[GLInterop] Failed to import GL texture (variant)", e);
            return 0;
        }
    }

    public static void releaseTexture(long contextHandle, long texturePtr) {
        try {
            FSR3Native.releaseTexture(texturePtr);
            FSR3Logger.debug("[GLInterop] Released texture: {}", texturePtr);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[GLInterop] releaseTexture native not found: {}", e.getMessage());
        } catch (Exception e) {
            FSR3Logger.error("[GLInterop] Failed to release texture", e);
        }
    }

    public static void presentToScreen(int glTexture, int width, int height) {
        try {
            FSR3Native.presentGLTextureToScreen(glTexture, width, height);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[GLInterop] presentGLTextureToScreen native not found: {}", e.getMessage());
        } catch (Exception e) {
            FSR3Logger.error("[GLInterop] Failed to present texture to screen", e);
        }
    }

    public static boolean presentToScreenWithResult(int glTexture, int width, int height) {
        try {
            return FSR3Native.presentGLTextureToScreenWithResult(glTexture, width, height);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[GLInterop] presentGLTextureToScreenWithResult native not found: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            FSR3Logger.error("[GLInterop] Failed to present texture with result", e);
            return false;
        }
    }

    public static void registerMemoryObject(int glMemoryObject) {
        try {
            FSR3Logger.debug("[GLInterop] Register GL memory object: {}", glMemoryObject);
        } catch (Exception e) {
            FSR3Logger.error("[GLInterop] Failed to register memory object", e);
        }
    }

    public static void registerSemaphore(int glSemaphore) {
        try {
            FSR3Logger.debug("[GLInterop] Register GL semaphore: {}", glSemaphore);
        } catch (Exception e) {
            FSR3Logger.error("[GLInterop] Failed to register semaphore", e);
        }
    }

    public static boolean importSemaphore(int glSemaphore, long win32Handle) {
        try {
            return FSR3Native.ResourceFacade.importSemaphoreWin32Handle(glSemaphore, win32Handle);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[GLInterop] importSemaphoreWin32Handle native not found: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            FSR3Logger.error("[GLInterop] Failed to import semaphore", e);
            return false;
        }
    }

    public static long createGLFence(boolean signaled) {
        try {
            long fence = FSR3Native.nativeCreateGLFence(signaled);
            FSR3Logger.debug("[GLInterop] Created GL fence: {}", fence);
            return fence;
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[GLInterop] nativeCreateGLFence native not found: {}", e.getMessage());
            return 0;
        } catch (Exception e) {
            FSR3Logger.error("[GLInterop] Failed to create GL fence", e);
            return 0;
        }
    }

    public static void destroyGLFence(long fenceHandle) {
        try {
            FSR3Native.nativeDestroyGLFence(fenceHandle);
            FSR3Logger.debug("[GLInterop] Destroyed GL fence: {}", fenceHandle);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[GLInterop] nativeDestroyGLFence native not found: {}", e.getMessage());
        } catch (Exception e) {
            FSR3Logger.error("[GLInterop] Failed to destroy GL fence", e);
        }
    }

    public static boolean waitForFence(long fenceHandle, long timeoutNanos) {
        try {
            return FSR3Native.nativeWaitForGLFence(fenceHandle, timeoutNanos);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[GLInterop] nativeWaitForGLFence native not found: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            FSR3Logger.error("[GLInterop] Failed to wait for GL fence", e);
            return false;
        }
    }

    public static boolean isSharingSupported() {
        try {
            return FSR3Native.isVulkanGLSharingSupported();
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[GLInterop] isVulkanGLSharingSupported native not found: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            FSR3Logger.error("[GLInterop] Failed to check sharing support", e);
            return false;
        }
    }
}
