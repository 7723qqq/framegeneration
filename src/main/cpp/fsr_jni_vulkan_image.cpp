// Extracted from fsr_jni_impl.cpp (lines 6218-6548)
// Vulkan shared image management (nativeCreate/nativeGet/nativeDestroy)
#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr3_vulkan_utils.h"  // For fsr3::vulkan_utils::findMemoryType

#ifdef _WIN32
#include <excpt.h>
#include <windows.h>
#endif

// ============================================================================
// SEH-protected Win32 handle getter for Vulkan device memory
// ============================================================================
#ifdef _WIN32
static VkResult WINAPI protected_vkGetMemoryWin32HandleKHR(
    VkDevice device,
    VkInstance instance,
    VkDeviceMemory memory,
    HANDLE* pHandle) {
    PFN_vkGetMemoryWin32HandleKHR func = nullptr;

    __try {
        func = reinterpret_cast<PFN_vkGetMemoryWin32HandleKHR>(
            vkGetInstanceProcAddr(instance, "vkGetMemoryWin32HandleKHR"));
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        LOGW("[protected_vkGetMemoryWin32HandleKHR] vkGetInstanceProcAddr crashed (code=%u)",
             GetExceptionCode());
        func = nullptr;
    }

    if (!func && device != VK_NULL_HANDLE) {
        __try {
            func = reinterpret_cast<PFN_vkGetMemoryWin32HandleKHR>(
                vkGetDeviceProcAddr(device, "vkGetMemoryWin32HandleKHR"));
        } __except(EXCEPTION_EXECUTE_HANDLER) {
            LOGW("[protected_vkGetMemoryWin32HandleKHR] vkGetDeviceProcAddr crashed (code=%u)",
                 GetExceptionCode());
            func = nullptr;
        }
    }

    if (!func) {
        return VK_ERROR_EXTENSION_NOT_PRESENT;
    }

    __try {
        VkMemoryGetWin32HandleInfoKHR handleInfo = {};
        handleInfo.sType = VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR;
        handleInfo.memory = memory;
        handleInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
        return func(device, &handleInfo, pHandle);
    } __except(EXCEPTION_EXECUTE_HANDLER) {
        LOGW("[protected_vkGetMemoryWin32HandleKHR] vkGetMemoryWin32HandleKHR crashed (code=%u)",
             GetExceptionCode());
        return VK_ERROR_OUT_OF_HOST_MEMORY;
    }
}
#endif

// ============================================================================
// Vulkan shared image JNI functions (6 functions, ~330 lines)
// ============================================================================

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCreateVulkanSharedImage(
    JNIEnv* env, jclass clazz,
    jint width, jint height, jint format, jint usage) {
FSR_JNI_ENV_CHECK(env, 0);

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE || fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice() == VK_NULL_HANDLE) {
        LOGE("[nativeCreateVulkanSharedImage] Vulkan not initialized");
        return 0;
    }

    VkFormat vkFormat = static_cast<VkFormat>(format);
    VkImageUsageFlags vkUsage = static_cast<VkImageUsageFlags>(usage);

    VkExternalMemoryImageCreateInfo externalImageInfo = {};
    externalImageInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
#ifdef _WIN32
    externalImageInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
#else
    externalImageInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_FD_BIT;
#endif

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.pNext = &externalImageInfo;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = vkFormat;
    imageInfo.extent.width = static_cast<uint32_t>(width);
    imageInfo.extent.height = static_cast<uint32_t>(height);
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = vkUsage | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VkImage image = VK_NULL_HANDLE;
    VkResult result = vkCreateImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &imageInfo, nullptr, &image);
    if (result != VK_SUCCESS) {
        LOGE("[nativeCreateVulkanSharedImage] vkCreateImage failed: %d", result);
        return 0;
    }

    VkMemoryRequirements memReqs = {};
    vkGetImageMemoryRequirements(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), image, &memReqs);

    uint32_t memoryTypeIndex = fsr3::vulkan_utils::findMemoryType(
        fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), memReqs.memoryTypeBits,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (memoryTypeIndex == UINT32_MAX) {
        LOGE("[nativeCreateVulkanSharedImage] No suitable memory type found");
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), image, nullptr);
        return 0;
    }

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

