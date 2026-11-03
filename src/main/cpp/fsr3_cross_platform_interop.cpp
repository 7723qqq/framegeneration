#ifdef _WIN32
#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR 1
#endif
#elif defined(__linux__)
#ifndef VK_USE_PLATFORM_XCB_KHR
#define VK_USE_PLATFORM_XCB_KHR 1
#endif
#endif

#include "fsr3_cross_platform_interop.h"
#include "fsr3_globals.h"
#include "fsr_log.h"

#include <cstdio>
#include <cstring>

#if defined(_WIN32)
#include <windows.h>
#elif defined(__linux__)
#include <sys/mman.h>
#include <unistd.h>
#include <fcntl.h>
#endif

namespace fsr3 {
namespace interop {

static uint32_t FindMemoryType(
    VkPhysicalDevice physicalDevice,
    uint32_t typeFilter,
    VkMemoryPropertyFlags properties
) {
    if (physicalDevice == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("[FindMemoryType] physicalDevice is VK_NULL_HANDLE");
        return UINT32_MAX;
    }

    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((typeFilter & (1 << i)) &&
            (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }

    FSR_LOG_ERROR("[FindMemoryType] No suitable memory type found (filter=0x%X, flags=0x%X)",
                  typeFilter, properties);
    return UINT32_MAX;
}

#if defined(_WIN32)

typedef VkResult (VKAPI_PTR *PFN_vkGetMemoryWin32HandleKHR)(
    VkDevice device,
    const VkMemoryGetWin32HandleInfoKHR* pGetWin32HandleInfo,
    HANDLE* pHandle
);

bool CreateWin32SharedTexture(
    VkDevice device,
    VkPhysicalDevice physicalDevice,
    VkImage vkImage,
    uint32_t width,
    uint32_t height,
    VkFormat format,
    SharedTextureInfo* outInfo
) {
    (void)format;  // reserved for future use
    if (!outInfo) {
        FSR_LOG_ERROR("[CreateWin32SharedTexture] outInfo is null");
        return false;
    }

    if (device == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("[CreateWin32SharedTexture] device is VK_NULL_HANDLE");
        return false;
    }

    if (physicalDevice == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("[CreateWin32SharedTexture] physicalDevice is VK_NULL_HANDLE");
        return false;
    }

    if (vkImage == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("[CreateWin32SharedTexture] vkImage is VK_NULL_HANDLE");
        return false;
    }

    if (width == 0 || height == 0) {
        FSR_LOG_ERROR("[CreateWin32SharedTexture] Invalid dimensions %ux%u", width, height);
        return false;
    }

    outInfo->memory = VK_NULL_HANDLE;
    outInfo->size = 0;
    outInfo->win32Handle = nullptr;
    outInfo->fd = -1;
    outInfo->isValid = false;

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(device, vkImage, &memRequirements);

    if (memRequirements.size == 0) {
        FSR_LOG_ERROR("[CreateWin32SharedTexture] Image memory requirements report zero size");
        return false;
    }

    uint32_t memoryTypeIndex = FindMemoryType(
        physicalDevice,
        memRequirements.memoryTypeBits,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
    );

    if (memoryTypeIndex == UINT32_MAX) {
        FSR_LOG_ERROR("[CreateWin32SharedTexture] Failed to find DEVICE_LOCAL memory type");
        return false;
    }

    VkExportMemoryAllocateInfo exportMemoryInfo = {};
    exportMemoryInfo.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO;
    exportMemoryInfo.pNext = nullptr;
    exportMemoryInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    VkMemoryAllocateInfo allocateInfo = {};
    allocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocateInfo.pNext = &exportMemoryInfo;
    allocateInfo.allocationSize = memRequirements.size;
    allocateInfo.memoryTypeIndex = memoryTypeIndex;

    VkDeviceMemory vkMemory = VK_NULL_HANDLE;
    VkResult result = vkAllocateMemory(device, &allocateInfo, nullptr, &vkMemory);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("[CreateWin32SharedTexture] vkAllocateMemory failed: %d", result);
        return false;
    }

    result = vkBindImageMemory(device, vkImage, vkMemory, 0);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("[CreateWin32SharedTexture] vkBindImageMemory failed: %d", result);
        vkFreeMemory(device, vkMemory, nullptr);
        return false;
    }

