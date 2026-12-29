package com.framegeneration.fsr3.nativeapi;

import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Native;

/**
 * Synchronization facade - extracted from FSR3Native.SyncFacade.
 * Delegates to {@link FSR3Native} native methods and {@link NativeBackend} for device operations.
 *
 * <p>Native method declarations remain in {@code FSR3Native} for JNI naming compatibility.
 * This class only holds Java wrapper methods.</p>
 */
public final class NativeSync {

    public boolean initializeSwapChain(long windowHandle, int width, int height, boolean vsync) {
        return FSR3Native.nativeInitializeSwapChain(windowHandle, width, height, vsync);
    }

    public void recreateSwapChain(int width, int height) {
        FSR3Native.nativeRecreateSwapChain(width, height);
    }

    public boolean recreateSwapChainWithResult(int width, int height) {
        return FSR3Native.nativeRecreateSwapChain(width, height);
    }

    public void destroySwapChain() {
        FSR3Native.nativeCleanupSwapChain();
    }

    public boolean setPresentMode(boolean enabled) {
        try {
            return FSR3Native.nativeSetPresentMode(enabled);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("[SyncFacade] setPresentMode native call failed: {}", e.getMessage());
            return false;
        }
    }

    private boolean checkVSyncEnabled() {
        try {
            return FSR3Native.nativeIsVSyncEnabledNative();
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("[SyncFacade] nativeIsVSyncEnabledNative unavailable: {}", e.getMessage());
            return false;
        }
    }

    public boolean isVSyncEnabled() {
        return checkVSyncEnabled();
    }

    private long doGetWindowHandle() {
        try {
            return FSR3Native.getWindowHandle();
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("[SyncFacade] nativeGetWindowHandle: {}", e.getMessage());
            return 0;
        }
    }

    public long getWindowHandle() {
        return doGetWindowHandle();
    }

    public long createSharedSemaphore() {
        return FSR3Native.nativeCreateVulkanBinarySemaphore();
    }

    public void destroySharedSemaphore(long semaphore) {
        FSR3Native.nativeDestroyVulkanBinarySemaphore(semaphore);
    }

    public long getSharedSemaphoreHandle(long semaphore) {
        return FSR3Native.getVulkanSharedSemaphoreHandle(semaphore);
    }

    public boolean signalSemaphore(long semaphore, long signalValue) {
        return FSR3Native.nativeSignalVulkanTimelineSemaphore(semaphore, signalValue);
    }

    public boolean waitSemaphore(long semaphore, long waitValue, long timeoutNs) {
        return FSR3Native.nativeWaitVulkanTimelineSemaphore(semaphore, waitValue, timeoutNs);
    }

    public long getGLTimelineSemaphore() {
        try {
            return FSR3Native.getGLTimelineSemaphore();
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("[SyncFacade] getGLTimelineSemaphore: {}", e.getMessage());
            return 0;
        }
    }

    public long getVkTimelineSemaphoreHandle() {
        try {
            return FSR3Native.getVkTimelineSemaphoreHandle();
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("[SyncFacade] getVkTimelineSemaphoreHandle: {}", e.getMessage());
            return 0;
        }
    }

    public void beginFrameTiming() {
        FSR3Logger.debug("[SyncFacade] beginFrameTiming");
    }

    public void endFrameTiming() {
        FSR3Logger.debug("[SyncFacade] endFrameTiming");
    }

    public boolean dispatchWithSync(long colorTex, long depthTex, int width, int height,
                                    int displayW, int displayH, long waitSem, long signalSem) {
        try {
            return FSR3Native.dispatchFSRWithSync(colorTex, depthTex, width, height, displayW, displayH, waitSem, signalSem);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("[SyncFacade] dispatchWithSync: {}", e.getMessage());
            return false;
        }
    }

    public boolean waitDeviceIdle() {
        try {
            long device = FSR3Native.BackendFacade.getDevice();
            if (device == 0) {
                FSR3Logger.warn("[SyncFacade] waitDeviceIdle: Device not initialized");
                return false;
            }
            return FSR3Native.Safe.waitDeviceIdle(device);
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.warn("[SyncFacade] waitDeviceIdle: {}", e.getMessage());
            return false;
        }
    }
}
