// Extracted from fsr_jni_impl.cpp (lines 6710-6997)
// Vulkan low-level memory, image, and context native JNI functions
#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr3_vulkan_utils.h"  // For fsr3::vulkan_utils::findMemoryType

// External globals from fsr_jni_globals.h
extern std::atomic<bool> g_vkBackendInitialized;
extern std::atomic<float> g_frameTimeDelta;
extern std::atomic<float> g_upscaleTime;

extern VkPhysicalDeviceMemoryProperties g_vkPhysicalDeviceMemoryProperties;

// ============================================================================
// Vulkan memory allocation JNI functions
// ============================================================================

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeAllocateVulkanMemory(
    JNIEnv* env, jclass clazz, jlong size, jint memoryTypeIndex) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[nativeAllocateVulkanMemory] Vulkan device not initialized");
        return 0;
    }

    if (size <= 0) {
        LOGE("[nativeAllocateVulkanMemory] Invalid size: %lld", static_cast<long long>(size));
        return 0;
    }

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = static_cast<VkDeviceSize>(size);
    allocInfo.memoryTypeIndex = static_cast<uint32_t>(memoryTypeIndex);

    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkResult result = vkAllocateMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &allocInfo, nullptr, &memory);

    if (result != VK_SUCCESS) {
        LOGE("[nativeAllocateVulkanMemory] vkAllocateMemory failed: %d", result);
        return 0;
    }

    jlong handle = reinterpret_cast<jlong>(memory);
    LOGI("[nativeAllocateVulkanMemory] Allocated %lld bytes, type=%d, handle=0x%llX",
         static_cast<long long>(size), memoryTypeIndex, static_cast<unsigned long long>(handle));

    return handle;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCreateVulkanImage__IIII_3I(
    JNIEnv* env, jclass clazz, jint width, jint height, jint format, jint usage, jintArray outMemoryTypeIndex) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[nativeCreateVulkanImage] Vulkan device not initialized");
        return 0;
    }

    if (width <= 0 || height <= 0) {
        LOGE("[nativeCreateVulkanImage] Invalid dimensions: %dx%d", width, height);
        return 0;
    }

    if (outMemoryTypeIndex == nullptr ||
        !fsr3::jni::HasRequiredArrayLength(env->GetArrayLength(outMemoryTypeIndex), 1)) {
        LOGE("[nativeCreateVulkanImage] outMemoryTypeIndex must contain at least one element");
        return 0;
    }

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = static_cast<uint32_t>(width);
    imageInfo.extent.height = static_cast<uint32_t>(height);
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = static_cast<VkFormat>(format);
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = static_cast<VkImageUsageFlags>(usage);
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkImage image = VK_NULL_HANDLE;
    VkResult result = vkCreateImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &imageInfo, nullptr, &image);

    if (result != VK_SUCCESS) {
        LOGE("[nativeCreateVulkanImage] vkCreateImage failed: %d", result);
        return 0;
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), image, &memRequirements);

    uint32_t memoryTypeIndex = 0;
    bool found = false;
    for (uint32_t i = 0; i < g_vkPhysicalDeviceMemoryProperties.memoryTypeCount; i++) {
        if ((memRequirements.memoryTypeBits & (1 << i)) &&
            (g_vkPhysicalDeviceMemoryProperties.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
            memoryTypeIndex = i;
            found = true;
            break;
        }
    }

    if (!found) {
        LOGE("[nativeCreateVulkanImage] Failed to find suitable memory type");
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), image, nullptr);
        return 0;
    }

    jint memType = static_cast<jint>(memoryTypeIndex);
    env->SetIntArrayRegion(outMemoryTypeIndex, 0, 1, &memType);
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), image, nullptr);
        return 0;
    }

    jlong handle = reinterpret_cast<jlong>(image);
    LOGI("[nativeCreateVulkanImage] Created image %dx%d, format=%d, usage=%d, handle=0x%llX",
         width, height, format, usage, static_cast<unsigned long long>(handle));

    return handle;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeFreeVulkanMemory(
    JNIEnv* env, jclass clazz, jlong memoryHandle) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGW("[nativeFreeVulkanMemory] Vulkan device not initialized");
        return;
    }

    if (memoryHandle == 0) {
        LOGW("[nativeFreeVulkanMemory] Invalid memory handle");
        return;
    }

    VkDeviceMemory memory = reinterpret_cast<VkDeviceMemory>(static_cast<uintptr_t>(memoryHandle));
    vkFreeMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), memory, nullptr);

    LOGI("[nativeFreeVulkanMemory] Freed memory handle=0x%llX", static_cast<unsigned long long>(memoryHandle));
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDestroyVulkanImage__J(
    JNIEnv* env, jclass clazz, jlong imageHandle) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGW("[nativeDestroyVulkanImage] Vulkan device not initialized");
        return;
    }

    if (imageHandle == 0) {
        LOGW("[nativeDestroyVulkanImage] Invalid image handle");
        return;
    }

    VkImage image = reinterpret_cast<VkImage>(static_cast<uintptr_t>(imageHandle));
    vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), image, nullptr);

    LOGI("[nativeDestroyVulkanImage] Destroyed image handle=0x%llX", static_cast<unsigned long long>(imageHandle));
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeBindImageMemory(
    JNIEnv* env, jclass clazz, jlong imageHandle, jlong memoryHandle, jlong offset) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[nativeBindImageMemory] Vulkan device not initialized");
        return JNI_FALSE;
    }

    if (imageHandle == 0 || memoryHandle == 0) {
        LOGE("[nativeBindImageMemory] Invalid handles: image=0x%llX, memory=0x%llX",
             static_cast<unsigned long long>(imageHandle),
             static_cast<unsigned long long>(memoryHandle));
        return JNI_FALSE;
    }

    VkImage image = reinterpret_cast<VkImage>(static_cast<uintptr_t>(imageHandle));
    VkDeviceMemory memory = reinterpret_cast<VkDeviceMemory>(static_cast<uintptr_t>(memoryHandle));

    VkResult result = vkBindImageMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), image, memory, static_cast<VkDeviceSize>(offset));
    if (result != VK_SUCCESS) {
        LOGE("[nativeBindImageMemory] vkBindImageMemory failed: %d", result);
        return JNI_FALSE;
    }

    LOGI("[nativeBindImageMemory] Bound image 0x%llX to memory 0x%llX at offset %lld",
         static_cast<unsigned long long>(imageHandle),
         static_cast<unsigned long long>(memoryHandle),
         static_cast<long long>(offset));

    return JNI_TRUE;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetCurrentCommandBuffer(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGW("[nativeGetCurrentCommandBuffer] Vulkan device not initialized");
        return 0;
    }

    if (GetCurrentCommandBuffer() == VK_NULL_HANDLE) {
        if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool() == VK_NULL_HANDLE) {
            LOGE("[nativeGetCurrentCommandBuffer] Command pool not initialized");
            return 0;
        }

        VkCommandBufferAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getCommandPool();
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = 1;

        VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
        VkResult result = vkAllocateCommandBuffers(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &allocInfo, &commandBuffer);
        if (result != VK_SUCCESS) {
            LOGE("[nativeGetCurrentCommandBuffer] vkAllocateCommandBuffers failed: %d", result);
            return 0;
        }

        SetCurrentCommandBuffer(commandBuffer);
        LOGI("[nativeGetCurrentCommandBuffer] Allocated new command buffer");
    }

    jlong handle = reinterpret_cast<jlong>(GetCurrentCommandBuffer());
    LOGD("[nativeGetCurrentCommandBuffer] Returning handle=0x%llX", static_cast<unsigned long long>(handle));

    return handle;
}