    PFN_vkGetMemoryWin32HandleKHR vkGetMemoryWin32HandleKHR =
        (PFN_vkGetMemoryWin32HandleKHR)vkGetDeviceProcAddr(device, "vkGetMemoryWin32HandleKHR");
    if (!vkGetMemoryWin32HandleKHR) {
        FSR_LOG_ERROR("[CreateWin32SharedTexture] vkGetMemoryWin32HandleKHR not available");
        vkFreeMemory(device, vkMemory, nullptr);
        return false;
    }

    VkMemoryGetWin32HandleInfoKHR handleInfo = {};
    handleInfo.sType = VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR;
    handleInfo.pNext = nullptr;
    handleInfo.memory = vkMemory;
    handleInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT_KHR;

    HANDLE win32Handle = nullptr;
    result = vkGetMemoryWin32HandleKHR(device, &handleInfo, &win32Handle);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("[CreateWin32SharedTexture] vkGetMemoryWin32HandleKHR failed: %d", result);
        vkFreeMemory(device, vkMemory, nullptr);
        return false;
    }

    if (!win32Handle) {
        FSR_LOG_ERROR("[CreateWin32SharedTexture] Exported Win32 handle is null");
        vkFreeMemory(device, vkMemory, nullptr);
        return false;
    }

    outInfo->memory = vkMemory;
    outInfo->size = memRequirements.size;
    outInfo->win32Handle = win32Handle;
    outInfo->fd = -1;
    outInfo->isValid = true;

    FSR_LOG_INFO("[CreateWin32SharedTexture] Created shared texture %ux%u, size=%llu, handle=%p",
                width, height, (unsigned long long)memRequirements.size, win32Handle);
    return true;
}

void CleanupWin32SharedTexture(VkDevice device, SharedTextureInfo* info) {
    if (!info) return;

    if (info->memory != VK_NULL_HANDLE) {
        vkFreeMemory(device, info->memory, nullptr);
        info->memory = VK_NULL_HANDLE;
    }

    if (info->win32Handle != nullptr) {
        CloseHandle(info->win32Handle);
        info->win32Handle = nullptr;
    }

    info->isValid = false;
}

#elif defined(__linux__)

typedef VkResult (VKAPI_PTR *PFN_vkGetMemoryFdKHR)(
    VkDevice device,
    const VkMemoryGetFdInfoKHR* pGetFdInfo,
    int* pFd
);

