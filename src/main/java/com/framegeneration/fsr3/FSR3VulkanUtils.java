package com.framegeneration.fsr3;

import org.apache.logging.log4j.LogManager;
import org.apache.logging.log4j.Logger;
import com.framegeneration.config.FSR3Constants;

/**
 * @brief FSR3VulkanUtils - utils for framegeneration
 * @details Provides functionality for the FSR3VulkanUtils module.
 */
public class FSR3VulkanUtils {
    private static final Logger LOGGER = LogManager.getLogger(FSR3Constants.MOD_ID + "/VulkanUtils");

    public static final int VK_FORMAT_UNDEFINED = 0;
    public static final int VK_FORMAT_R8G8B8A8_UNORM = 37;
    public static final int VK_FORMAT_R8G8B8A8_SRGB = 43;
    public static final int VK_FORMAT_B8G8R8A8_UNORM = 44;
    public static final int VK_FORMAT_B8G8R8A8_SRGB = 50;
    public static final int VK_FORMAT_R16G16_SFLOAT = 91;
    public static final int VK_FORMAT_R16G16B16A16_SFLOAT = 97;
    public static final int VK_FORMAT_R32G32B32A32_SFLOAT = 109;
    public static final int VK_FORMAT_D32_SFLOAT = 126;
    public static final int VK_FORMAT_D24_UNORM_S8_UINT = 129;
    public static final int VK_FORMAT_D32_SFLOAT_S8_UINT = 130;

    public static final int VK_IMAGE_LAYOUT_UNDEFINED = 0;
    public static final int VK_IMAGE_LAYOUT_GENERAL = 1;
    public static final int VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL = 2;
    public static final int VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL = 3;
    public static final int VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL = 4;
    public static final int VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL = 5;
    public static final int VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL = 6;
    public static final int VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL = 7;
    public static final int VK_IMAGE_LAYOUT_PREINITIALIZED = 8;
    public static final int VK_IMAGE_LAYOUT_PRESENT_SRC_KHR = 1000001002;

    public static final int VK_IMAGE_USAGE_TRANSFER_SRC_BIT = 0x00000001;
    public static final int VK_IMAGE_USAGE_TRANSFER_DST_BIT = 0x00000002;
    public static final int VK_IMAGE_USAGE_SAMPLED_BIT = 0x00000004;
    public static final int VK_IMAGE_USAGE_STORAGE_BIT = 0x00000008;
    public static final int VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT = 0x00000010;
    public static final int VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT = 0x00000020;

    public static final int VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT = 0x00000001;
    public static final int VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT = 0x00000002;
    public static final int VK_MEMORY_PROPERTY_HOST_COHERENT_BIT = 0x00000004;
    public static final int VK_MEMORY_PROPERTY_HOST_CACHED_BIT = 0x00000008;

    public static int glFormatToVulkan(int glFormat) {
        switch (glFormat) {
            case 0x8058:
                return VK_FORMAT_R8G8B8A8_UNORM;
            case 0x881A:
                return VK_FORMAT_R16G16B16A16_SFLOAT;
            case 0x8814:
                return VK_FORMAT_R32G32B32A32_SFLOAT;
            case 0x822F:
            case 0x822A:
                return VK_FORMAT_R16G16_SFLOAT;
            case 0x1902:
            case 0x81A5:
            case 0x81A6:
                return VK_FORMAT_D32_SFLOAT;
            case 0x84F9:
            case 0x88F0:
                return VK_FORMAT_D24_UNORM_S8_UINT;
            default:
                LOGGER.warn(" OpenGL : 0x{}, ", Integer.toHexString(glFormat));
                return VK_FORMAT_R8G8B8A8_UNORM;
        }
    }

    public static long alignMemory(long size, long alignment) {
        return (size + alignment - 1) & ~(alignment - 1);
    }

    public static long calculateImageSize(int width, int height, int format) {
        int bytesPerPixel = getBytesPerPixel(format);
        return (long) width * height * bytesPerPixel;
    }

    public static int getBytesPerPixel(int vkFormat) {
        switch (vkFormat) {
            case VK_FORMAT_R8G8B8A8_UNORM:
            case VK_FORMAT_R8G8B8A8_SRGB:
            case VK_FORMAT_B8G8R8A8_UNORM:
            case VK_FORMAT_B8G8R8A8_SRGB:
                return 4;
            case VK_FORMAT_R16G16_SFLOAT:
                return 4;
            case VK_FORMAT_R16G16B16A16_SFLOAT:
                return 8;
            case VK_FORMAT_R32G32B32A32_SFLOAT:
                return 16;
            case VK_FORMAT_D32_SFLOAT:
                return 4;
            case VK_FORMAT_D24_UNORM_S8_UINT:
            case VK_FORMAT_D32_SFLOAT_S8_UINT:
                return 4;
            default:
                return 4;
        }
    }

    public static boolean isDepthFormat(int vkFormat) {
        return vkFormat == VK_FORMAT_D32_SFLOAT ||
               vkFormat == VK_FORMAT_D24_UNORM_S8_UINT ||
               vkFormat == VK_FORMAT_D32_SFLOAT_S8_UINT;
    }

    public static boolean isColorFormat(int vkFormat) {
        return !isDepthFormat(vkFormat);
    }