JNIEXPORT jfloat JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetRenderScale(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, 0.0f);
    float scale = GetRenderScale();
    LOGD("[nativeGetRenderScale] Render scale: %.4f", scale);
    return scale;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDestroyContext(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    LOGI("[nativeDestroyContext] Destroying FSR3 context");

    if (GetFSR3Context() != nullptr) {
        DestroyFSR3Context();
        SetFSR3Context(nullptr);
    }

    SetVulkanInitialized(false);
    g_vkBackendInitialized.store(false);

    LOGI("[nativeDestroyContext] Context destroyed");
}

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetStats__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    jfloatArray result = env->NewFloatArray(12);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);
    if (!result) {
        LOGE("[nativeGetStats] Failed to create float array");
        return nullptr;
    }

    float stats[12] = {
        static_cast<float>(GetFrameIndex()),
        GetSharpness(),
        static_cast<float>(GetRenderWidth()),
        static_cast<float>(GetRenderHeight()),
        static_cast<float>(GetDisplayWidth()),
        static_cast<float>(GetDisplayHeight()),
        IsFrameGenerationEnabled() ? 1.0f : 0.0f,
        static_cast<float>(GetFSRVersion()),
        GetRenderScale(),
        g_frameTimeDelta.load(),
        static_cast<float>(g_totalFrames.load()),
        g_upscaleTime.load()
    };

    env->SetFloatArrayRegion(result, 0, 12, stats);
    FSR_JNI_CHECK_EXCEPTION(env, nullptr);

    LOGD("[nativeGetStats] Stats: frame=%.0f, sharpness=%.4f, render=%.0fx%.0f, display=%.0fx%.0f, "
         "frameGen=%.0f, version=%.0f, scale=%.4f, delta=%.4f, total=%.0f, upscale=%.4f",
         stats[0], stats[1], stats[2], stats[3], stats[4], stats[5],
         stats[6], stats[7], stats[8], stats[9], stats[10], stats[11]);

    return result;
}