bool CreateLinuxSharedTexture(
    VkDevice device,
    VkPhysicalDevice physicalDevice,
    VkImage vkImage,
    uint32_t width,
    uint32_t height,
    VkFormat format,
    SharedTextureInfo* outInfo
) {
    if (!outInfo) {
        FSR_LOG_ERROR("[CreateLinuxSharedTexture] outInfo is null");
        return false;
    }

    if (device == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("[CreateLinuxSharedTexture] device is VK_NULL_HANDLE");
        return false;
    }

    if (physicalDevice == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("[CreateLinuxSharedTexture] physicalDevice is VK_NULL_HANDLE");
        return false;
    }

    if (vkImage == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("[CreateLinuxSharedTexture] vkImage is VK_NULL_HANDLE");
        return false;
    }

    if (width == 0 || height == 0) {
        FSR_LOG_ERROR("[CreateLinuxSharedTexture] Invalid dimensions %ux%u", width, height);
        return false;
    }

    outInfo->memory = VK_NULL_HANDLE;
    outInfo->size = 0;
    outInfo->fd = -1;
    outInfo->win32Handle = nullptr;
    outInfo->isValid = false;

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(device, vkImage, &memRequirements);

    if (memRequirements.size == 0) {
        FSR_LOG_ERROR("[CreateLinuxSharedTexture] Image memory requirements report zero size");
        return false;
    }

    uint32_t memoryTypeIndex = FindMemoryType(
        physicalDevice,
        memRequirements.memoryTypeBits,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT
    );

    if (memoryTypeIndex == UINT32_MAX) {
        FSR_LOG_ERROR("[CreateLinuxSharedTexture] Failed to find DEVICE_LOCAL memory type");
        return false;
    }

    VkExportMemoryAllocateInfo exportMemoryInfo = {};
    exportMemoryInfo.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO;
    exportMemoryInfo.pNext = nullptr;
    exportMemoryInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;

    VkMemoryAllocateInfo allocateInfo = {};
    allocateInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocateInfo.pNext = &exportMemoryInfo;
    allocateInfo.allocationSize = memRequirements.size;
    allocateInfo.memoryTypeIndex = memoryTypeIndex;

    VkDeviceMemory vkMemory = VK_NULL_HANDLE;
    VkResult result = vkAllocateMemory(device, &allocateInfo, nullptr, &vkMemory);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("[CreateLinuxSharedTexture] vkAllocateMemory failed: %d", result);
        return false;
    }

    result = vkBindImageMemory(device, vkImage, vkMemory, 0);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("[CreateLinuxSharedTexture] vkBindImageMemory failed: %d", result);
        vkFreeMemory(device, vkMemory, nullptr);
        return false;
    }

    PFN_vkGetMemoryFdKHR vkGetMemoryFdKHR =
        (PFN_vkGetMemoryFdKHR)vkGetDeviceProcAddr(device, "vkGetMemoryFdKHR");
    if (!vkGetMemoryFdKHR) {
        FSR_LOG_ERROR("[CreateLinuxSharedTexture] vkGetMemoryFdKHR not available");
        vkFreeMemory(device, vkMemory, nullptr);
        return false;
    }

    VkMemoryGetFdInfoKHR fdInfo = {};
    fdInfo.sType = VK_STRUCTURE_TYPE_MEMORY_GET_FD_INFO_KHR;
    fdInfo.pNext = nullptr;
    fdInfo.memory = vkMemory;
    fdInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT_KHR;

    int fd = -1;
    result = vkGetMemoryFdKHR(device, &fdInfo, &fd);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("[CreateLinuxSharedTexture] vkGetMemoryFdKHR failed: %d", result);
        vkFreeMemory(device, vkMemory, nullptr);
        return false;
    }

    if (fd < 0) {
        FSR_LOG_ERROR("[CreateLinuxSharedTexture] Exported file descriptor is invalid");
        vkFreeMemory(device, vkMemory, nullptr);
        return false;
    }

    outInfo->memory = vkMemory;
    outInfo->size = memRequirements.size;
    outInfo->fd = fd;
    outInfo->win32Handle = nullptr;
    outInfo->isValid = true;

    FSR_LOG_INFO("[CreateLinuxSharedTexture] Created shared texture %ux%u, size=%llu, fd=%d",
                width, height, (unsigned long long)memRequirements.size, fd);
    return true;
}

void CleanupLinuxSharedTexture(VkDevice device, SharedTextureInfo* info) {
    if (!info) return;

    if (info->memory != VK_NULL_HANDLE) {
        vkFreeMemory(device, info->memory, nullptr);
        info->memory = VK_NULL_HANDLE;
    }

    if (info->fd >= 0) {
        close(info->fd);
        info->fd = -1;
    }

    info->isValid = false;
}

#endif

bool CreateSharedTexture(
    VkDevice device,
    VkPhysicalDevice physicalDevice,
    VkImage vkImage,
    uint32_t width,
    uint32_t height,
    VkFormat format,
    SharedTextureInfo* outInfo
) {
#if defined(_WIN32)
    return CreateWin32SharedTexture(device, physicalDevice, vkImage,
                                   width, height, format, outInfo);
#elif defined(__linux__)
    return CreateLinuxSharedTexture(device, physicalDevice, vkImage,
                                   width, height, format, outInfo);
#else
    FSR_LOG_ERROR("Platform not supported for shared texture");
    return false;
#endif
}

