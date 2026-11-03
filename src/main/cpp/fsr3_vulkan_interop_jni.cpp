#include <jni.h>
#include <cstring>
#include <cstdio>
#include <new>
#include <vulkan/vulkan.h>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN

#endif
#ifndef NOMINMAX

#endif
#include <windows.h>
#endif

#define LOG_TAG "VulkanInteropJNI"
#include "fsr_logger.h"

#include "fsr3_globals.h"

struct TextureCache {
    VkImage vkImage;
    VkDeviceMemory vkMemory;
    VkImageView imageView;
    uint32_t glTextureId;
    uint32_t width;
    uint32_t height;
    VkFormat format;
    bool isValid;
    bool vkImageOwned;
};

static TextureCache g_textureCache[16];
static int g_cacheCount = 0;
static std::mutex g_textureCacheMutex;

static TextureCache* FindOrCreateTextureCache(VkImage vkImage, uint32_t width, uint32_t height) {
    std::lock_guard<std::mutex> lock(g_textureCacheMutex);

    for (int i = 0; i < g_cacheCount; i++) {
        if (g_textureCache[i].vkImage == vkImage && g_textureCache[i].isValid) {
            return &g_textureCache[i];
        }
    }

    if (g_cacheCount >= 16) {
        LOGE("Texture cache is full");
        return nullptr;
    }

    TextureCache* cache = &g_textureCache[g_cacheCount++];
    cache->vkImage = vkImage;
    cache->glTextureId = 0;
    cache->width = width;
    cache->height = height;
    cache->format = VK_FORMAT_R8G8B8A8_UNORM;
    cache->isValid = true;
    cache->vkMemory = VK_NULL_HANDLE;
    cache->imageView = VK_NULL_HANDLE;
    cache->vkImageOwned = false;

    return cache;
}

static void CleanupTextureCache() {
    std::lock_guard<std::mutex> lock(g_textureCacheMutex);
    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    for (int i = 0; i < g_cacheCount; i++) {
        if (g_textureCache[i].imageView != VK_NULL_HANDLE && deviceManager.getDevice() != VK_NULL_HANDLE) {
            vkDestroyImageView(deviceManager.getDevice(), g_textureCache[i].imageView, nullptr);
            g_textureCache[i].imageView = VK_NULL_HANDLE;
        }
        if (g_textureCache[i].vkMemory != VK_NULL_HANDLE && deviceManager.getDevice() != VK_NULL_HANDLE) {
            vkFreeMemory(deviceManager.getDevice(), g_textureCache[i].vkMemory, nullptr);
            g_textureCache[i].vkMemory = VK_NULL_HANDLE;
        }
        if (g_textureCache[i].vkImageOwned && g_textureCache[i].vkImage != VK_NULL_HANDLE && deviceManager.getDevice() != VK_NULL_HANDLE) {
            vkDestroyImage(deviceManager.getDevice(), g_textureCache[i].vkImage, nullptr);
            LOGD("CleanupTextureCache: Destroyed owned VkImage");
        }
        g_textureCache[i].vkImage = VK_NULL_HANDLE;
        g_textureCache[i].isValid = false;
    }
    g_cacheCount = 0;
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_framegeneration_fsr3_FSR3Native_isVulkanGLSharingSupported(
    JNIEnv* env,
    jclass clazz
) {
    if (!env) return JNI_FALSE;
    bool supported = false;

    #ifdef _WIN32
    LOGI("Checking Vulkan-GL sharing support...");

    auto& deviceManager = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager();
    if (deviceManager.getDevice() != VK_NULL_HANDLE && deviceManager.getPhysicalDevice() != VK_NULL_HANDLE) {
        VkExternalBufferProperties externalBufferProps = {};
        externalBufferProps.sType = VK_STRUCTURE_TYPE_EXTERNAL_BUFFER_PROPERTIES;

        VkPhysicalDeviceExternalBufferInfo bufferInfo = {};
        bufferInfo.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_BUFFER_INFO;
        bufferInfo.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
        bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;

        vkGetPhysicalDeviceExternalBufferProperties(deviceManager.getPhysicalDevice(), &bufferInfo, &externalBufferProps);

        if ((externalBufferProps.externalMemoryProperties.compatibleHandleTypes & VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT) != 0) {
            supported = true;
            LOG_INFO("[OK] Vulkan-GL sharing: External memory handle compatible");
        } else {
            LOGW("[WARN] Vulkan-GL sharing: External memory handle incompatible");
        }

        VkExternalSemaphoreProperties externalSemaphoreProps = {};
        externalSemaphoreProps.sType = VK_STRUCTURE_TYPE_EXTERNAL_SEMAPHORE_PROPERTIES;

        VkPhysicalDeviceExternalSemaphoreInfo semaphoreInfo = {};
        semaphoreInfo.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_SEMAPHORE_INFO;
        semaphoreInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;

        vkGetPhysicalDeviceExternalSemaphoreProperties(deviceManager.getPhysicalDevice(), &semaphoreInfo, &externalSemaphoreProps);

        if ((externalSemaphoreProps.compatibleHandleTypes & VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT) != 0) {
            supported &= true;
            LOG_INFO("[OK] Vulkan-GL sharing: External semaphore handle compatible");
        } else {
            LOG_WARN("[WARN] Vulkan-GL sharing: External semaphore handle incompatible");
        }
    } else {
        LOG_WARN("Vulkan device not initialized, cannot check sharing support");
        supported = false;
    }

    if (supported) {
        LOG_INFO("Vulkan-GL sharing supported on Windows");
        return JNI_TRUE;
    } else {
        LOG_INFO("Vulkan-GL sharing partially or not supported on Windows");
        return JNI_FALSE;
    }
    #else
    LOG_INFO("Vulkan-GL sharing not supported on this platform");
    return JNI_FALSE;
    #endif
}

extern "C" JNIEXPORT jlongArray JNICALL
Java_com_framegeneration_fsr3_FSR3Native_GetAllSharedTextures(
    JNIEnv* env,
    jclass clazz
) {
    if (!env) return nullptr;
    std::lock_guard<std::mutex> lock(g_textureCacheMutex);

    int count = g_cacheCount;
    if (count == 0) {
        jlongArray emptyResult = env->NewLongArray(0);
        if (emptyResult == nullptr) {
            LOGE("GetAllSharedTextures: NewLongArray(0) failed");
            return nullptr;
        }
        return emptyResult;
    }

    jlongArray result = env->NewLongArray(count * 2);
    if (result == nullptr) {
        LOGE("GetAllSharedTextures: NewLongArray failed");
        return nullptr;
    }

    jlong* data = new (std::nothrow) jlong[count * 2];
    if (!data) {
        LOGE("GetAllSharedTextures: Failed to allocate data array");
        return nullptr;
    }

    for (int i = 0; i < count; i++) {
        data[i * 2] = (jlong)g_textureCache[i].glTextureId;
        data[i * 2 + 1] = (jlong)g_textureCache[i].vkImage;
    }

    env->SetLongArrayRegion(result, 0, count * 2, data);
    delete[] data;

    return result;
}

void CleanupVulkanInteropResources() {
    CleanupTextureCache();
#ifdef _WIN32
    LOGI("CleanupVulkanInteropResources: Texture cache cleaned up");
#endif
}
