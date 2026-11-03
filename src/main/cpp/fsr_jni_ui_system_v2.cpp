// Extracted from fsr_jni_impl.cpp (Round 6 - extended cluster)
// UI System (extended)
// 8 JNI functions

#include "fsr_jni_impl.h"
#include "fsr_jni_base.h"
#include "fsr_jni_globals.h"
#include "fsr_jni_shared_globals.h"

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_beginUITiming(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    g_uiTimingActive = true;
    g_uiTimingStart = std::chrono::high_resolution_clock::now();
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_endUITiming(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    if (g_uiTimingActive) {
        auto end = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration<double, std::milli>(end - g_uiTimingStart).count();
        g_lastUITimeMs = duration;
        g_uiTimingActive = false;
        LOGD("[endUITiming] UI time: %.3f ms", duration);
    }
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_storeFrameToHistory(
    JNIEnv* env, jclass clazz, jlong frameImage, jint width, jint height) {
    FSR_JNI_ENV_CHECK_VOID(env);
    if (frameImage == 0) {
        LOGW("[storeFrameToHistory] Invalid frameImage=0");
        return;
    }
    if (width <= 0 || height <= 0) {
        LOGW("[storeFrameToHistory] Invalid dimensions: %dx%d", width, height);
        return;
    }
    
    VkImage srcImage = reinterpret_cast<VkImage>(frameImage);
    if (srcImage == VK_NULL_HANDLE) {
        LOGW("[storeFrameToHistory] Invalid VkImage from frameImage");
        return;
    }
    
    auto& resources = framegen::zerocopy::GetZeroCopyResources();
    VkDevice device = resources.device;
    VkPhysicalDevice physicalDevice = resources.physicalDevice;
    VkQueue queue = resources.queue;
    VkCommandPool pool = resources.commandPool;
    
    if (device == VK_NULL_HANDLE || physicalDevice == VK_NULL_HANDLE || queue == VK_NULL_HANDLE) {
        LOGE("[storeFrameToHistory] Vulkan resources not available");
        return;
    }
    
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    
    if (!g_historyBufferPool.initialized ||
        g_historyBufferPool.bufferWidth != width ||
        g_historyBufferPool.bufferHeight != height) {
        if (!g_historyBufferPool.initialize(device, physicalDevice, width, height)) {
            LOGE("[storeFrameToHistory] Failed to initialize history buffer pool");
            return;
        }
    }
    
    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = pool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;
    
    VkCommandBuffer cmdBuffer = VK_NULL_HANDLE;
    VkResult result = vkAllocateCommandBuffers(device, &allocInfo, &cmdBuffer);
    if (result != VK_SUCCESS) {
        LOGE("[storeFrameToHistory] vkAllocateCommandBuffers failed: %d", result);
        return;
    }
    
    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    
    result = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
    if (result != VK_SUCCESS) {
        LOGE("[storeFrameToHistory] vkBeginCommandBuffer failed: %d", result);
        vkFreeCommandBuffers(device, pool, 1, &cmdBuffer);
        return;
    }
    
    if (!g_historyBufferPool.copyFrame(device, cmdBuffer, srcImage, width, height)) {
        LOGE("[storeFrameToHistory] copyFrame failed");
        vkEndCommandBuffer(cmdBuffer);
        vkFreeCommandBuffers(device, pool, 1, &cmdBuffer);
        return;
    }
    
    result = vkEndCommandBuffer(cmdBuffer);
    if (result != VK_SUCCESS) {
        LOGE("[storeFrameToHistory] vkEndCommandBuffer failed: %d", result);
        vkFreeCommandBuffers(device, pool, 1, &cmdBuffer);
        return;
    }
    
    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;
    
    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    vkCreateFence(device, &fenceInfo, nullptr, &fence);
    result = vkQueueSubmit(queue, 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        vkDestroyFence(device, fence, nullptr);
        LOGE("[storeFrameToHistory] vkQueueSubmit failed: %d", result);
        vkFreeCommandBuffers(device, pool, 1, &cmdBuffer);
        return;
    }
    
    vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
    vkDestroyFence(device, fence, nullptr);
    
    vkFreeCommandBuffers(device, pool, 1, &cmdBuffer);
    
    VkDeviceSize frameSize = static_cast<VkDeviceSize>(width) * height * 4;
    std::vector<uint8_t>& currentBuffer = g_historyBufferPool.colorBuffers[g_historyBufferPool.currentIndex];
    VkBuffer transferBuffer = g_historyBufferPool.transferBuffers[g_historyBufferPool.currentIndex];
    
    if (transferBuffer != VK_NULL_HANDLE && !currentBuffer.empty()) {
        void* mappedMemory = nullptr;
        result = vkMapMemory(device, g_historyBufferPool.transferMemory[g_historyBufferPool.currentIndex], 
                           0, frameSize, 0, &mappedMemory);
        if (result == VK_SUCCESS && mappedMemory != nullptr) {
            memcpy(currentBuffer.data(), mappedMemory, frameSize);
            vkUnmapMemory(device, g_historyBufferPool.transferMemory[g_historyBufferPool.currentIndex]);
            LOGD("[storeFrameToHistory] Frame copied to history buffer[%u]",
                 g_historyBufferPool.currentIndex.load());
        } else {
            LOGE("[storeFrameToHistory] vkMapMemory failed: %d", result);
        }
    }
    
    g_historyBufferPool.currentIndex = (g_historyBufferPool.currentIndex + 1) % HistoryBufferPool::NUM_BUFFERS;
    if (g_historyBufferPool.historyCount < HistoryBufferPool::NUM_BUFFERS) {
        g_historyBufferPool.historyCount++;
    }
    g_historyFramesStored++;
    
    LOGD("[storeFrameToHistory] Stored frame[%u/%u], total: %llu",
          g_historyBufferPool.currentIndex.load(),
          g_historyBufferPool.historyCount.load(),
          (unsigned long long)g_historyFramesStored);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_StoreFrameToHistory(
    JNIEnv* env, jclass clazz, jlong frameImage, jint width, jint height) {
    Java_com_framegeneration_fsr3_FSR3Native_storeFrameToHistory(env, clazz, frameImage, width, height);
    return JNI_TRUE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCleanupUIComposite__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    g_uiCompositeInitialized = false;
    g_uiCompositeCalls = 0;
    LOGI("[cleanupUIComposite] UI composite system cleaned up");
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCleanupFSR2HistorySystem__(
    JNIEnv* env, jclass clazz) {
    FSR_JNI_ENV_CHECK_VOID(env);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());
    g_fsr2HistoryInitialized = false;
    LOGI("[cleanupFSR2HistorySystem] FSR2 history system cleaned up");
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInitializeFSR2HistorySystem__II(
    JNIEnv* env, jclass clazz, jint width, jint height) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (width <= 0 || height <= 0) {
        LOGE("initializeFSR2HistorySystem: invalid size %dx%d", width, height);
        return JNI_FALSE;
    }

    if (g_fsr2HistoryInitialized) {
        LOGW("initializeFSR2HistorySystem: history system already initialized");
        if (g_historyBufferPool.bufferWidth == width && g_historyBufferPool.bufferHeight == height) {
            return JNI_TRUE;
        }
        LOGI("initializeFSR2HistorySystem: size changed %dx%d -> %dx%d, reinitializing",
             g_historyBufferPool.bufferWidth, g_historyBufferPool.bufferHeight, width, height);
        g_historyBufferPool.cleanup(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice());
        g_historyBufferPool.initialized = false;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice() == VK_NULL_HANDLE) {
        LOGE("initializeFSR2HistorySystem: Vulkan device not initialized");
        return JNI_FALSE;
    }

    if (fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice() == VK_NULL_HANDLE) {
        LOGE("initializeFSR2HistorySystem: Vulkan physical device not initialized");
        return JNI_FALSE;
    }

    if (!g_historyBufferPool.initialize(fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getDevice(), fsr3::FSR3ContextManager::getInstance().getVulkanDeviceManager().getPhysicalDevice(), width, height)) {
        LOGE("initializeFSR2HistorySystem: HistoryBufferPoolinitialization failed");
        return JNI_FALSE;
    }

    g_fsr2HistoryInitialized = true;
    LOGI("FSR2 history system initialized: %dx%d, %zu bytes/buffer",
         width, height, static_cast<size_t>(width) * height * 4);
    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInitializeUIComposite__II(
    JNIEnv* env, jclass clazz, jint width, jint height) {
    FSR_JNI_ENV_CHECK(env, JNI_FALSE);
    std::lock_guard<std::mutex> lock(getFsrJniMutex());

    if (width <= 0 || height <= 0) {
        LOGE("initializeUIComposite: invalid size %dx%d", width, height);
        return JNI_FALSE;
    }

    if (!g_uiCompositeResources.initialize(width, height)) {
        LOGE("initializeUIComposite: UI composite resource initialization failed");
        return JNI_FALSE;
    }

    g_uiCompositeInitialized = true;
    LOGI("UI composite initialized: %dx%d, fbo=%d, tex=%d",
         width, height, g_uiCompositeResources.uiFBO, g_uiCompositeResources.uiTexture);
    return JNI_TRUE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_setUIOpacity(
    JNIEnv* env, jclass clazz, jfloat opacity) {
    FSR_JNI_ENV_CHECK_VOID(env);
    g_uiOpacity = std::clamp(opacity, 0.0f, 1.0f);
}