JNIEXPORT jfloatArray JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGetStats__J(
    JNIEnv* env, jclass clazz, jlong contextHandle) {
    FSR_JNI_ENV_CHECK(env, nullptr);
    (void)contextHandle;
    return Java_com_framegeneration_fsr3_FSR3Native_nativeGetStats__(env, clazz);
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCreateVulkanImage__JJIIII(
    JNIEnv* env, jclass clazz, jlong device, jlong physicalDevice,
    jint width, jint height, jint format, jint usage) {
    FSR_JNI_ENV_CHECK(env, 0);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    VkDevice vkDevice = reinterpret_cast<VkDevice>(static_cast<uintptr_t>(device));
    VkPhysicalDevice vkPhysicalDevice = reinterpret_cast<VkPhysicalDevice>(static_cast<uintptr_t>(physicalDevice));
    if (vkDevice == VK_NULL_HANDLE) {
        vkDevice = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice();
        vkPhysicalDevice = fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice();
    }

    if (vkDevice == VK_NULL_HANDLE || width <= 0 || height <= 0) {
        LOGE("[nativeCreateVulkanImage] Invalid device or dimensions: %dx%d", width, height);
        return 0;
    }

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = static_cast<uint32_t>(width);
    imageInfo.extent.height = static_cast<uint32_t>(height);
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = static_cast<VkFormat>(format);
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = static_cast<VkImageUsageFlags>(usage);
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkImage image = VK_NULL_HANDLE;
    VkResult result = vkCreateImage(vkDevice, &imageInfo, nullptr, &image);
    if (result != VK_SUCCESS) {
        LOGE("[nativeCreateVulkanImage] vkCreateImage failed: %d", result);
        return 0;
    }

    jlong handle = reinterpret_cast<jlong>(image);
    LOGI("[nativeCreateVulkanImage] Created image %dx%d, format=%d, usage=%d, handle=0x%llX",
         width, height, format, usage, static_cast<unsigned long long>(handle));
    return handle;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDestroyVulkanImage__JJ(
    JNIEnv* env, jclass clazz, jlong device, jlong image) {
    (void)device;
    Java_com_framegeneration_fsr3_FSR3Native_nativeDestroyVulkanImage__J(env, clazz, image);
}
