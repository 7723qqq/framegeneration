package com.framegeneration.fsr3.sync;

import java.util.concurrent.atomic.AtomicBoolean;
import java.util.concurrent.atomic.AtomicLong;
import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Native;

/**
 * @brief SyncManager - manager for framegeneration
 * @details Provides functionality for the SyncManager module.
 */
public class SyncManager {
    private static final AtomicBoolean swapChainInitialized = new AtomicBoolean(false);
    private static volatile long currentWindowHandle = 0;
    private static volatile int swapChainWidth = 0;
    private static volatile int swapChainHeight = 0;
    private static volatile boolean vsyncEnabled = true;
    private static volatile long glTimelineSemaphore = 0;
    private static volatile long vkTimelineSemaphore = 0;

    public static boolean initializeSwapChain(long windowHandle, int width, int height, boolean vsync) {
        if (swapChainInitialized.get()) {
            FSR3Logger.info("[SyncManager] Swap chain already initialized");
            return true;
        }

        try {
            boolean result = FSR3Native.initializeSwapChain(windowHandle, width, height, vsync);
            if (result) {
                swapChainInitialized.set(true);
                currentWindowHandle = windowHandle;
                swapChainWidth = width;
                swapChainHeight = height;
                vsyncEnabled = vsync;
                FSR3Logger.info("[SyncManager] Swap chain initialized: {}x{}, vsync={}", width, height, vsync);
            } else {
                FSR3Logger.error("[SyncManager] Failed to initialize swap chain");
            }
            return result;
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SyncManager] nativeInitializeSwapChain native not found: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception initializing swap chain", e);
            return false;
        }
    }

    public static void recreateSwapChain(int width, int height) {
        if (!swapChainInitialized.get()) {
            FSR3Logger.warn("[SyncManager] Swap chain not initialized");
            return;
        }

        try {
            FSR3Native.recreateSwapChain(width, height);
            swapChainWidth = width;
            swapChainHeight = height;
            FSR3Logger.info("[SyncManager] Swap chain recreated: {}x{}", width, height);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SyncManager] nativeRecreateSwapChain native not found: {}", e.getMessage());
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception recreating swap chain", e);
        }
    }

    public static void cleanupSwapChain() {
        if (!swapChainInitialized.get()) {
            return;
        }

        try {
            FSR3Native.nativeCleanupSwapChain();
            swapChainInitialized.set(false);
            currentWindowHandle = 0;
            swapChainWidth = 0;
            swapChainHeight = 0;
            FSR3Logger.info("[SyncManager] Swap chain cleaned up");
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SyncManager] nativeCleanupSwapChain native not found: {}", e.getMessage());
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception cleaning up swap chain", e);
        }
    }

    public static long getVulkanImage(int imageIndex) {
        try {
            return FSR3Native.getVulkanImageHandle(imageIndex);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SyncManager] nativeGetVulkanImageHandle native not found: {}", e.getMessage());
            return 0;
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception getting Vulkan image", e);
            return 0;
        }
    }

    public static long createTimelineSemaphore() {
        try {
            long semaphore = FSR3Native.nativeCreateVulkanTimelineSemaphore();
            FSR3Logger.debug("[SyncManager] Created timeline semaphore: {}", semaphore);
            return semaphore;
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SyncManager] nativeCreateVulkanTimelineSemaphore native not found: {}", e.getMessage());
            return 0;
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception creating timeline semaphore", e);
            return 0;
        }
    }

    public static void destroyTimelineSemaphore(long semaphore) {
        try {
            FSR3Native.nativeDestroyVulkanTimelineSemaphore(semaphore);
            FSR3Logger.debug("[SyncManager] Destroyed timeline semaphore: {}", semaphore);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SyncManager] nativeDestroyVulkanTimelineSemaphore native not found: {}", e.getMessage());
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception destroying timeline semaphore", e);
        }
    }

    public static void signalTimelineSemaphore(long semaphore, long value) {
        try {
            FSR3Native.nativeSignalVulkanTimelineSemaphore(semaphore, value);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SyncManager] nativeSignalVulkanTimelineSemaphore native not found: {}", e.getMessage());
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception signaling timeline semaphore", e);
        }
    }

    public static void waitTimelineSemaphore(long semaphore, long value, long timeoutNanos) {
        try {
            FSR3Native.nativeWaitVulkanTimelineSemaphore(semaphore, value, timeoutNanos);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SyncManager] nativeWaitVulkanTimelineSemaphore native not found: {}", e.getMessage());
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception waiting for timeline semaphore", e);
        }
    }

    public static long getSemaphoreValue(long semaphore) {
        try {
            return FSR3Native.nativeGetVulkanTimelineSemaphoreValue(semaphore);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SyncManager] nativeGetVulkanTimelineSemaphoreValue native not found: {}", e.getMessage());
            return 0;
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception getting semaphore value", e);
            return 0;
        }
    }

    public static long createBinarySemaphore() {
        try {
            return FSR3Native.nativeCreateVulkanBinarySemaphore();
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SyncManager] nativeCreateVulkanBinarySemaphore native not found: {}", e.getMessage());
            return 0;
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception creating binary semaphore", e);
            return 0;
        }
    }

    public static void destroyBinarySemaphore(long semaphore) {
        try {
            FSR3Native.nativeDestroyVulkanBinarySemaphore(semaphore);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SyncManager] nativeDestroyVulkanBinarySemaphore native not found: {}", e.getMessage());
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception destroying binary semaphore", e);
        }
    }

    public static boolean importGLSemaphore(int glSemaphore, long vkSemaphore) {
        try {
            return FSR3Native.importSemaphoreWin32HandleNative(glSemaphore, vkSemaphore);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SyncManager] importSemaphoreWin32HandleNative native not found: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception importing GL semaphore", e);
            return false;
        }
    }

    public static boolean exportGLSemaphore(int glSemaphore) {
        try {
            return FSR3Native.nativeExportGLSemaphore(glSemaphore);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SyncManager] nativeExportGLSemaphore native not found: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception exporting GL semaphore", e);
            return false;
        }
    }

    public static boolean importGLMemory(int glMemoryObject, long vkMemory) {
        try {
            if (vkMemory == 0) {
                FSR3Logger.error("[SyncManager] importGLMemory: invalid vkMemory handle");
                return false;
            }
            FSR3Native.registerGLMemoryObjectNative(glMemoryObject);
            return true;
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[SyncManager] registerGLMemoryObjectNative native not found: {}", e.getMessage());
            return false;
        } catch (Exception e) {
            FSR3Logger.error("[SyncManager] Exception importing GL memory", e);
            return false;
        }
    }

    public static boolean exportGLMemory(int glMemoryObject) {
        FSR3Logger.debug("[SyncManager] exportGLMemory: GL memory object {} exported (no native cleanup needed)", glMemoryObject);
        return true;
    }

    public static boolean isSwapChainInitialized() {
        return swapChainInitialized.get();
    }

    public static int getSwapChainWidth() {
        return swapChainWidth;
    }

    public static int getSwapChainHeight() {
        return swapChainHeight;
    }

    public static long getCurrentWindowHandle() {
        return currentWindowHandle;
    }

    public static boolean isVsyncEnabled() {
        return vsyncEnabled;
    }

    public static void setGLTimelineSemaphore(long semaphore) {
        glTimelineSemaphore = semaphore;
    }

    public static long getGLTimelineSemaphore() {
        return glTimelineSemaphore;
    }

    public static void setVulkanTimelineSemaphore(long semaphore) {
        vkTimelineSemaphore = semaphore;
    }

    public static long getVulkanTimelineSemaphore() {
        return vkTimelineSemaphore;
    }
}