#ifdef _WIN32
    // Exportable allocation so the image can be shared with OpenGL.
    VkExportMemoryAllocateInfo exportAllocInfo = {};
    exportAllocInfo.sType = VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO;
    exportAllocInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    allocInfo.pNext = &exportAllocInfo;
#endif

    VkDeviceMemory deviceMemory = VK_NULL_HANDLE;
    result = vkAllocateMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &allocInfo, nullptr, &deviceMemory);
    if (result != VK_SUCCESS) {
        LOGE("[nativeCreateVulkanSharedImage] vkAllocateMemory failed: %d", result);
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), image, nullptr);
        return 0;
    }

    result = vkBindImageMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), image, deviceMemory, 0);
    if (result != VK_SUCCESS) {
        LOGE("[nativeCreateVulkanSharedImage] vkBindImageMemory failed: %d", result);
        vkFreeMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), deviceMemory, nullptr);
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), image, nullptr);
        return 0;
    }

    uint64_t imageKey = reinterpret_cast<uint64_t>(image);
    VulkanSharedImageInfo info = {};
    info.handle = nullptr;
    info.width = static_cast<uint32_t>(width);
    info.height = static_cast<uint32_t>(height);
    info.vkImageId = imageKey;
    info.deviceMemory = deviceMemory;
    info.memorySize = static_cast<uint32_t>(memReqs.size);
    info.format = vkFormat;

#ifdef _WIN32
    // Export the Win32 handle now; the lazy exporter only caches it later.
    {
        VkDevice dev = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
        PFN_vkGetMemoryWin32HandleKHR pfnGetMemoryWin32Handle =
            reinterpret_cast<PFN_vkGetMemoryWin32HandleKHR>(vkGetDeviceProcAddr(dev, "vkGetMemoryWin32HandleKHR"));
        if (pfnGetMemoryWin32Handle != nullptr) {
            VkMemoryGetWin32HandleInfoKHR getHandleInfo = {};
            getHandleInfo.sType = VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR;
            getHandleInfo.memory = deviceMemory;
            getHandleInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
            HANDLE sharedHandle = nullptr;
            if (pfnGetMemoryWin32Handle(dev, &getHandleInfo, &sharedHandle) == VK_SUCCESS && sharedHandle != nullptr) {
                info.handle = sharedHandle;
            } else {
                LOGE("[nativeCreateVulkanSharedImage] Win32 handle export failed, image not shareable");
                vkFreeMemory(dev, deviceMemory, nullptr);
                vkDestroyImage(dev, image, nullptr);
                return 0;
            }
        } else {
            LOGE("[nativeCreateVulkanSharedImage] vkGetMemoryWin32HandleKHR unavailable, image not shareable");
            VkDevice dev2 = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
            vkFreeMemory(dev2, deviceMemory, nullptr);
            vkDestroyImage(dev2, image, nullptr);
            return 0;
        }
    }
