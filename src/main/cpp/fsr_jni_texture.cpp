// Extracted from fsr_jni_impl.cpp
#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr3_vulkan_utils.h"
#include "ffx_opengl_backend.h"

// Line 2058-2197
JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_importGLTexture__JIIIIJ(
    JNIEnv* env, jclass clazz, jlong contextHandle, jint glTextureId,
    jint width, jint height, jint format, jlong sharedHandle) {
FSR_JNI_ENV_CHECK(env, 0);

    LOGI("[importGLTexture] glTex=%d, %dx%d, format=%d, sharedHandle=0x%llX",
         glTextureId, width, height, format, (unsigned long long)sharedHandle);

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[importGLTexture] Vulkan device not initialized");
        return 0;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice() == VK_NULL_HANDLE) {
        LOGE("[importGLTexture] Vulkan physical device not initialized");
        return 0;
    }

    if (width <= 0 || height <= 0) {
        LOGE("[importGLTexture] Invalid dimensions %dx%d", width, height);
        return 0;
    }

    VkFormat vkFormat = static_cast<VkFormat>(format);
    if (vkFormat == static_cast<VkFormat>(0)) {  // VK_FORMAT_UNDEFINED
        vkFormat = VK_FORMAT_R8G8B8A8_UNORM;  // VK_FORMAT_R8G8B8A8_UNORM
    }

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    VkExternalMemoryImageCreateInfo externalInfo = {};
    externalInfo.sType = VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_IMAGE_CREATE_INFO;
    externalInfo.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.pNext = &externalInfo;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = static_cast<uint32_t>(width);
    imageInfo.extent.height = static_cast<uint32_t>(height);
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = vkFormat;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT |
                      VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                      VK_IMAGE_USAGE_STORAGE_BIT;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkImage image = VK_NULL_HANDLE;
    VkResult result = vkCreateImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &imageInfo, nullptr, &image);
    if (result != VK_SUCCESS) {
        LOGE("[importGLTexture] vkCreateImage failed: %d", result);
        return 0;
    }

    if (sharedHandle == 0) {
        LOGI("[importGLTexture] No shared handle provided, image created without memory import");
        uint64_t imageKey = reinterpret_cast<uint64_t>(image);
        VulkanSharedImageInfo info = {};
        info.handle = nullptr;
        info.width = static_cast<uint32_t>(width);
        info.height = static_cast<uint32_t>(height);
        info.vkImageId = imageKey;
        info.deviceMemory = VK_NULL_HANDLE;
        info.memorySize = 0;
        info.format = vkFormat;
        g_vkSharedImages[imageKey] = info;
        return reinterpret_cast<jlong>(image);
    }

    VkMemoryRequirements memReqs = {};
    vkGetImageMemoryRequirements(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), image, &memReqs);

    uint32_t memoryTypeIndex = fsr3::vulkan_utils::findMemoryType(
        fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), memReqs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (memoryTypeIndex == UINT32_MAX) {
        LOGW("[importGLTexture] Device-local memory not found, trying any available type");
        memoryTypeIndex = fsr3::vulkan_utils::findMemoryType(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), memReqs.memoryTypeBits, 0);
    }
    if (memoryTypeIndex == UINT32_MAX) {
        LOGE("[importGLTexture] No suitable memory type found");
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), image, nullptr);
        return 0;
    }

