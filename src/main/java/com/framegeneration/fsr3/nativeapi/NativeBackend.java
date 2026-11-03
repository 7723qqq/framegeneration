package com.framegeneration.fsr3.nativeapi;

import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Native;
import com.framegeneration.fsr3.backend.VulkanBackend;

import java.nio.ByteBuffer;

/**
 * Vulkan backend facade - extracted from FSR3Native.BackendFacade.
 * Delegates to {@link VulkanBackend} for all operations.
 */
public final class NativeBackend {

    public boolean initialize() {
        if (VulkanBackend.isInitialized()) {
            FSR3Logger.debug("[BackendFacade] Already initialized");
            return true;
        }
        boolean result = VulkanBackend.initialize();
        if (result) {
            FSR3Logger.info("[BackendFacade] Vulkan backend initialized");
        } else {
            FSR3Logger.error("[BackendFacade] Failed to initialize: {}", VulkanBackend.getLastError());
        }
        return result;
    }

    public void shutdown() {
        if (!VulkanBackend.isInitialized()) {
            return;
        }
        FSR3Logger.info("[BackendFacade] Shutting down Vulkan backend");
        VulkanBackend.shutdown();
    }

    /**
     * Checks whether the FSR3 context has been initialized on the native side.
     * This reflects the runtime state of the FSR3 engine (context created, device configured),
     * which is distinct from {@link FSR3Native#isNativeLibraryLoaded()} that only checks whether
     * the native library (.dll/.so) was successfully loaded into the JVM.
     *
     * @return true if the native FSR3 context is initialized and ready for dispatch
     * @see FSR3Native#isNativeLibraryLoaded()
     */
    public boolean isInitialized() {
        return VulkanBackend.isInitialized();
    }

    public long getDevice() {
        if (!VulkanBackend.isInitialized()) {
            FSR3Logger.warn("[BackendFacade] getDevice called but not initialized");
            return 0;
        }
        return VulkanBackend.getDevice();
    }

    public long getPhysicalDevice() {
        if (!VulkanBackend.isInitialized()) {
            FSR3Logger.warn("[BackendFacade] getPhysicalDevice called but not initialized");
            return 0;
        }
        return VulkanBackend.getPhysicalDevice();
    }

    public String getBackendName() {
        return VulkanBackend.getBackendName();
    }

    public boolean isGLSharingSupported() {
        return VulkanBackend.isGLSharingSupported();
    }

    public boolean checkExtensionSupport(String extensionName) {
        if (extensionName == null || extensionName.isEmpty()) {
            FSR3Logger.warn("[BackendFacade] checkExtensionSupport called with empty name");
            return false;
        }
        return VulkanBackend.checkExtensionSupport(extensionName);
    }

    public boolean isFeatureSupported(String feature) {
        if (feature == null || feature.isEmpty()) {
            FSR3Logger.warn("[BackendFacade] isFeatureSupported called with empty feature");
            return false;
        }
        return VulkanBackend.isFeatureSupported(feature);
    }

    public void cleanup(long device) {
        VulkanBackend.cleanup(device);
    }

    public void waitForGPUIdle() {
        if (!VulkanBackend.isInitialized()) {
            return;
        }
        FSR3Native.waitForGPUIdle();
    }

    public long getCurrentCommandBuffer() {
        if (!VulkanBackend.isInitialized()) {
            FSR3Logger.warn("[BackendFacade] getCurrentCommandBuffer called but not initialized");
            return 0;
        }
        return VulkanBackend.getCurrentCommandBuffer();
    }

    public long createShaderModule(ByteBuffer spirvCode, int stage, int flags) {
        if (!VulkanBackend.isInitialized()) {
            FSR3Logger.error("[BackendFacade] createShaderModule called but not initialized");
            return 0;
        }
        if (spirvCode == null || !spirvCode.hasRemaining()) {
            FSR3Logger.error("[BackendFacade] createShaderModule called with empty buffer");
            return 0;
        }
        return VulkanBackend.createShaderModule(spirvCode, stage, flags);
    }

    public void destroyShaderModule(long nativeHandle) {
        if (nativeHandle == 0) {
            return;
        }
        VulkanBackend.destroyShaderModule(nativeHandle);
    }

    public byte[] compileGlslToSpirv(String source, int stage) {
        if (source == null || source.isEmpty()) {
            FSR3Logger.error("[BackendFacade] compileGlslToSpirv called with empty source");
            return null;
        }
        return VulkanBackend.compileGlslToSpirv(source, stage);
    }

    public String getBuildInfo() {
        return VulkanBackend.getBuildInfo();
    }

    public String getLastError() {
        return VulkanBackend.getLastError();
    }
}
