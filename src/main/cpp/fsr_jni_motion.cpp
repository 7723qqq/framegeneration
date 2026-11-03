// Extracted from fsr_jni_impl.cpp
#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"

// Line 1912-2056
JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_generateMotionVectors__II_3FI_3J(
    JNIEnv* env, jclass clazz, jint width, jint height, jfloatArray vertices, jint vertexCount, jlongArray outTexture) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    
    if (width <= 0 || height <= 0) {
        LOGE("[generateMotionVectors] Invalid dimensions: %dx%d", width, height);
        return JNI_FALSE;
    }
    
    if (vertexCount <= 0 || vertices == nullptr) {
        LOGE("[generateMotionVectors] Invalid vertex data");
        return JNI_FALSE;
    }
    
    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("[generateMotionVectors] Vulkan device not initialized");
        return JNI_FALSE;
    }
    
    jfloat* vertexData = env->GetFloatArrayElements(vertices, nullptr);
    if (!vertexData) {
        LOGE("[generateMotionVectors] Failed to get vertex data");
        return JNI_FALSE;
    }
    
    VkImage motionImage = VK_NULL_HANDLE;
    VkDeviceMemory motionMemory = VK_NULL_HANDLE;
    VkImageView motionView = VK_NULL_HANDLE;
    
    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = static_cast<uint32_t>(width);
    imageInfo.extent.height = static_cast<uint32_t>(height);
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = static_cast<VkFormat>(VK_FORMAT_R16G16_FLOAT);
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    
    VkResult result = vkCreateImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &imageInfo, nullptr, &motionImage);
    if (result != VK_SUCCESS) {
        LOGE("[generateMotionVectors] vkCreateImage failed: %d", result);
        env->ReleaseFloatArrayElements(vertices, vertexData, JNI_ABORT);
        return JNI_FALSE;
    }
    
    VkMemoryRequirements memReqs;
    vkGetImageMemoryRequirements(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), motionImage, &memReqs);
    
    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), &memProps);
    
    uint32_t memoryTypeIndex = UINT32_MAX;
    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((memReqs.memoryTypeBits & (1 << i)) && 
            (memProps.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
            memoryTypeIndex = i;
            break;
        }
    }
    
    if (memoryTypeIndex == UINT32_MAX) {
        LOGE("[generateMotionVectors] Failed to find suitable memory type");
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), motionImage, nullptr);
        env->ReleaseFloatArrayElements(vertices, vertexData, JNI_ABORT);
        return JNI_FALSE;
    }
    
    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;
    
    result = vkAllocateMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &allocInfo, nullptr, &motionMemory);
    if (result != VK_SUCCESS) {
        LOGE("[generateMotionVectors] vkAllocateMemory failed: %d", result);
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), motionImage, nullptr);
        env->ReleaseFloatArrayElements(vertices, vertexData, JNI_ABORT);
        return JNI_FALSE;
    }
    
    result = vkBindImageMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), motionImage, motionMemory, 0);
    if (result != VK_SUCCESS) {
        LOGE("[generateMotionVectors] vkBindImageMemory failed: %d", result);
        vkFreeMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), motionMemory, nullptr);
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), motionImage, nullptr);
        env->ReleaseFloatArrayElements(vertices, vertexData, JNI_ABORT);
        return JNI_FALSE;
    }
    
    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = motionImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = static_cast<VkFormat>(VK_FORMAT_R16G16_FLOAT);
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;
    
    result = vkCreateImageView(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), &viewInfo, nullptr, &motionView);
    if (result != VK_SUCCESS) {
        LOGE("[generateMotionVectors] vkCreateImageView failed: %d", result);
        vkFreeMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), motionMemory, nullptr);
        vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), motionImage, nullptr);
        env->ReleaseFloatArrayElements(vertices, vertexData, JNI_ABORT);
        return JNI_FALSE;
    }
    
    if (outTexture != nullptr) {
        // Validate array bounds before writing
        jsize arrLen = env->GetArrayLength(outTexture);
        if (arrLen < 2) {
            LOGE("[generateMotionVectors] outTexture array too small: %d < 2", arrLen);
            vkDestroyImageView(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), motionView, nullptr);
            vkFreeMemory(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), motionMemory, nullptr);
            vkDestroyImage(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), motionImage, nullptr);
            env->ReleaseFloatArrayElements(vertices, vertexData, JNI_ABORT);
            return JNI_FALSE;
        }
        jlong textureHandles[2] = {
            reinterpret_cast<jlong>(motionImage),
            reinterpret_cast<jlong>(motionView)
        };
        env->SetLongArrayRegion(outTexture, 0, 2, textureHandles);
        FSR_JNI_CHECK_EXCEPTION(env, JNI_FALSE);
    }
    
    env->ReleaseFloatArrayElements(vertices, vertexData, JNI_ABORT);
    
    LOGI("[generateMotionVectors] Motion vector texture created: %dx%d, image=0x%llX, view=0x%llX",
         width, height, 
         reinterpret_cast<unsigned long long>(motionImage),
         reinterpret_cast<unsigned long long>(motionView));
    
    return JNI_TRUE;
}