void CleanupSharedTexture(VkDevice device, SharedTextureInfo* info) {
#if defined(_WIN32)
    CleanupWin32SharedTexture(device, info);
#elif defined(__linux__)
    CleanupLinuxSharedTexture(device, info);
#endif
}

bool CheckSharedMemorySupport(
    VkPhysicalDevice physicalDevice,
    SharedMemorySupport* outSupport
) {
    if (!outSupport) {
        FSR_LOG_ERROR("[CheckSharedMemorySupport] outSupport is null");
        return false;
    }

    if (physicalDevice == VK_NULL_HANDLE) {
        FSR_LOG_ERROR("[CheckSharedMemorySupport] physicalDevice is VK_NULL_HANDLE");
        return false;
    }

    outSupport->memoryExportSupported = false;
    outSupport->semaphoreExportSupported = false;

    VkPhysicalDeviceExternalImageFormatInfo externalImageFormatInfo = {};
    externalImageFormatInfo.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_IMAGE_FORMAT_INFO;
#if defined(_WIN32)
    externalImageFormatInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
#elif defined(__linux__)
    externalImageFormatInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
#else
    externalImageFormatInfo.handleType = static_cast<VkExternalMemoryHandleTypeFlagBits>(0);
#endif

    VkPhysicalDeviceImageFormatInfo2 formatInfo = {};
    formatInfo.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_IMAGE_FORMAT_INFO_2;
    formatInfo.pNext = &externalImageFormatInfo;
    formatInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
    formatInfo.type = VK_IMAGE_TYPE_2D;
    formatInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    formatInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;

    VkExternalImageFormatProperties externalImageFormatProps = {};
    externalImageFormatProps.sType = VK_STRUCTURE_TYPE_EXTERNAL_IMAGE_FORMAT_PROPERTIES;

    VkImageFormatProperties2 formatProps = {};
    formatProps.sType = VK_STRUCTURE_TYPE_IMAGE_FORMAT_PROPERTIES_2;
    formatProps.pNext = &externalImageFormatProps;

    VkResult result = vkGetPhysicalDeviceImageFormatProperties2(
        physicalDevice, &formatInfo, &formatProps);

    if (result == VK_SUCCESS) {
        outSupport->memoryExportSupported =
            (externalImageFormatProps.externalMemoryProperties.externalMemoryFeatures &
             VK_EXTERNAL_MEMORY_FEATURE_EXPORTABLE_BIT) != 0;
    } else {
        FSR_LOG_WARN("[CheckSharedMemorySupport] Image format properties query failed: %d", result);
    }

    VkPhysicalDeviceExternalSemaphoreInfo semInfo = {};
    semInfo.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_SEMAPHORE_INFO;
#if defined(_WIN32)
    semInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
#elif defined(__linux__)
    semInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_FD_BIT;
#else
    semInfo.handleType = static_cast<VkExternalSemaphoreHandleTypeFlagBits>(0);
#endif

    VkExternalSemaphoreProperties semProps = {};
    semProps.sType = VK_STRUCTURE_TYPE_EXTERNAL_SEMAPHORE_PROPERTIES;

    vkGetPhysicalDeviceExternalSemaphoreProperties(physicalDevice, &semInfo, &semProps);
    outSupport->semaphoreExportSupported =
        (semProps.externalSemaphoreFeatures & VK_EXTERNAL_SEMAPHORE_FEATURE_EXPORTABLE_BIT) != 0;

    FSR_LOG_INFO("[CheckSharedMemorySupport] memoryExport=%d, semaphoreExport=%d",
                 outSupport->memoryExportSupported ? 1 : 0,
                 outSupport->semaphoreExportSupported ? 1 : 0);
    return true;
}

} // namespace interop
} // namespace fsr3