#endif

    g_vkSharedImages[imageKey] = info;

    LOGI("[nativeCreateVulkanSharedImage] Created shared image: 0x%llX (%dx%d format=%d)",
         (unsigned long long)imageKey, width, height, format);

    return reinterpret_cast<jlong>(image);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetVulkanSharedImageHandle(
    JNIEnv* env, jclass clazz, jlong imageId) {
FSR_JNI_ENV_CHECK(env, 0);

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (imageId == 0) {
        LOGW("[nativeGetVulkanSharedImageHandle] Invalid imageId=0");
        return 0;
    }

    auto it = g_vkSharedImages.find(static_cast<uint64_t>(imageId));
    if (it == g_vkSharedImages.end()) {
        LOGW("[nativeGetVulkanSharedImageHandle] Image 0x%llX not found in tracking map (size=%zu)",
             (unsigned long long)imageId, g_vkSharedImages.size());
        return 0;
    }

    const VulkanSharedImageInfo& info = it->second;

#ifdef _WIN32
    if (info.handle != nullptr) {
        jlong handle = reinterpret_cast<jlong>(info.handle);
        LOGD("[nativeGetVulkanSharedImageHandle] Cached handle for image 0x%llX: 0x%llX",
             (unsigned long long)imageId, (unsigned long long)handle);
        return handle;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE || fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getInstance() == VK_NULL_HANDLE) {
        LOGW("[nativeGetVulkanSharedImageHandle] Vulkan not initialized (device=%p, instance=%p)",
             (void*)fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), (void*)fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getInstance());
        return static_cast<jlong>(info.vkImageId);
    }

    if (info.deviceMemory == VK_NULL_HANDLE) {
        LOGW("[nativeGetVulkanSharedImageHandle] No device memory for image 0x%llX, returning image ID as handle",
             (unsigned long long)imageId);
        return static_cast<jlong>(info.vkImageId);
    }

    HANDLE win32Handle = NULL;
    VkResult result = protected_vkGetMemoryWin32HandleKHR(
        fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getInstance(), info.deviceMemory, &win32Handle);

    if (result == VK_SUCCESS && win32Handle == NULL) {
        LOGW("[nativeGetVulkanSharedImageHandle] vkGetMemoryWin32HandleKHR returned VK_SUCCESS but NULL handle");
        return static_cast<jlong>(info.vkImageId);
    }
    if (result != VK_SUCCESS) {
        LOGW("[nativeGetVulkanSharedImageHandle] Failed to get Win32 handle: %d, falling back to image ID", result);
        return static_cast<jlong>(info.vkImageId);
    }

    g_vkSharedImages[static_cast<uint64_t>(imageId)].handle =
        reinterpret_cast<void*>(win32Handle);

    LOGI("[nativeGetVulkanSharedImageHandle] Got Win32 handle for image 0x%llX: %p",
         (unsigned long long)imageId, (void*)win32Handle);

    return reinterpret_cast<jlong>(win32Handle);
#else
    LOGD("[nativeGetVulkanSharedImageHandle] Non-Windows platform, returning image ID");
    return static_cast<jlong>(info.vkImageId);
#endif
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetVulkanSharedImageSize(
    JNIEnv* env, jclass clazz, jlong imageId) {
FSR_JNI_ENV_CHECK(env, 0);

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    auto it = g_vkSharedImages.find(static_cast<uint64_t>(imageId));
    if (it == g_vkSharedImages.end()) {
        LOGW("[nativeGetVulkanSharedImageSize] Image 0x%llX not found",
             (unsigned long long)imageId);
        return 0;
    }

    const VulkanSharedImageInfo& info = it->second;
    jlong size = static_cast<jlong>(info.memorySize);

    LOGD("[nativeGetVulkanSharedImageSize] Image 0x%llX size: %lld bytes",
         (unsigned long long)imageId, (long long)size);
    return size;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDestroyVulkanSharedImage(
    JNIEnv* env, jclass clazz, jlong imageId) {
FSR_JNI_ENV_CHECK_VOID(env);

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    auto it = g_vkSharedImages.find(static_cast<uint64_t>(imageId));
    if (it == g_vkSharedImages.end()) {
        LOGW("[nativeDestroyVulkanSharedImage] Image 0x%llX not found, skipping",
             (unsigned long long)imageId);
        return;
    }

    VulkanSharedImageInfo& info = it->second;

    LOGI("[nativeDestroyVulkanSharedImage] Destroying image 0x%llX (memory: 0x%llX)",
         (unsigned long long)imageId, (unsigned long long)(uintptr_t)info.deviceMemory);

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() != VK_NULL_HANDLE) {
        if (info.vkImageId != 0) {
            VkImage vkImg = reinterpret_cast<VkImage>(static_cast<uintptr_t>(info.vkImageId));
            vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), vkImg, nullptr);
            LOGD("[nativeDestroyVulkanSharedImage] Destroyed VkImage");
        }

        if (info.deviceMemory != VK_NULL_HANDLE) {
            vkFreeMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), info.deviceMemory, nullptr);
            LOGD("[nativeDestroyVulkanSharedImage] Freed device memory");
        }
    }

#ifdef _WIN32
    if (info.handle != nullptr) {
        CloseHandle(reinterpret_cast<HANDLE>(info.handle));
        LOGD("[nativeDestroyVulkanSharedImage] Closed Win32 handle");
    }
