package com.framegeneration.fsr3.backend;

import java.nio.ByteBuffer;
import java.util.concurrent.atomic.AtomicBoolean;
import com.framegeneration.fsr3.FSR3Logger;
import com.framegeneration.fsr3.FSR3Native;

/**
 * @brief VulkanBackend component for framegeneration
 * @details Provides functionality for the VulkanBackend module.
 */
public class VulkanBackend {
    private static final AtomicBoolean initialized = new AtomicBoolean(false);
    private static volatile long vkDevice = 0;
    private static volatile long vkPhysicalDevice = 0;
    private static volatile long vkInstance = 0;

    public static boolean initialize() {
        if (initialized.get()) {
            FSR3Logger.info("[VulkanBackend] Already initialized");
            return true;
        }

        try {
            long[] handles = FSR3Native.initializeVulkanBackend();
            if (handles != null && handles.length >= 2) {
                vkInstance = handles[0];
                vkPhysicalDevice = handles[1];
                vkDevice = handles.length >= 3 ? handles[2] : 0;
                initialized.set(true);
                FSR3Logger.info("[VulkanBackend] Initialized - Device: {}, PhysicalDevice: {}",
                    vkDevice, vkPhysicalDevice);
                return true;
            }
            FSR3Logger.error("[VulkanBackend] Failed to get Vulkan handles");
            return false;
        } catch (Exception e) {
            FSR3Logger.error("[VulkanBackend] Initialization failed", e);
            return false;
        }
    }

    public static void shutdown() {
        if (!initialized.get()) {
            return;
        }

        try {
            FSR3Native.shutdown();
            initialized.set(false);
            vkDevice = 0;
            vkPhysicalDevice = 0;
            vkInstance = 0;
            FSR3Logger.info("[VulkanBackend] Shutdown complete");
        } catch (Exception e) {
            FSR3Logger.error("[VulkanBackend] Shutdown failed", e);
        }
    }

    public static boolean isInitialized() {
        return initialized.get() && vkDevice != 0;
    }

    public static long getDevice() {
        return vkDevice;
    }

    public static long getPhysicalDevice() {
        return vkPhysicalDevice;
    }

    public static long getInstance() {
        return vkInstance;
    }

    public static String getBackendName() {
        try {
            String ver = FSR3Native.getVersion();
            return ver != null ? "Vulkan-FSR3-" + ver : "Vulkan-FSR3";
        } catch (Exception e) {
            return "Vulkan-FSR3";
        }
    }

    public static boolean isGLSharingSupported() {
        try {
            return FSR3Native.isNativeLibraryLoaded();
        } catch (Exception e) {
            FSR3Logger.error("[VulkanBackend] Failed to check GL sharing support", e);
            return false;
        }
    }

    public static boolean checkExtensionSupport(String extensionName) {
        if (extensionName == null || extensionName.isEmpty()) return false;
        try {
            boolean[] versions = FSR3Native.getSupportedVersions();
            if (versions == null || versions.length < 4) return false;
            return switch (extensionName) {
                case "VK_KHR_external_memory", "VK_KHR_external_memory_win32",
                     "VK_KHR_external_semaphore", "VK_KHR_external_semaphore_win32",
                     "VK_NV_external_memory", "VK_NV_external_memory_win32" ->
                    versions[2]; // FSR3 (zero-copy requires external memory)
                case "VK_KHR_swapchain", "VK_KHR_timeline_semaphore" ->
                    true; // core Vulkan 1.1+, always available
                default -> versions[3]; // FSR4 as fallback for unknown extensions
            };
        } catch (Exception e) {
            FSR3Logger.error("[VulkanBackend] Failed to check extension: {}", extensionName, e);
            return false;
        }
    }

    public static boolean isFeatureSupported(String feature) {
        if (feature == null || feature.isEmpty()) return false;
        try {
            return switch (feature) {
                case "frameGeneration", "frame_generation", "framegen" ->
                    FSR3Native.isFrameGenerationSupported();
                case "upscaling", "upscale", "fsr" ->
                    FSR3Native.isUpscaleSupported();
                case "fsr4", "aiUpscale", "ml" ->
                    FSR3Native.isFSR4Supported();
                default -> false;
            };
        } catch (Exception e) {
            FSR3Logger.error("[VulkanBackend] Failed to check feature: {}", feature, e);
            return false;
        }
    }

    public static void cleanup(long device) {
        try {
            FSR3Native.cleanupVulkanBackend();
            FSR3Logger.info("[VulkanBackend] Cleanup complete for device: {}", device);
        } catch (Exception e) {
            FSR3Logger.error("[VulkanBackend] Cleanup failed", e);
        } finally {
            initialized.set(false);
            vkDevice = 0;
            vkPhysicalDevice = 0;
            vkInstance = 0;
        }
    }

    public static void waitForGPUIdle() {
        try {
            FSR3Native.BackendFacade.waitForGPUIdle();
        } catch (Exception e) {
            FSR3Logger.error("[VulkanBackend] Wait for GPU idle failed", e);
        }
    }

    public static long getCurrentCommandBuffer() {
        try {
            return FSR3Native.nativeGetCurrentCommandBuffer();
        } catch (UnsatisfiedLinkError e) {
            FSR3Logger.error("[VulkanBackend] nativeGetCurrentCommandBuffer native not found", e);
            return 0;
        } catch (Exception e) {
            FSR3Logger.error("[VulkanBackend] Failed to get command buffer", e);
            return 0;
        }
    }

    public static long createShaderModule(ByteBuffer spirvCode, int stage, int flags) {
        try {
            return FSR3Native.BackendFacade.createShaderModule(spirvCode, stage, flags);
        } catch (Exception e) {
            FSR3Logger.error("[VulkanBackend] Failed to create shader module", e);
            return 0;
        }
    }

    public static void destroyShaderModule(long nativeHandle) {
        try {
            FSR3Native.BackendFacade.destroyShaderModule(nativeHandle);
        } catch (Exception e) {
            FSR3Logger.error("[VulkanBackend] Failed to destroy shader module", e);
        }
    }

    public static byte[] compileGlslToSpirv(String source, int stage) {
        try {
            return FSR3Native.BackendFacade.compileGlslToSpirv(source, stage);
        } catch (Exception e) {
            FSR3Logger.error("[VulkanBackend] Failed to compile GLSL to SPIR-V", e);
            return null;
        }
    }

    public static String getBuildInfo() {
        try {
            return FSR3Native.getSafeVersion();
        } catch (Exception e) {
            return "Unknown";
        }
    }

    public static String getLastError() {
        try {
            return FSR3Native.getLastErrorSafe();
        } catch (Exception e) {
            return "Unknown error";
        }
    }
}