#ifdef _WIN32
    VkImportMemoryWin32HandleInfoKHR importInfo = {};
    importInfo.sType = VK_STRUCTURE_TYPE_IMPORT_MEMORY_WIN32_HANDLE_INFO_KHR;
    importInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    importInfo.handle = reinterpret_cast<HANDLE>(sharedHandle);
    importInfo.name = nullptr;

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.pNext = &importInfo;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    VkDeviceMemory deviceMemory = VK_NULL_HANDLE;
    result = vkAllocateMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &allocInfo, nullptr, &deviceMemory);
    if (result != VK_SUCCESS) {
        LOGE("[importGLTexture] vkAllocateMemory (import) failed: %d", result);
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), image, nullptr);
        return 0;
    }
    
    result = vkBindImageMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), image, deviceMemory, 0);
    if (result != VK_SUCCESS) {
        LOGE("[importGLTexture] vkBindImageMemory failed: %d", result);
        vkFreeMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), deviceMemory, nullptr);
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), image, nullptr);
        return 0;
    }

    uint64_t imageKey = reinterpret_cast<uint64_t>(image);
    VulkanSharedImageInfo info = {};
    info.handle = importInfo.handle;
    info.width = static_cast<uint32_t>(width);
    info.height = static_cast<uint32_t>(height);
    info.vkImageId = imageKey;
    info.deviceMemory = deviceMemory;
    info.memorySize = memReqs.size;
    info.format = vkFormat;
    g_vkSharedImages[imageKey] = info;

    LOGI("[importGLTexture] Imported GL texture %d as VkImage %p (memory %p, size %llu)",
         glTextureId, (void*)image, (void*)deviceMemory,
         (unsigned long long)memReqs.size);

    return reinterpret_cast<jlong>(image);
#else
    LOGE("[importGLTexture] Win32 handle import not supported on this platform");
    vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), image, nullptr);
    return 0;
#endif
}

// Line 2199-2206
JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_importGLTextureLegacyWrapper__III(
    JNIEnv* env, jclass clazz, jint glTextureId, jint width, jint height) {
    FSR_JNI_ENV_CHECK(env, 0);
    LOGD("[importGLTexture__III] Simplified import: glTex=%d, %dx%d", glTextureId, width, height);
    return Java_com_framegeneration_fsr3_FSR3Native_importGLTexture__JIIIIJ(
        env, clazz, 0, glTextureId, width, height,
        static_cast<jint>(VK_FORMAT_R8G8B8A8_UNORM), 0);
}

// Line 2208-2254
JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_releaseTexture__JJ(
    JNIEnv* env, jclass clazz, jlong contextHandle, jlong texturePtr) {
    FSR_JNI_ENV_CHECK_VOID(env);
    if (texturePtr == 0) {
        LOGW("[releaseTexture] Invalid texturePtr=0, skipping release");
        return;
    }

    LOGD("[releaseTexture] Releasing texture: 0x%llX (contextHandle: 0x%llX)",
         (unsigned long long)texturePtr, (unsigned long long)contextHandle);

    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    auto it = g_vkSharedImages.find(static_cast<uint64_t>(texturePtr));
    if (it != g_vkSharedImages.end()) {
        VulkanSharedImageInfo& info = it->second;
        LOGD("[releaseTexture] Found tracked VK image: 0x%llX, memory: 0x%llX, size: %llu",
             (unsigned long long)info.vkImageId,
             (unsigned long long)info.deviceMemory,
             (unsigned long long)info.memorySize);

        if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() != VK_NULL_HANDLE && info.vkImageId != 0) {
            VkImage vkImg = reinterpret_cast<VkImage>(static_cast<uintptr_t>(info.vkImageId));
            vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), vkImg, nullptr);
            LOGD("[releaseTexture] Destroyed VK image: 0x%llX", (unsigned long long)info.vkImageId);
        }

        if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() != VK_NULL_HANDLE && info.deviceMemory != VK_NULL_HANDLE) {
            vkFreeMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), info.deviceMemory, nullptr);
            LOGD("[releaseTexture] Freed VK memory: 0x%llX", (unsigned long long)info.deviceMemory);
        }

#ifdef _WIN32
        if (info.handle != nullptr) {
            CloseHandle(static_cast<HANDLE>(info.handle));
            LOGD("[releaseTexture] Closed Win32 handle");
            info.handle = nullptr;
        }
#endif

        if (info.glMemoryObject != 0 && FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT) {
            FSR3OpenGL::GLExtensions::glDeleteMemoryObjectsEXT(1, &info.glMemoryObject);
        }
        if (info.glTexture != 0) {
            glDeleteTextures(1, &info.glTexture);
        }
        g_vkSharedImages.erase(it);
        LOGD("[releaseTexture] Removed from tracking map");
    } else {
        LOGW("[releaseTexture] Texture 0x%llX not found in VK shared images map",
             (unsigned long long)texturePtr);
    }
}