#endif

    g_vkSharedImages.erase(it);
    LOGI("[nativeDestroyVulkanSharedImage] Image 0x%llX destroyed successfully",
         (unsigned long long)imageId);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetVulkanImageHandle(
    JNIEnv* env, jclass clazz, jlong imageId) {
FSR_JNI_ENV_CHECK(env, 0);

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    auto it = g_vkSharedImages.find(static_cast<uint64_t>(imageId));
    if (it == g_vkSharedImages.end()) {
        LOGW("[nativeGetVulkanImageHandle] Image 0x%llX not found",
             (unsigned long long)imageId);
        return 0;
    }

    return imageId;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetVulkanImageViewHandle(
    JNIEnv* env, jclass clazz, jlong imageId) {
FSR_JNI_ENV_CHECK(env, 0);

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    auto it = g_vkSharedImages.find(static_cast<uint64_t>(imageId));
    if (it == g_vkSharedImages.end()) {
        LOGW("[nativeGetVulkanImageViewHandle] Image 0x%llX not found",
             (unsigned long long)imageId);
        return 0;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[nativeGetVulkanImageViewHandle] Vulkan device not initialized");
        return 0;
    }

    const VulkanSharedImageInfo& info = it->second;
    VkImage vkImage = reinterpret_cast<VkImage>(static_cast<uintptr_t>(info.vkImageId));

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = vkImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = info.format;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    VkImageView imageView = VK_NULL_HANDLE;
    VkResult result = vkCreateImageView(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &viewInfo, nullptr, &imageView);
    if (result != VK_SUCCESS) {
        LOGE("[nativeGetVulkanImageViewHandle] vkCreateImageView failed: %d", result);
        return 0;
    }

    LOGI("[nativeGetVulkanImageViewHandle] Created image view: 0x%llX for image 0x%llX",
         (unsigned long long)(uintptr_t)imageView, (unsigned long long)imageId);

    // Track created ImageView so it can be destroyed during cleanup
    // s_createdImageViews is a file-scope static for lifecycle tracking
    {
        std::lock_guard<std::mutex> ivLock(g_trackedImageViewsMutex);
        g_trackedImageViews.insert(imageView);
    }

    return reinterpret_cast<jlong>(imageView);
}

// ============================================================================
// Vulkan shared image query JNI functions (2 functions, ~50 lines)
// ============================================================================

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVulkanSharedImageHandle(
    JNIEnv* env, jclass clazz, jlong vkImageId) {
    FSR_JNI_ENV_CHECK(env, 0);
    if (vkImageId == 0) {
        LOGW("[getVulkanSharedImageHandle] Invalid vkImageId=0");
        return 0;
    }
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    auto it = g_vkSharedImages.find(static_cast<uint64_t>(vkImageId));
    if (it != g_vkSharedImages.end()) {
        return static_cast<jlong>(reinterpret_cast<uintptr_t>(it->second.handle));
    }
    LOGW("[getVulkanSharedImageHandle] vkImageId 0x%llX not found in shared image registry",
          (unsigned long long)vkImageId);
    return 0;
}

JNIEXPORT jlongArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_getVulkanSharedImageSize(
    JNIEnv* env, jclass clazz, jlong vkImageId) {
    FSR_JNI_ENV_CHECK(env, 0);
    jlongArray result = env->NewLongArray(2);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (!result) {
        LOGE("[getVulkanSharedImageSize] Failed to allocate jlongArray");
        return nullptr;
    }
    jlong size[2] = {0, 0};
    if (vkImageId == 0) {
        LOGW("[getVulkanSharedImageSize] Invalid vkImageId=0");
        env->SetLongArrayRegion(result, 0, 2, size);
        FSR_JNI_CHECK_EXCEPTION(env, nullptr);
        return result;
    }
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    auto it = g_vkSharedImages.find(static_cast<uint64_t>(vkImageId));
    if (it != g_vkSharedImages.end()) {
        size[0] = static_cast<jlong>(it->second.width);
        size[1] = static_cast<jlong>(it->second.height);
        LOGI("[getVulkanSharedImageSize] vkImageId 0x%llX -> %lldx%lld",
              (unsigned long long)vkImageId, (long long)size[0], (long long)size[1]);
    } else {
        LOGW("[getVulkanSharedImageSize] vkImageId 0x%llX not found", (unsigned long long)vkImageId);
    }
    env->SetLongArrayRegion(result, 0, 2, size);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    return result;
}