    public static String getFormatName(int vkFormat) {
        switch (vkFormat) {
            case VK_FORMAT_R8G8B8A8_UNORM:
                return "VK_FORMAT_R8G8B8A8_UNORM";
            case VK_FORMAT_R8G8B8A8_SRGB:
                return "VK_FORMAT_R8G8B8A8_SRGB";
            case VK_FORMAT_R16G16_SFLOAT:
                return "VK_FORMAT_R16G16_SFLOAT";
            case VK_FORMAT_R16G16B16A16_SFLOAT:
                return "VK_FORMAT_R16G16B16A16_SFLOAT";
            case VK_FORMAT_R32G32B32A32_SFLOAT:
                return "VK_FORMAT_R32G32B32A32_SFLOAT";
            case VK_FORMAT_D32_SFLOAT:
                return "VK_FORMAT_D32_SFLOAT";
            case VK_FORMAT_D24_UNORM_S8_UINT:
                return "VK_FORMAT_D24_UNORM_S8_UINT";
            default:
                return "VK_FORMAT_UNKNOWN(" + vkFormat + ")";
        }
    }

    public static String getImageLayoutName(int layout) {
        switch (layout) {
            case VK_IMAGE_LAYOUT_UNDEFINED:
                return "VK_IMAGE_LAYOUT_UNDEFINED";
            case VK_IMAGE_LAYOUT_GENERAL:
                return "VK_IMAGE_LAYOUT_GENERAL";
            case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
                return "VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL";
            case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
                return "VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL";
            case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
                return "VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL";
            case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
                return "VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL";
            case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
                return "VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL";
            case VK_IMAGE_LAYOUT_PRESENT_SRC_KHR:
                return "VK_IMAGE_LAYOUT_PRESENT_SRC_KHR";
            default:
                return "VK_IMAGE_LAYOUT_UNKNOWN(" + layout + ")";
        }
    }

    public static boolean isValidHandle(long handle) {
        return handle != 0 && handle != -1;
    }

    public static void logVulkanError(String operation, int result) {
        LOGGER.error("Vulkan : {}, : {}", operation, result);
    }

    public static boolean isSuccess(int vkResult) {
        return vkResult == 0;
    }

    public static boolean checkExtensionSupport(String extensionName) {
        if (extensionName == null || extensionName.isEmpty()) {
            return false;
        }

        if (FSR3Native.isVulkanBackendInitialized()) {
            try {
                boolean supported = FSR3Native.checkDeviceExtensionSupport(extensionName);
                if (supported) {
                    LOGGER.debug("Vulkan {} API", extensionName);
                    return true;
                }
            } catch (Exception e) {
                LOGGER.warn("API，GPU: {}", e.getMessage());
            }
        }

        String gpuName = FSRHardwareManager.getGPUName();
        String gpuLower = gpuName != null ? gpuName.toLowerCase() : "";

        boolean isModernNvidia = gpuLower.contains("rtx") ||
            gpuLower.contains("gtx 16") || gpuLower.contains("gtx 10");
        boolean isModernAMD = gpuLower.contains("rx 5") || gpuLower.contains("rx 6") ||
            gpuLower.contains("rx 7") || gpuLower.contains("rx 8") || gpuLower.contains("vega");
        boolean isModernIntel = gpuLower.contains("arc") || gpuLower.contains("iris xe");
        boolean isModernGPU = isModernNvidia || isModernAMD || isModernIntel;

        switch (extensionName) {
            case "VK_KHR_shader_float16_int8":
                return isModernGPU;
            case "VK_KHR_compute_shader_derivatives":
                return isModernNvidia || isModernAMD;
            case "VK_EXT_descriptor_buffer":
                return isModernNvidia || isModernAMD;
            case "VK_KHR_buffer_device_address":
                return isModernGPU;
            case "VK_KHR_external_memory":
            case "VK_KHR_external_memory_win32":
            case "VK_KHR_external_memory_fd":
                return true;
            case "VK_KHR_external_semaphore":
            case "VK_KHR_external_semaphore_win32":
            case "VK_KHR_external_semaphore_fd":
                return true;
            case "VK_KHR_swapchain":
            case "VK_KHR_surface":
                return true;
            default:
                LOGGER.debug(" Vulkan : {}", extensionName);
                return false;
        }
    }

    public static VulkanImageInfo createImageInfo(int width, int height, int format, int usage) {
        return new VulkanImageInfo(width, height, format, usage);
    }

    public static class VulkanImageInfo {
        public final int width;
        public final int height;
        public final int format;
        public final int usage;
        public final long size;

        public VulkanImageInfo(int width, int height, int format, int usage) {
            this.width = width;
            this.height = height;
            this.format = format;
            this.usage = usage;
            this.size = calculateImageSize(width, height, format);
        }

        @Override
        public String toString() {
            return String.format("VulkanImageInfo{width=%d, height=%d, format=%s, usage=0x%X, size=%d}",
                width, height, getFormatName(format), usage, size);
        }
    }

    public static VulkanBufferInfo createBufferInfo(long size, int usage, int memoryProperties) {
        return new VulkanBufferInfo(size, usage, memoryProperties);
    }

    public static class VulkanBufferInfo {
        public final long size;
        public final int usage;
        public final int memoryProperties;
        public final long alignedSize;

        public VulkanBufferInfo(long size, int usage, int memoryProperties) {
            this.size = size;
            this.usage = usage;
            this.memoryProperties = memoryProperties;
            this.alignedSize = alignMemory(size, 256);
        }

        @Override
        public String toString() {
            return String.format("VulkanBufferInfo{size=%d, alignedSize=%d, usage=0x%X, memoryProperties=0x%X}",
                size, alignedSize, usage, memoryProperties);
        }
    }
}
