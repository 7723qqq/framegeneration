#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif

#ifdef _WIN32
#ifndef NOMINMAX

#endif
#endif

#include "fsr3_common.h"

#include "zero_frame_sync.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <cstdio>
#include <cmath>
#include <deque>
#include <limits>
#include <string>

#ifdef _WIN32
#include <profileapi.h>
#endif

// Forward declarations for D3D KMT types (used in dynamic loading)
struct D3DKMT_OPENADAPTERFROMHDC;
struct D3DKMT_CLOSEADAPTER;
struct D3DKMT_GETSCANLINE;
struct D3DKMT_LOCK;
struct D3DKMT_UNLOCK;

namespace glvk {

// Forward declarations for Vulkan device access (implemented in CommandListManager.cpp)
extern VkQueue fsr3_get_vk_graphics_queue(void);
extern VkQueue fsr3_get_vk_compute_queue(void);
extern uint32_t fsr3_get_vk_graphics_queue_family_index(void);
extern bool fsr3_is_vulkan_initialized(void);

ZeroFrameSyncManager::ZeroFrameSyncManager() {
}

ZeroFrameSyncManager::~ZeroFrameSyncManager() {
    cleanup();
}

bool ZeroFrameSyncManager::initialize(VkDevice device, VkPhysicalDevice physicalDevice, const ZeroFrameSyncConfig& config) {
    logDebug("[ZeroFrameSync] Initializing...");
    
    device_ = device;
    physicalDevice_ = physicalDevice;
    config_ = config;
    
    VkPhysicalDeviceFeatures2 features2 = {};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    
    VkPhysicalDeviceTimelineSemaphoreFeatures timelineFeatures = {};
    timelineFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES;
    features2.pNext = &timelineFeatures;
    
    vkGetPhysicalDeviceFeatures2(physicalDevice, &features2);
    supportsTimeline_ = timelineFeatures.timelineSemaphore == VK_TRUE;
    
    uint32_t extCount = 0;
    vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extCount, nullptr);
    std::vector<VkExtensionProperties> exts(extCount);
    vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extCount, exts.data());
    supportsExternal_ = false;
    for (const auto& ext : exts) {
        if (strcmp(ext.extensionName, VK_KHR_EXTERNAL_SEMAPHORE_EXTENSION_NAME) == 0) {
            supportsExternal_ = true;
            break;
        }
    }
    
    if (!supportsTimeline_ && config_.syncMode == SyncMode::TIMELINE_SEMAPHORE) {
        logDebug("[ZeroFrameSync] Timeline semaphores not supported, falling back to binary semaphores");
        config_.syncMode = SyncMode::BINARY_SEMAPHORE;
    }
    
    if (!supportsExternal_ && config_.useExternalSemaphore) {
        logDebug("[ZeroFrameSync] External semaphores not supported");
        config_.useExternalSemaphore = false;
    }
    
    uint32_t frameCount = (std::min)(config_.frameCount, MAX_FRAME_COUNT);
    frameSyncData_.resize(frameCount);
    
    if (!createFrameSyncObjects()) {
        logError("[ZeroFrameSync] Failed to create frame sync objects");
        return false;
    }
    
    if (config_.useExternalSemaphore && !createGLInteropSemaphores()) {
        logDebug("[ZeroFrameSync] Warning: Failed to create GL interop semaphores");
    }
    
    initialized_ = true;
    currentFrame_ = 0;
    
    logDebug((std::string("[ZeroFrameSync] Initialized with ") +
             (config_.syncMode == SyncMode::TIMELINE_SEMAPHORE ? "timeline" : "binary") +
             " semaphores, " + std::to_string(frameCount) + " frames").c_str());
    
    return true;
}

void ZeroFrameSyncManager::cleanup() {
    if (!initialized_) return;
    
    logDebug("[ZeroFrameSync] Cleaning up...");

    // P1-2 FIX: Replace vkDeviceWaitIdle (expensive, blocks all queues) with async fence wait.
    // Wait up to 500ms for pending operations, then proceed regardless.
    VkFence cleanupFence;
    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    if (vkCreateFence(device_, &fenceInfo, nullptr, &cleanupFence) == VK_SUCCESS) {
        VkQueue graphicsQueue = fsr3_get_vk_graphics_queue();
        VkSubmitInfo submitInfo = {};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 0;
        VkResult submitResult = vkQueueSubmit(graphicsQueue, 1, &submitInfo, cleanupFence);
        if (submitResult != VK_SUCCESS) {
            logError("[ZeroFrameSync] Cleanup vkQueueSubmit failed");
        }

        // Use vkWaitForFences instead of busy-wait polling loop (CODE_REVIEW Fix #3.3)
        VkResult waitResult = vkWaitForFences(device_, 1, &cleanupFence, VK_TRUE, 500000000ULL);
        if (waitResult == VK_TIMEOUT) {
            logDebug("[ZeroFrameSync] Cleanup fence wait timeout after 500ms, proceeding anyway");
        } else if (waitResult != VK_SUCCESS) {
            char buf[256];
            snprintf(buf, sizeof(buf), "[ZeroFrameSync] Cleanup fence wait failed: %d", waitResult);
            logError(buf);
        }

        vkDestroyFence(device_, cleanupFence, nullptr);
    }

    // P0-S5 FIX: Wait for all pending frame operations before destroying images.
    waitForAllFrames(500000000ULL);  // 500ms timeout in nanoseconds
    destroyTripleBuffer();
    destroyFrameSyncObjects();
    
    if (glCompleteSemaphore_) {
        if (!deviceLost_.load()) vkDestroySemaphore(device_, glCompleteSemaphore_, nullptr);
        glCompleteSemaphore_ = VK_NULL_HANDLE;
    }
    if (vkStartSemaphore_) {
        if (!deviceLost_.load()) vkDestroySemaphore(device_, vkStartSemaphore_, nullptr);
        vkStartSemaphore_ = VK_NULL_HANDLE;
    }
    
#ifdef _WIN32
    if (glSemaphoreHandle_) {
        CloseHandle(glSemaphoreHandle_);
        glSemaphoreHandle_ = nullptr;
    }
    if (vkSemaphoreHandle_) {
        CloseHandle(vkSemaphoreHandle_);
        vkSemaphoreHandle_ = nullptr;
    }
#endif
    
    frameSyncData_.clear();
    initialized_ = false;
}

bool ZeroFrameSyncManager::createFrameSyncObjects() {
    for (uint32_t i = 0; i < frameSyncData_.size(); i++) {
        FrameSyncData& data = frameSyncData_[i];
        data.frameIndex = i;
        
        switch (config_.syncMode) {
            case SyncMode::TIMELINE_SEMAPHORE:
                if (!createTimelineSemaphore(data.renderComplete, 0)) return false;
                if (!createTimelineSemaphore(data.presentComplete, 0)) return false;
                break;
                
            case SyncMode::BINARY_SEMAPHORE:
            case SyncMode::ADAPTIVE: {
                VkSemaphoreCreateInfo semInfo = {};
                semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
                
                if (vkCreateSemaphore(device_, &semInfo, nullptr, &data.renderComplete) != VK_SUCCESS) return false;
                if (vkCreateSemaphore(device_, &semInfo, nullptr, &data.presentComplete) != VK_SUCCESS) return false;
                if (vkCreateSemaphore(device_, &semInfo, nullptr, &data.vkStart) != VK_SUCCESS) return false;
                break;
            }
            
            case SyncMode::FENCE: {
                VkFenceCreateInfo fenceInfo = {};
                fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
                fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
                
                if (vkCreateFence(device_, &fenceInfo, nullptr, &data.frameFence) != VK_SUCCESS) return false;
                break;
            }
        }
    }
    
    return true;
}

void ZeroFrameSyncManager::destroyFrameSyncObjects() {
    if (deviceLost_.load()) return;  // P0-S6: skip destroy if device lost
    for (auto& data : frameSyncData_) {
        if (data.renderComplete) {
            vkDestroySemaphore(device_, data.renderComplete, nullptr);
            data.renderComplete = VK_NULL_HANDLE;
        }
        if (data.presentComplete) {
            vkDestroySemaphore(device_, data.presentComplete, nullptr);
            data.presentComplete = VK_NULL_HANDLE;
        }
        if (data.vkStart) {
            vkDestroySemaphore(device_, data.vkStart, nullptr);
            data.vkStart = VK_NULL_HANDLE;
        }
        if (data.frameFence) {
            vkDestroyFence(device_, data.frameFence, nullptr);
            data.frameFence = VK_NULL_HANDLE;
        }
    }
}

bool ZeroFrameSyncManager::createTimelineSemaphore(VkSemaphore& semaphore, uint64_t initialValue) {
    VkSemaphoreTypeCreateInfo timelineInfo = {};
    timelineInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
    timelineInfo.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    timelineInfo.initialValue = initialValue;
    
    VkSemaphoreCreateInfo semInfo = {};
    semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    semInfo.pNext = &timelineInfo;
    
    return vkCreateSemaphore(device_, &semInfo, nullptr, &semaphore) == VK_SUCCESS;
}

void ZeroFrameSyncManager::destroyTimelineSemaphore(VkSemaphore semaphore) {
    if (semaphore) {
        vkDestroySemaphore(device_, semaphore, nullptr);
    }
}

bool ZeroFrameSyncManager::signalTimelineSemaphore(VkSemaphore semaphore, uint64_t value) {
    VkSemaphoreSignalInfo signalInfo = {};
    signalInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SIGNAL_INFO;
    signalInfo.semaphore = semaphore;
    signalInfo.value = value;
    
    return vkSignalSemaphore(device_, &signalInfo) == VK_SUCCESS;
}

bool ZeroFrameSyncManager::waitTimelineSemaphore(VkSemaphore semaphore, uint64_t value, uint64_t timeout) {
    VkSemaphoreWaitInfo waitInfo = {};
    waitInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
    waitInfo.semaphoreCount = 1;
    waitInfo.pSemaphores = &semaphore;
    waitInfo.pValues = &value;
    
    return vkWaitSemaphores(device_, &waitInfo, timeout) == VK_SUCCESS;
}

uint64_t ZeroFrameSyncManager::getTimelineSemaphoreValue(VkSemaphore semaphore) {
    uint64_t value = 0;
    VkResult result = vkGetSemaphoreCounterValue(device_, semaphore, &value);
    if (result != VK_SUCCESS) {
        char buf[256];
        snprintf(buf, sizeof(buf), "[ZeroFrameSync] vkGetSemaphoreCounterValue failed (VkResult: %d)", result);
        logError(buf);
        return 0;
    }
    return value;
}

bool ZeroFrameSyncManager::createGLInteropSemaphores() {
#ifdef _WIN32
    VkSemaphoreCreateInfo semInfo = {};
    semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    
    VkExportSemaphoreCreateInfo exportInfo = {};
    exportInfo.sType = VK_STRUCTURE_TYPE_EXPORT_SEMAPHORE_CREATE_INFO;
    exportInfo.handleTypes = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    
    semInfo.pNext = &exportInfo;
    
    if (vkCreateSemaphore(device_, &semInfo, nullptr, &glCompleteSemaphore_) != VK_SUCCESS) {
        return false;
    }
    
    if (vkCreateSemaphore(device_, &semInfo, nullptr, &vkStartSemaphore_) != VK_SUCCESS) {
        vkDestroySemaphore(device_, glCompleteSemaphore_, nullptr);
        glCompleteSemaphore_ = VK_NULL_HANDLE;
        return false;
    }
    
    VkSemaphoreGetWin32HandleInfoKHR handleInfo = {};
    handleInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_GET_WIN32_HANDLE_INFO_KHR;
    handleInfo.semaphore = glCompleteSemaphore_;
    handleInfo.handleType = VK_EXTERNAL_SEMAPHORE_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    
    auto vkGetSemaphoreWin32HandleKHR = (PFN_vkGetSemaphoreWin32HandleKHR)
        vkGetDeviceProcAddr(device_, "vkGetSemaphoreWin32HandleKHR");

    if (vkGetSemaphoreWin32HandleKHR) {
        // P1-12: if glCompleteSemaphore_ Win32 handle fails, destroy the semaphore before returning
        if (vkGetSemaphoreWin32HandleKHR(device_, &handleInfo, &glSemaphoreHandle_) != VK_SUCCESS) {
            vkDestroySemaphore(device_, glCompleteSemaphore_, nullptr);
            glCompleteSemaphore_ = VK_NULL_HANDLE;
            vkDestroySemaphore(device_, vkStartSemaphore_, nullptr);
            vkStartSemaphore_ = VK_NULL_HANDLE;
            glSemaphoreHandle_ = nullptr;
            vkSemaphoreHandle_ = nullptr;
            return false;
        }

        handleInfo.semaphore = vkStartSemaphore_;
        if (vkGetSemaphoreWin32HandleKHR(device_, &handleInfo, &vkSemaphoreHandle_) != VK_SUCCESS) {
            // P1-12: if vkStartSemaphore_ Win32 handle fails, clean up both
            vkDestroySemaphore(device_, glCompleteSemaphore_, nullptr);
            glCompleteSemaphore_ = VK_NULL_HANDLE;
            vkDestroySemaphore(device_, vkStartSemaphore_, nullptr);
            vkStartSemaphore_ = VK_NULL_HANDLE;
            glSemaphoreHandle_ = nullptr;
            vkSemaphoreHandle_ = nullptr;
            return false;
        }
    } else {
        // PFN not available - this is fine, just skip Win32 handle export
        glSemaphoreHandle_ = nullptr;
        vkSemaphoreHandle_ = nullptr;
    }

    return glSemaphoreHandle_ != nullptr && vkSemaphoreHandle_ != nullptr;
#else
    LOGW("createInteropSemaphores: WindowsGL-Vulkan");
    return false;
#endif
}

VkSemaphore ZeroFrameSyncManager::getGLCompleteSemaphore() const {
    return glCompleteSemaphore_;
}

VkSemaphore ZeroFrameSyncManager::getVKStartSemaphore() const {
    return vkStartSemaphore_;
}

uint32_t ZeroFrameSyncManager::beginFrame() {
    std::lock_guard<std::mutex> lock((syncMutex_));
    
    uint32_t frameIndex = currentFrame_;
    
    FrameSyncData& data = frameSyncData_[frameIndex];
    
    if (config_.syncMode == SyncMode::FENCE) {
        // P0-2 FIX: Add 100ms timeout to FENCE_BASED mode — skip frame if fence times out.
        VkResult result = VK_NOT_READY;
        for (int retry = 0; retry < 100; retry++) {
            result = vkGetFenceStatus(device_, data.frameFence);
            if (result == VK_SUCCESS) {
                break;
            }
            if (result != VK_NOT_READY) {
                break;
            }
#ifdef _WIN32
            Sleep(1);  // ~1ms per iteration, max 100ms total
#else
            usleep(1000);
#endif
        }
        if (result == VK_NOT_READY) {
            logError("[ZeroFrameSync::beginFrame] Fence wait timeout (>100ms) — skipping frame fence wait");
        } else if (result != VK_SUCCESS) {
            char buf[256];
            snprintf(buf, sizeof(buf), "[ZeroFrameSync::beginFrame] vkGetFenceStatus error: %d", result);
            logError(buf);
        }
        VkResult resetResult = vkResetFences(device_, 1, &data.frameFence);
        if (resetResult != VK_SUCCESS) {
            logError("[ZeroFrameSync::beginFrame] vkResetFences failed");
        }
    } else if (config_.syncMode == SyncMode::TIMELINE_SEMAPHORE) {
        uint64_t waitValue = data.timelineValue;
        waitTimelineSemaphore(data.renderComplete, waitValue, UINT64_MAX);
    }
    
    data.inUse = true;
    
    return frameIndex;
}

void ZeroFrameSyncManager::endFrame(VkQueue graphicsQueue, VkQueue computeQueue) {
    std::lock_guard<std::mutex> lock((syncMutex_));

    FrameSyncData& data = frameSyncData_[currentFrame_];

    data.inUse = false;

    updateFrameTiming();

    currentFrame_ = (currentFrame_ + 1) % frameSyncData_.size();
}

VkSemaphore ZeroFrameSyncManager::getRenderCompleteSemaphore(uint32_t frameIndex) const {
    if (frameIndex < frameSyncData_.size()) {
        return frameSyncData_[frameIndex].renderComplete;
    }
    return VK_NULL_HANDLE;
}

VkSemaphore ZeroFrameSyncManager::getPresentCompleteSemaphore(uint32_t frameIndex) const {
    if (frameIndex < frameSyncData_.size()) {
        return frameSyncData_[frameIndex].presentComplete;
    }
    return VK_NULL_HANDLE;
}

VkSemaphore ZeroFrameSyncManager::getVkStartSemaphore(uint32_t frameIndex) const {
    if (frameIndex < frameSyncData_.size()) {
        return frameSyncData_[frameIndex].vkStart;
    }
    return VK_NULL_HANDLE;
}

VkFence ZeroFrameSyncManager::getFrameFence(uint32_t frameIndex) const {
    if (frameIndex < frameSyncData_.size()) {
        return frameSyncData_[frameIndex].frameFence;
    }
    return VK_NULL_HANDLE;
}

void ZeroFrameSyncManager::waitForFrame(uint32_t frameIndex, uint64_t timeout) {
    if (frameIndex >= frameSyncData_.size()) return;
    if (deviceLost_.load()) return;  // P0-S6: skip if device already lost
    
    FrameSyncData& data = frameSyncData_[frameIndex];
    
    if (config_.syncMode == SyncMode::FENCE) {
        VkResult result = vkWaitForFences(device_, 1, &data.frameFence, VK_TRUE, timeout);
        if (result == VK_ERROR_DEVICE_LOST) {
            logError("[ZeroFrameSync::waitForFrame] VK_ERROR_DEVICE_LOST in vkWaitForFences");
            deviceLost_.store(true);
        } else if (result != VK_SUCCESS && result != VK_TIMEOUT) {
            logError("[ZeroFrameSync::waitForFrame] vkWaitForFences failed");
        }
    } else if (config_.syncMode == SyncMode::TIMELINE_SEMAPHORE) {
        waitTimelineSemaphore(data.renderComplete, data.timelineValue, timeout);
    }
}

void ZeroFrameSyncManager::waitForAllFrames(uint64_t timeout) {
    for (uint32_t i = 0; i < frameSyncData_.size(); i++) {
        waitForFrame(i, timeout);
    }
}

bool ZeroFrameSyncManager::createTripleBuffer(VkExtent2D extent, VkFormat format, VkImageUsageFlags usage) {
    std::lock_guard<std::mutex> lock((syncMutex_));

    // P1-5 FIX: Only rebuild what changed. Destroy image views (always recreate),
    // destroy images if size grew, reuse memory if possible.

    for (int i = 0; i < 3; i++) {
        if (tripleBuffer_.imageViews[i]) {
            vkDestroyImageView(device_, tripleBuffer_.imageViews[i], nullptr);
            tripleBuffer_.imageViews[i] = VK_NULL_HANDLE;
        }
    }

    // Determine memory requirements for the new extent
    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.format = format;
    imageInfo.extent.width = extent.width;
    imageInfo.extent.height = extent.height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = usage;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkImage tempImage;
    if (vkCreateImage(device_, &imageInfo, nullptr, &tempImage) != VK_SUCCESS) {
        waitForAllFrames(500000000ULL);
        destroyTripleBuffer();
        return false;
    }

    VkMemoryRequirements memReqs;
    vkGetImageMemoryRequirements(device_, tempImage, &memReqs);
    vkDestroyImage(device_, tempImage, nullptr);

    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProps);

    uint32_t memTypeIndex = UINT32_MAX;
    for (uint32_t j = 0; j < memProps.memoryTypeCount; j++) {
        if ((memReqs.memoryTypeBits & (1 << j)) &&
            (memProps.memoryTypes[j].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
            memTypeIndex = j;
            break;
        }
    }

    if (memTypeIndex == UINT32_MAX) {
        waitForAllFrames(500000000ULL);
        destroyTripleBuffer();
        return false;
    }

    bool canReuseMemory = tripleBuffer_.initialized
        && tripleBuffer_.cachedExtent.width >= extent.width
        && tripleBuffer_.cachedExtent.height >= extent.height
        && tripleBuffer_.cachedMemTypeIndex == memTypeIndex
        && tripleBuffer_.cachedAllocSize >= memReqs.size;

    if (canReuseMemory) {
        // Reuse existing memory: destroy only images, then recreate images and bind to existing memory
        for (int i = 0; i < 3; i++) {
            if (tripleBuffer_.images[i]) {
                vkDestroyImage(device_, tripleBuffer_.images[i], nullptr);
                tripleBuffer_.images[i] = VK_NULL_HANDLE;
            }
        }
    } else {
        waitForAllFrames(500000000ULL);
        destroyTripleBuffer();
    }

    for (int i = 0; i < 3; i++) {
        if (vkCreateImage(device_, &imageInfo, nullptr, &tripleBuffer_.images[i]) != VK_SUCCESS) {
            waitForAllFrames(500000000ULL);
            destroyTripleBuffer();
            return false;
        }

        if (!canReuseMemory) {
            VkMemoryAllocateInfo allocInfo = {};
            allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
            allocInfo.allocationSize = memReqs.size;
            allocInfo.memoryTypeIndex = memTypeIndex;

            if (vkAllocateMemory(device_, &allocInfo, nullptr, &tripleBuffer_.memories[i]) != VK_SUCCESS) {
                waitForAllFrames(500000000ULL);
                destroyTripleBuffer();
                return false;
            }
        }

        if (vkBindImageMemory(device_, tripleBuffer_.images[i], tripleBuffer_.memories[i], 0) != VK_SUCCESS) {
            logError("[ZeroFrameSync] vkBindImageMemory failed");
            waitForAllFrames(500000000ULL);
            destroyTripleBuffer();
            return false;
        }

        VkImageViewCreateInfo viewInfo = {};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = tripleBuffer_.images[i];
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = format;
        viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        viewInfo.subresourceRange.baseMipLevel = 0;
        viewInfo.subresourceRange.levelCount = 1;
        viewInfo.subresourceRange.baseArrayLayer = 0;
        viewInfo.subresourceRange.layerCount = 1;

        if (vkCreateImageView(device_, &viewInfo, nullptr, &tripleBuffer_.imageViews[i]) != VK_SUCCESS) {
            waitForAllFrames(500000000ULL);
            destroyTripleBuffer();
            return false;
        }
    }

    // Cache allocation metadata for future resize reuse
    tripleBuffer_.cachedExtent = extent;
    tripleBuffer_.cachedMemTypeIndex = memTypeIndex;
    tripleBuffer_.cachedAllocSize = memReqs.size;

    tripleBuffer_.currentReadIndex = 0;
    tripleBuffer_.currentWriteIndex = 1;
    tripleBuffer_.readyCount = 0;
    tripleBuffer_.initialized = true;

    return true;
}

void ZeroFrameSyncManager::destroyTripleBuffer() {
    if (deviceLost_.load()) return;  // P0-S6: skip destroy if device lost
    for (int i = 0; i < 3; i++) {
        if (tripleBuffer_.imageViews[i]) {
            if (!deviceLost_.load()) vkDestroyImageView(device_, tripleBuffer_.imageViews[i], nullptr);
            tripleBuffer_.imageViews[i] = VK_NULL_HANDLE;
        }
        if (tripleBuffer_.images[i]) {
            if (!deviceLost_.load()) vkDestroyImage(device_, tripleBuffer_.images[i], nullptr);
            tripleBuffer_.images[i] = VK_NULL_HANDLE;
        }
        if (tripleBuffer_.memories[i]) {
            if (!deviceLost_.load()) vkFreeMemory(device_, tripleBuffer_.memories[i], nullptr);
            tripleBuffer_.memories[i] = VK_NULL_HANDLE;
        }
    }
    tripleBuffer_.initialized = false;
    // P1-5: Clear cached metadata so next create can re-detect reuse feasibility
    tripleBuffer_.cachedExtent = {0, 0};
    tripleBuffer_.cachedMemTypeIndex = UINT32_MAX;
    tripleBuffer_.cachedAllocSize = 0;
}

VkImage ZeroFrameSyncManager::getCurrentReadImage() const {
    std::lock_guard<std::mutex> lock((syncMutex_));
    if (!tripleBuffer_.initialized) return VK_NULL_HANDLE;
    return tripleBuffer_.images[tripleBuffer_.currentReadIndex];
}

VkImage ZeroFrameSyncManager::getCurrentWriteImage() const {
    std::lock_guard<std::mutex> lock((syncMutex_));
    if (!tripleBuffer_.initialized) return VK_NULL_HANDLE;
    return tripleBuffer_.images[tripleBuffer_.currentWriteIndex];
}

VkImageView ZeroFrameSyncManager::getCurrentReadImageView() const {
    std::lock_guard<std::mutex> lock((syncMutex_));
    if (!tripleBuffer_.initialized) return VK_NULL_HANDLE;
    return tripleBuffer_.imageViews[tripleBuffer_.currentReadIndex];
}

VkImageView ZeroFrameSyncManager::getCurrentWriteImageView() const {
    std::lock_guard<std::mutex> lock((syncMutex_));
    if (!tripleBuffer_.initialized) return VK_NULL_HANDLE;
    return tripleBuffer_.imageViews[tripleBuffer_.currentWriteIndex];
}

void ZeroFrameSyncManager::advanceReadBuffer() {
    std::lock_guard<std::mutex> lock((syncMutex_));
    
    if (!tripleBuffer_.initialized) return;
    
    if (tripleBuffer_.readyCount > 0) {
        tripleBuffer_.currentReadIndex = (tripleBuffer_.currentReadIndex + 1) % 3;
        tripleBuffer_.readyCount--;
    }
}

void ZeroFrameSyncManager::advanceWriteBuffer() {
    std::lock_guard<std::mutex> lock((syncMutex_));
    
    if (!tripleBuffer_.initialized) return;
    
    tripleBuffer_.currentWriteIndex = (tripleBuffer_.currentWriteIndex + 1) % 3;
    tripleBuffer_.readyCount = std::min(tripleBuffer_.readyCount + 1, 2u);
}

void ZeroFrameSyncManager::submitGraphics(VkCommandBuffer cmd, VkSemaphore waitSemaphore, VkPipelineStageFlags waitStage) {
    std::lock_guard<std::mutex> lock((syncMutex_));
    FrameSyncData& data = frameSyncData_[currentFrame_];

    // Increment timeline value BEFORE signaling so signal value = wait value in beginFrame
    data.timelineValue++;

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmd;

    VkSemaphore waitSemaphores[2] = { waitSemaphore, data.presentComplete };
    VkPipelineStageFlags waitStages[2] = { waitStage, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT };

    if (waitSemaphore) {
        submitInfo.waitSemaphoreCount = 2;
        submitInfo.pWaitSemaphores = waitSemaphores;
        submitInfo.pWaitDstStageMask = waitStages;
    } else {
        submitInfo.waitSemaphoreCount = 1;
        submitInfo.pWaitSemaphores = &data.presentComplete;
        submitInfo.pWaitDstStageMask = &waitStage;
    }

    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = &data.renderComplete;

    // P1-15: skip fence in TIMELINE_SEMAPHORE mode (semaphore already provides sync)
    VkFence fenceToUse = (config_.syncMode == SyncMode::TIMELINE_SEMAPHORE)
        ? VK_NULL_HANDLE
        : data.frameFence;

    VkQueue graphicsQueue = fsr3_get_vk_graphics_queue();
    VkResult result = vkQueueSubmit(graphicsQueue, 1, &submitInfo, fenceToUse);
    if (result == VK_ERROR_DEVICE_LOST) {
        logError("[ZeroFrameSync] VK_ERROR_DEVICE_LOST - GPU TDR detected, marking device lost");
        deviceLost_.store(true);
    } else if (result != VK_SUCCESS) {
        char buf[256];
        snprintf(buf, sizeof(buf), "[ZeroFrameSync] vkQueueSubmit (graphics) failed (VkResult: %d)", result);
        logError(buf);
    }
}

void ZeroFrameSyncManager::submitCompute(VkCommandBuffer cmd, VkSemaphore waitSemaphore) {
    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmd;
    
    if (waitSemaphore) {
        VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
        submitInfo.waitSemaphoreCount = 1;
        submitInfo.pWaitSemaphores = &waitSemaphore;
        submitInfo.pWaitDstStageMask = &waitStage;
    }
    
    VkFence fence;
    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkResult fenceResult = vkCreateFence(device_, &fenceInfo, nullptr, &fence);
    if (fenceResult != VK_SUCCESS) {
        char buf[256];
        snprintf(buf, sizeof(buf), "[ZeroFrameSync] vkCreateFence (compute) failed (VkResult: %d)", fenceResult);
        logError(buf);
        return;
    }
    
    VkQueue computeQueue = fsr3_get_vk_compute_queue();
    VkResult result = vkQueueSubmit(computeQueue, 1, &submitInfo, fence);
    if (result == VK_ERROR_DEVICE_LOST) {
        logError("[ZeroFrameSync] VK_ERROR_DEVICE_LOST in submitCompute - GPU TDR detected");
        deviceLost_.store(true);
        vkDestroyFence(device_, fence, nullptr);
        return;
    } else if (result != VK_SUCCESS) {
        char buf[256];
        snprintf(buf, sizeof(buf), "[ZeroFrameSync] vkQueueSubmit (compute) failed (VkResult: %d)", result);
        logError(buf);
        vkDestroyFence(device_, fence, nullptr);
        return;
    }
    
    // P0-1 FIX: Replace blocking vkWaitForFences(UINT64_MAX) with non-blocking polling.
    // Maximum ~1ms total wait (1000 retries × 1us each) before timeout skip.
    VkResult waitResult = VK_NOT_READY;
    for (int retry = 0; retry < 1000; retry++) {
        waitResult = vkGetFenceStatus(device_, fence);
        if (waitResult == VK_SUCCESS) {
            break;
        }
        if (waitResult != VK_NOT_READY) {
            char buf[256];
            snprintf(buf, sizeof(buf), "[ZeroFrameSync::submitCompute] vkGetFenceStatus error: %d", waitResult);
            logError(buf);
            break;
        }
        // Spin for ~1us before retrying
#ifdef _WIN32
        YieldProcessor();
#else
        __builtin_ia32_pause();
#endif
    }
    if (waitResult != VK_SUCCESS) {
        char buf[256];
        snprintf(buf, sizeof(buf), "[ZeroFrameSync::submitCompute] Compute fence wait timeout after %d retries — skipping", 1000);
        logError(buf);
    }
    vkDestroyFence(device_, fence, nullptr);
}

void ZeroFrameSyncManager::present(VkQueue presentQueue, VkSwapchainKHR swapchain, uint32_t imageIndex) {
    std::lock_guard<std::mutex> lock((syncMutex_));
    FrameSyncData& data = frameSyncData_[currentFrame_];
    
    VkPresentInfoKHR presentInfo = {};
    presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    presentInfo.waitSemaphoreCount = 1;
    presentInfo.pWaitSemaphores = &data.renderComplete;
    presentInfo.swapchainCount = 1;
    presentInfo.pSwapchains = &swapchain;
    presentInfo.pImageIndices = &imageIndex;
    
    VkResult result = vkQueuePresentKHR(presentQueue, &presentInfo);
    if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
        char buf[256];
        snprintf(buf, sizeof(buf), "[ZeroFrameSync] vkQueuePresentKHR failed (VkResult: %d)", result);
        logError(buf);
    }
}

void ZeroFrameSyncManager::updateFrameTiming() {
#ifdef _WIN32
    int64_t currentTime = 0;
    QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER*>(&currentTime));
    
    if (lastFrameTime_ > 0) {
        int64_t frequency = 0;
        QueryPerformanceFrequency(reinterpret_cast<LARGE_INTEGER*>(&frequency));
        
        frameTimeMs_ = static_cast<double>(currentTime - lastFrameTime_) * 1000.0 / static_cast<double>(frequency);
        
        totalFrames_++;
        averageFrameTimeMs_ = (averageFrameTimeMs_ * (totalFrames_ - 1) + frameTimeMs_) / totalFrames_;
    }
    
    lastFrameTime_ = currentTime;
#endif
}

void ZeroFrameSyncManager::logDebug(const char* message) {
    std::function<void(const char*)> callbackCopy;
    {
        std::lock_guard<std::mutex> lock((syncMutex_));
        callbackCopy = debugCallback_;
    }
    if (callbackCopy) {
        callbackCopy(message);
    }
}

void ZeroFrameSyncManager::setMotionVectorVisualizationEnabled(bool enabled) {
    std::lock_guard<std::mutex> lock((visControlMutex_));
    
    motionVisEnabled_.store(enabled);
}

bool ZeroFrameSyncManager::isMotionVectorVisualizationEnabled() const {
    std::lock_guard<std::mutex> lock((visControlMutex_));
    return motionVisEnabled_.load();
}

void ZeroFrameSyncManager::setReactiveMaskVisualizationEnabled(bool enabled) {
    std::lock_guard<std::mutex> lock((visControlMutex_));
    
    reactiveMaskVisEnabled_.store(enabled);
}

bool ZeroFrameSyncManager::isReactiveMaskVisualizationEnabled() const {
    std::lock_guard<std::mutex> lock((visControlMutex_));
    return reactiveMaskVisEnabled_.load();
}

void ZeroFrameSyncManager::setDepthVisualizationEnabled(bool enabled) {
    std::lock_guard<std::mutex> lock((visControlMutex_));
    
    depthVisEnabled_.store(enabled);
}

bool ZeroFrameSyncManager::isDepthVisualizationEnabled() const {
    std::lock_guard<std::mutex> lock((visControlMutex_));
    return depthVisEnabled_.load();
}

void ZeroFrameSyncManager::setPerformanceOverlayEnabled(bool enabled) {
    std::lock_guard<std::mutex> lock((visControlMutex_));
    
    perfOverlayEnabled_.store(enabled);
}

bool ZeroFrameSyncManager::isPerformanceOverlayEnabled() const {
    std::lock_guard<std::mutex> lock((visControlMutex_));
    return perfOverlayEnabled_.load();
}

void ZeroFrameSyncManager::logError(const char* message) {
    if (debugCallback_) {
        debugCallback_(message);
    }
}

float ZeroFrameSyncManager::getMotionMagnitudeScore() const {
    std::lock_guard<std::mutex> lock((visControlMutex_));
    return cachedMotionMagnitudeScore_;
}

void ZeroFrameSyncManager::updateComplexityCache(float motion, float depth, float ui) {
    std::lock_guard<std::mutex> lock((visControlMutex_));
    
    cachedMotionMagnitudeScore_ = motion;
    cachedDepthVariationScore_ = depth;
    cachedUIComplexityScore_ = ui;
}

FramePacingController::FramePacingController() {
    std::lock_guard<std::mutex> lock((pacingMutex_));
    frameTimes_.reserve(FRAME_TIME_HISTORY);
}

void FramePacingController::initialize(uint32_t targetFPS, bool enableVSync) {
    std::lock_guard<std::mutex> lock((pacingMutex_));
    
    motionVisEnabled_ = false;
    reactiveMaskVisEnabled_ = false;
    depthVisEnabled_ = false;
    perfOverlayEnabled_ = false;

    targetFPS_.store(targetFPS);
    vSyncEnabled_.store(enableVSync);
    frameIntervalMs_.store(1000.0 / static_cast<double>(targetFPS));
    frameTimes_.clear();
}

bool FramePacingController::shouldPresent() {
    if (vSyncEnabled_.load()) {
        return true;
    }
    
#ifdef _WIN32
    std::lock_guard<std::mutex> lock((pacingMutex_));
    
    int64_t currentTime = 0;
    QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER*>(&currentTime));
    
    if (currentTime >= static_cast<int64_t>(nextPresentTime_)) {
        nextPresentTime_ = currentTime + static_cast<int64_t>(frameIntervalMs_.load() * 10000.0);
        return true;
    }
#endif
    
    return false;
}

void FramePacingController::onPresent() {
#ifdef _WIN32
    std::lock_guard<std::mutex> lock((pacingMutex_));
    
    int64_t currentTime = 0;
    QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER*>(&currentTime));
    
    if (lastPresentTime_ > 0) {
        int64_t frequency = 0;
        QueryPerformanceFrequency(reinterpret_cast<LARGE_INTEGER*>(&frequency));
        
        double frameTime = static_cast<double>(currentTime - lastPresentTime_) * 1000.0 / static_cast<double>(frequency);
        frameTimes_.push_back(frameTime);
        
        if (frameTimes_.size() > FRAME_TIME_HISTORY) {
            frameTimes_.erase(frameTimes_.begin());
        }
    }
    
    lastPresentTime_ = currentTime;
#endif
}

void FramePacingController::setTargetFPS(uint32_t fps) {
    targetFPS_.store(fps);
    frameIntervalMs_.store(1000.0 / static_cast<double>(fps));
}

void FramePacingController::setVSyncEnabled(bool enabled) {
    vSyncEnabled_.store(enabled);
}

double FramePacingController::getTimeToNextFrameMs() const {
#ifdef _WIN32
    int64_t currentTime = 0;
    QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER*>(&currentTime));

    uint64_t nextTime = nextPresentTime_;
    if (currentTime < static_cast<int64_t>(nextTime)) {
        int64_t frequency = 0;
        QueryPerformanceFrequency(reinterpret_cast<LARGE_INTEGER*>(&frequency));
        return static_cast<double>(nextTime - currentTime) * 1000.0 / static_cast<double>(frequency);
    }
#endif
    return 0.0;
}

double FramePacingController::getAverageFPS() const {
    std::lock_guard<std::mutex> lock((pacingMutex_));
    if (frameTimes_.empty()) return 0.0;

    double avgFrameTime = 0.0;
    for (double ft : frameTimes_) {
        avgFrameTime += ft;
    }
    avgFrameTime /= static_cast<double>(frameTimes_.size());

    return 1000.0 / avgFrameTime;
}

double FramePacingController::getCurrentFPS() const {
    std::lock_guard<std::mutex> lock((pacingMutex_));
    if (frameTimes_.empty()) return 0.0;
    return 1000.0 / frameTimes_.back();
}

// Note: setReactiveMaskVisualizationEnabled, isReactiveMaskVisualizationEnabled,
// setDepthVisualizationEnabled, isDepthVisualizationEnabled,
// setPerformanceOverlayEnabled, isPerformanceOverlayEnabled are inline in header
// resetStatistics also defined in header

LatencyOptimizer::LatencyOptimizer() {
}

void LatencyOptimizer::initialize(VkDevice device) {
    std::lock_guard<std::mutex> lock((latencyMutex_));
    device_ = device;
}

void LatencyOptimizer::beginInputSampling() {
    std::lock_guard<std::mutex> lock((latencyMutex_));
    
#ifdef _WIN32
    QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER*>(&inputStartTime_));
#else
    inputStartTime_ = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
#endif
}

void LatencyOptimizer::endInputSampling() {
    std::lock_guard<std::mutex> lock((latencyMutex_));
    
#ifdef _WIN32
    int64_t endTime = 0;
    QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER*>(&endTime));
    
    int64_t frequency = 0;
    QueryPerformanceFrequency(reinterpret_cast<LARGE_INTEGER*>(&frequency));
    
    inputLatencyMs_.store(static_cast<double>(endTime - inputStartTime_) * 1000.0 / static_cast<double>(frequency));
#endif
}

void LatencyOptimizer::beginRender() {
    std::lock_guard<std::mutex> lock((latencyMutex_));
    
#ifdef _WIN32
    QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER*>(&renderStartTime_));
#endif
}

void LatencyOptimizer::endRender() {
    std::lock_guard<std::mutex> lock((latencyMutex_));
    
#ifdef _WIN32
    int64_t endTime = 0;
    QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER*>(&endTime));
    
    int64_t frequency = 0;
    QueryPerformanceFrequency(reinterpret_cast<LARGE_INTEGER*>(&frequency));
    
    renderLatencyMs_.store(static_cast<double>(endTime - renderStartTime_) * 1000.0 / static_cast<double>(frequency));
#endif
}

void LatencyOptimizer::beginPresent() {
    std::lock_guard<std::mutex> lock((latencyMutex_));
    
#ifdef _WIN32
    QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER*>(&presentStartTime_));
#endif
}

void LatencyOptimizer::endPresent() {
    std::lock_guard<std::mutex> lock((latencyMutex_));
    
#ifdef _WIN32
    int64_t endTime = 0;
    QueryPerformanceCounter(reinterpret_cast<LARGE_INTEGER*>(&endTime));
    
    int64_t frequency = 0;
    QueryPerformanceFrequency(reinterpret_cast<LARGE_INTEGER*>(&frequency));
    
    presentLatencyMs_.store(static_cast<double>(endTime - presentStartTime_) * 1000.0 / static_cast<double>(frequency));
#endif
    
    totalLatencyMs_.store(inputLatencyMs_.load() + renderLatencyMs_.load() + presentLatencyMs_.load());
}

void LatencyOptimizer::optimize() {
    std::lock_guard<std::mutex> lock((latencyMutex_));
    
    if (totalLatencyMs_.load() > maxLatencyMs_.load()) {
        if (renderLatencyMs_.load() > maxLatencyMs_.load() * 0.6) {
            predictionFrames_.store(0);
        } else {
            predictionFrames_.store(1);
        }
    }
}

void LatencyOptimizer::resetStatistics() {
    std::lock_guard<std::mutex> lock((latencyMutex_));
    inputLatencyMs_.store(0.0);
    renderLatencyMs_.store(0.0);
    presentLatencyMs_.store(0.0);
    totalLatencyMs_.store(0.0);
}

PresentTimingHelper::PresentTimingHelper() {
    refreshTiming_.isValid = false;
}

PresentTimingHelper::~PresentTimingHelper() {
    cleanup();
}

bool PresentTimingHelper::initialize(VkDevice device, VkPhysicalDevice physicalDevice, VkSwapchainKHR swapchain) {
    std::lock_guard<std::mutex> lock((timingMutex_));
    
    logDebug("[PresentTimingHelper] Initializing...");
    
    device_ = device;
    physicalDevice_ = physicalDevice;
    swapchain_ = swapchain;
    
    extensionAvailable_ = checkExtensionSupport(physicalDevice);
    
    if (!extensionAvailable_) {
        logDebug("[PresentTimingHelper] VK_GOOGLE_display_timing extension not available");
        enabled_ = false;
        return false;
    }
    
    if (!loadExtensionFunctions()) {
        logError("[PresentTimingHelper] Failed to load extension functions");
        extensionAvailable_ = false;
        enabled_ = false;
        return false;
    }
    
    if (!queryRefreshCycleDuration()) {
        logError("[PresentTimingHelper] Failed to query refresh cycle duration");
        extensionAvailable_ = false;
        enabled_ = false;
        return false;
    }
    
    presentationHistory_.clear();
    currentPresentID_ = 0;
    lastPresentTimeNs_ = 0;
    lastQueryTimeNs_ = 0;
    
    enabled_ = true;
    
    logDebug((std::string("[PresentTimingHelper] Initialized successfully, refresh rate: ") +
             std::to_string(refreshTiming_.refreshRateHz) + " Hz").c_str());
    
    return true;
}

void PresentTimingHelper::cleanup() {
    std::lock_guard<std::mutex> lock((timingMutex_));
    
    if (!enabled_) return;
    
    logDebug("[PresentTimingHelper] Cleaning up...");
    
    presentationHistory_.clear();
    refreshTiming_.isValid = false;
    enabled_ = false;
    extensionAvailable_ = false;
    
    vkGetRefreshCycleDurationGOOGLE_ = nullptr;
    vkGetPastPresentationTimingGOOGLE_ = nullptr;
    
    device_ = VK_NULL_HANDLE;
    physicalDevice_ = VK_NULL_HANDLE;
    swapchain_ = VK_NULL_HANDLE;
}

bool PresentTimingHelper::checkExtensionSupport(VkPhysicalDevice physicalDevice) const {
    uint32_t extensionCount = 0;
    vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, nullptr);
    
    std::vector<VkExtensionProperties> extensions(extensionCount);
    vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &extensionCount, extensions.data());
    
    for (const auto& ext : extensions) {
        if (strcmp(ext.extensionName, VK_GOOGLE_DISPLAY_TIMING_EXTENSION_NAME) == 0) {
            return true;
        }
    }
    
    return false;
}

bool PresentTimingHelper::loadExtensionFunctions() {
    vkGetRefreshCycleDurationGOOGLE_ = reinterpret_cast<PFN_vkGetRefreshCycleDurationGOOGLE>(
        vkGetDeviceProcAddr(device_, "vkGetRefreshCycleDurationGOOGLE"));
    
    vkGetPastPresentationTimingGOOGLE_ = reinterpret_cast<PFN_vkGetPastPresentationTimingGOOGLE>(
        vkGetDeviceProcAddr(device_, "vkGetPastPresentationTimingGOOGLE"));
    
    if (!vkGetRefreshCycleDurationGOOGLE_ || !vkGetPastPresentationTimingGOOGLE_) {
        logError("[PresentTimingHelper] Failed to get function pointers for VK_GOOGLE_display_timing");
        return false;
    }
    
    return true;
}

bool PresentTimingHelper::queryRefreshCycleDuration() {
    if (!vkGetRefreshCycleDurationGOOGLE_ || swapchain_ == VK_NULL_HANDLE) {
        return false;
    }
    
    VkRefreshCycleDurationGOOGLE refreshCycleDuration = {};
    VkResult result = vkGetRefreshCycleDurationGOOGLE_(device_, swapchain_, &refreshCycleDuration);
    
    if (result != VK_SUCCESS) {
        logError((std::string("[PresentTimingHelper] vkGetRefreshCycleDurationGOOGLE failed: ") +
                 std::to_string(static_cast<int>(result))).c_str());
        refreshTiming_.isValid = false;
        return false;
    }
    
    refreshTiming_.refreshDuration = static_cast<double>(refreshCycleDuration.refreshDuration);
    refreshTiming_.refreshDurationMultiplier = 1;
    refreshTiming_.refreshCycleDuration = static_cast<double>(refreshCycleDuration.refreshDuration);
    
    if (refreshTiming_.refreshCycleDuration > 0) {
        refreshTiming_.refreshRateHz = 1000000000.0 / static_cast<double>(refreshTiming_.refreshCycleDuration);
        refreshTiming_.isValid = true;
    } else {
        refreshTiming_.refreshRateHz = 0.0;
        refreshTiming_.isValid = false;
    }
    
    logDebug((std::string("[PresentTimingHelper] Refresh cycle: ") +
             std::to_string(refreshTiming_.refreshCycleDuration) + " ns, " +
             std::to_string(refreshTiming_.refreshRateHz) + " Hz").c_str());
    
    return refreshTiming_.isValid;
}

bool PresentTimingHelper::queryPastPresentationTiming() {
    if (!vkGetPastPresentationTimingGOOGLE_ || swapchain_ == VK_NULL_HANDLE) {
        return false;
    }
    
    uint32_t presentationTimingCount = 0;
    VkResult result = vkGetPastPresentationTimingGOOGLE_(device_, swapchain_, &presentationTimingCount, nullptr);
    
    if (result != VK_SUCCESS) {
        logError((std::string("[PresentTimingHelper] vkGetPastPresentationTimingGOOGLE (count) failed: ") +
                 std::to_string(static_cast<int>(result))).c_str());
        return false;
    }
    
    if (presentationTimingCount == 0) {
        return true;
    }
    
    std::vector<VkPastPresentationTimingGOOGLE> timings(presentationTimingCount);
    result = vkGetPastPresentationTimingGOOGLE_(device_, swapchain_, &presentationTimingCount, timings.data());
    
    if (result != VK_SUCCESS) {
        logError((std::string("[PresentTimingHelper] vkGetPastPresentationTimingGOOGLE (data) failed: ") +
                 std::to_string(static_cast<int>(result))).c_str());
        return false;
    }
    
    for (const auto& timing : timings) {
        PresentationTiming pt = {};
        pt.presentID = timing.presentID;
        pt.desiredPresentTime = timing.desiredPresentTime;
        pt.actualPresentTime = timing.actualPresentTime;
        pt.earliestPresentTime = timing.earliestPresentTime;
        pt.presentMargin = timing.presentMargin;
        pt.presentMode = VK_PRESENT_MODE_FIFO_KHR;
        
        auto it = std::find_if(presentationHistory_.begin(), presentationHistory_.end(),
            [&pt](const PresentationTiming& t) { return t.presentID == pt.presentID; });
        
        if (it == presentationHistory_.end()) {
            presentationHistory_.push_back(pt);

            if (presentationHistory_.size() > MAX_PRESENTATION_HISTORY) {
                presentationHistory_.erase(presentationHistory_.begin());
            }
        }
        
        if (pt.actualPresentTime > lastPresentTimeNs_) {
            lastPresentTimeNs_ = pt.actualPresentTime;
        }
    }
    
    updateStatistics();
    
    return true;
}

PresentTimingHelper::PredictedPresentationTime PresentTimingHelper::predictNextPresentationTime(uint32_t framesAhead) {
    PredictedPresentationTime prediction = {};
    
    if (!refreshTiming_.isValid) {
        prediction.confidence = 0.0;
        return prediction;
    }
    
    uint64_t currentTimeNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    
    if (lastPresentTimeNs_ > 0 && currentTimeNs > lastPresentTimeNs_) {
        uint64_t timeSinceLastPresent = currentTimeNs - lastPresentTimeNs_;
        uint32_t refreshCyclesSinceLastPresent = static_cast<uint32_t>(
            timeSinceLastPresent / refreshTiming_.refreshCycleDuration);
        
        prediction.refreshCyclesUntilPresent = refreshCyclesSinceLastPresent + framesAhead;
    } else {
        prediction.refreshCyclesUntilPresent = framesAhead;
    }
    
    prediction.targetPresentTime = lastPresentTimeNs_ + 
        static_cast<uint64_t>(prediction.refreshCyclesUntilPresent * refreshTiming_.refreshCycleDuration);
    
    prediction.earliestPresentTime = prediction.targetPresentTime - 
        static_cast<uint64_t>(refreshTiming_.refreshCycleDuration * 0.1);
    
    prediction.latestPresentTime = prediction.targetPresentTime + 
        static_cast<uint64_t>(refreshTiming_.refreshCycleDuration * 0.1);
    
    if (presentationHistory_.size() >= 3) {
        double avgJitter = calculateFramePacingJitterMs();
        double jitterNs = avgJitter * 1000000.0;
        double refreshNs = static_cast<double>(refreshTiming_.refreshCycleDuration);
        prediction.confidence = 1.0 - (jitterNs / refreshNs);
        prediction.confidence = std::max(0.0, std::min(1.0, prediction.confidence));
    } else {
        prediction.confidence = 0.5;
    }
    
    return prediction;
}

void PresentTimingHelper::setTargetPresentTime(uint32_t presentID, uint64_t desiredPresentTime) {
    currentPresentID_ = presentID;
}

void PresentTimingHelper::setDesiredPresentTime(VkPresentTimeGOOGLE* presentTime) {
    if (presentTime && config_.enablePredictiveScheduling) {
        PredictedPresentationTime prediction = predictNextPresentationTime(1);
        presentTime->presentID = ++currentPresentID_;
        presentTime->desiredPresentTime = prediction.targetPresentTime;
    }
}

void PresentTimingHelper::onPresent(uint32_t presentID) {
    currentPresentID_ = presentID;
}

void PresentTimingHelper::updatePresentationTiming() {
    uint64_t currentTimeNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    
    if (currentTimeNs - lastQueryTimeNs_ >= QUERY_INTERVAL_NS) {
        queryPastPresentationTiming();
        lastQueryTimeNs_ = currentTimeNs;
    }
    
    if (config_.enableLowLatencyMode) {
        adjustFrameQueueDepth();
    }
}

double PresentTimingHelper::calculatePresentationLatencyMs() const {
    if (presentationHistory_.size() < 2) {
        return 0.0;
    }
    
    double totalLatency = 0.0;
    size_t count = 0;
    
    for (const auto& timing : presentationHistory_) {
        if (timing.actualPresentTime >= timing.desiredPresentTime) {
            uint64_t latencyNs = timing.actualPresentTime - timing.desiredPresentTime;
            totalLatency += static_cast<double>(latencyNs) / 1000000.0;
            count++;
        }
    }
    
    return count > 0 ? totalLatency / static_cast<double>(count) : 0.0;
}

double PresentTimingHelper::calculateFramePacingJitterMs() const {
    if (presentationHistory_.size() < 3) {
        return 0.0;
    }
    
    std::vector<double> intervals;
    auto it = presentationHistory_.begin();
    auto prevIt = it++;
    
    for (; it != presentationHistory_.end(); ++it, ++prevIt) {
        if (it->actualPresentTime > prevIt->actualPresentTime) {
            uint64_t intervalNs = it->actualPresentTime - prevIt->actualPresentTime;
            intervals.push_back(static_cast<double>(intervalNs) / 1000000.0);
        }
    }
    
    if (intervals.size() < 2) {
        return 0.0;
    }
    
    double avgInterval = 0.0;
    for (double interval : intervals) {
        avgInterval += interval;
    }
    avgInterval /= static_cast<double>(intervals.size());
    
    double jitter = 0.0;
    for (double interval : intervals) {
        double diff = interval - avgInterval;
        jitter += diff * diff;
    }
    jitter = std::sqrt(jitter / static_cast<double>(intervals.size()));
    
    return jitter;
}

double PresentTimingHelper::calculateInputLagMs() const {
    if (presentationHistory_.empty() || !refreshTiming_.isValid) {
        return 0.0;
    }
    
    const auto& latest = presentationHistory_.back();
    
    if (latest.actualPresentTime > 0 && latest.earliestPresentTime > 0) {
        uint64_t marginNs = latest.presentMargin;
        double marginMs = static_cast<double>(marginNs) / 1000000.0;
        
        double frameTimeMs = static_cast<double>(refreshTiming_.refreshCycleDuration) / 1000000.0;
        double inputLagMs = frameTimeMs - marginMs + config_.inputLagCompensationMs;
        
        return (std::max)(0.0, inputLagMs);
    }
    
    return 0.0;
}

void PresentTimingHelper::updateStatistics() {
    averagePresentationLatencyMs_ = calculatePresentationLatencyMs();
    averageJitterMs_ = calculateFramePacingJitterMs();
    averageInputLagMs_ = calculateInputLagMs();
}

void PresentTimingHelper::adjustFrameQueueDepth() {
    if (!config_.enableLowLatencyMode) {
        return;
    }
    
    double inputLag = calculateInputLagMs();
    
    if (inputLag > config_.inputLagCompensationMs + 5.0) {
        logDebug("[PresentTimingHelper] High input lag detected, reducing queue depth");
    }
}

void PresentTimingHelper::logDebug(const char* message) {
    std::lock_guard<std::mutex> lock((timingMutex_));
    if (debugCallback_) {
        debugCallback_(message);
    }
}

void PresentTimingHelper::logError(const char* message) {
    std::lock_guard<std::mutex> lock((timingMutex_));
    if (debugCallback_) {
        debugCallback_(message);
    }
}

FrameQueueManager::FrameQueueManager() {
    frameTimeHistory_.reserve(FRAME_HISTORY_SIZE);
    latencyHistory_.reserve(LATENCY_HISTORY_SIZE);
}

void FrameQueueManager::initialize(const FrameQueueConfig& config) {
    std::lock_guard<std::mutex> lock((queueMutex_));
    config_ = config;
    frameTimeHistory_.clear();
    latencyHistory_.clear();
    droppedFrames_ = 0;
    totalFrames_ = 0;
    queueEfficiency_ = 1.0;
    consecutiveHighLatencyFrames_ = 0;
    consecutiveLowLatencyFrames_ = 0;
}

uint32_t FrameQueueManager::getOptimalQueueDepth(double frameTimeMs, double targetFrameTimeMs) {
    std::lock_guard<std::mutex> lock((queueMutex_));
    
    if (!config_.enableDynamicAdjustment) {
        return config_.currentQueueDepth;
    }
    
    updateEfficiency(frameTimeMs, targetFrameTimeMs);
    
    if (lowLatencyMode_) {
        return config_.minQueueDepth;
    }
    
    double ratio = frameTimeMs / targetFrameTimeMs;
    
    if (ratio > 1.2) {
        if (config_.currentQueueDepth < config_.maxQueueDepth) {
            adjustQueueDepthInternal(1);
        }
    } else if (ratio < 0.8) {
        if (config_.currentQueueDepth > config_.minQueueDepth) {
            adjustQueueDepthInternal(-1);
        }
    }
    
    return config_.currentQueueDepth;
}

void FrameQueueManager::updateQueueDepth(double currentLatencyMs) {
    std::lock_guard<std::mutex> lock((queueMutex_));
    
    latencyHistory_.push_back(currentLatencyMs);
    if (latencyHistory_.size() > LATENCY_HISTORY_SIZE) {
        latencyHistory_.erase(latencyHistory_.begin());
    }
    
    if (!config_.enableDynamicAdjustment) {
        return;
    }
    
    if (currentLatencyMs > config_.highLatencyThresholdMs) {
        consecutiveHighLatencyFrames_++;
        consecutiveLowLatencyFrames_ = 0;
        
        if (consecutiveHighLatencyFrames_ >= 5 && config_.currentQueueDepth > config_.minQueueDepth) {
            adjustQueueDepthInternal(-1);
            consecutiveHighLatencyFrames_ = 0;
        }
    } else if (currentLatencyMs < config_.lowLatencyThresholdMs) {
        consecutiveLowLatencyFrames_++;
        consecutiveHighLatencyFrames_ = 0;
        
        if (consecutiveLowLatencyFrames_ >= 10 && config_.currentQueueDepth < config_.maxQueueDepth) {
            adjustQueueDepthInternal(1);
            consecutiveLowLatencyFrames_ = 0;
        }
    } else {
        consecutiveHighLatencyFrames_ = 0;
        consecutiveLowLatencyFrames_ = 0;
    }
}

void FrameQueueManager::setLowLatencyMode(bool enabled) {
    std::lock_guard<std::mutex> lock((queueMutex_));
    lowLatencyMode_ = enabled;
    
    if (enabled) {
        config_.currentQueueDepth = config_.minQueueDepth;
    }
}

void FrameQueueManager::onFrameStart() {
    std::lock_guard<std::mutex> lock((queueMutex_));
    totalFrames_++;
}

void FrameQueueManager::onFrameEnd() {
}

void FrameQueueManager::adjustQueueDepthInternal(int32_t delta) {
    int32_t newDepth = static_cast<int32_t>(config_.currentQueueDepth) + delta;
    newDepth = std::clamp(newDepth, 
                          static_cast<int32_t>(config_.minQueueDepth),
                          static_cast<int32_t>(config_.maxQueueDepth));
    config_.currentQueueDepth = static_cast<uint32_t>(newDepth);
}

void FrameQueueManager::updateEfficiency(double frameTimeMs, double targetFrameTimeMs) {
    frameTimeHistory_.push_back(frameTimeMs);
    if (frameTimeHistory_.size() > FRAME_HISTORY_SIZE) {
        frameTimeHistory_.erase(frameTimeHistory_.begin());
    }
    
    if (frameTimeHistory_.empty()) {
        queueEfficiency_ = 1.0;
        return;
    }
    
    double avgFrameTime = 0.0;
    for (double ft : frameTimeHistory_) {
        avgFrameTime += ft;
    }
    avgFrameTime /= static_cast<double>(frameTimeHistory_.size());
    
    queueEfficiency_ = targetFrameTimeMs / avgFrameTime;
    queueEfficiency_ = std::min(1.0, queueEfficiency_);
}

void FrameQueueManager::resetStatistics() {
    std::lock_guard<std::mutex> lock((queueMutex_));
    frameTimeHistory_.clear();
    latencyHistory_.clear();
    droppedFrames_ = 0;
    totalFrames_ = 0;
    queueEfficiency_ = 1.0;
    consecutiveHighLatencyFrames_ = 0;
    consecutiveLowLatencyFrames_ = 0;
}

InputLatencyOptimizer::InputLatencyOptimizer() {
    inputLagHistory_.reserve(INPUT_LAG_HISTORY_SIZE);
}

void InputLatencyOptimizer::initialize(VkDevice device) {
    std::lock_guard<std::mutex> lock((inputMutex_));
    device_ = device;
    inputLagHistory_.clear();
    averageInputLagMs_ = 0.0;
}

void InputLatencyOptimizer::beginFrameBoundarySampling() {
    std::lock_guard<std::mutex> lock((inputMutex_));
    
#ifdef _WIN32
    LARGE_INTEGER li;
    QueryPerformanceCounter(&li);
    frameBoundaryStartTime_ = li.QuadPart;
#else
    frameBoundaryStartTime_ = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
#endif
}

void InputLatencyOptimizer::endFrameBoundarySampling() {
    std::lock_guard<std::mutex> lock((inputMutex_));
    
    recordInputSample();
}

void InputLatencyOptimizer::sampleInputAtOptimalTime() {
    std::lock_guard<std::mutex> lock((inputMutex_));
    
#ifdef _WIN32
    LARGE_INTEGER li;
    QueryPerformanceCounter(&li);
    inputSampleTime_ = li.QuadPart;
#else
    inputSampleTime_ = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
#endif
}

bool InputLatencyOptimizer::shouldSampleInputNow(double timeToNextPresentMs) {
    std::lock_guard<std::mutex> lock((inputMutex_));
    
    double optimalOffset = calculateOptimalSamplingOffset();
    
    return timeToNextPresentMs <= optimalOffset;
}

double InputLatencyOptimizer::getCurrentInputLagMs() const {
    return averageInputLagMs_;
}

double InputLatencyOptimizer::getOptimalSamplingTimeMs() const {
    return calculateOptimalSamplingOffset();
}

void InputLatencyOptimizer::update() {
    std::lock_guard<std::mutex> lock((inputMutex_));
    
    if (inputLagHistory_.empty()) {
        return;
    }
    
    double sum = 0.0;
    for (double lag : inputLagHistory_) {
        sum += lag;
    }
    averageInputLagMs_ = sum / static_cast<double>(inputLagHistory_.size());
}

void InputLatencyOptimizer::resetStatistics() {
    std::lock_guard<std::mutex> lock((inputMutex_));
    inputLagHistory_.clear();
    averageInputLagMs_ = 0.0;
}

double InputLatencyOptimizer::calculateOptimalSamplingOffset() const {
    double refreshPeriodMs = 16.666666;
    
    if (presentTimingHelper_ && presentTimingHelper_->isExtensionAvailable()) {
        uint64_t refreshNs = presentTimingHelper_->getRefreshCycleDurationNs();
        if (refreshNs > 0) {
            refreshPeriodMs = static_cast<double>(refreshNs) / 1000000.0;
        }
    }
    
    double optimalOffset = refreshPeriodMs * 0.3;
    
    if (unbufferedRendering_) {
        optimalOffset = refreshPeriodMs * 0.1;
    }
    
    optimalOffset -= config_.inputLagCompensationMs;
    
    return std::max(0.0, optimalOffset);
}

void InputLatencyOptimizer::recordInputSample() {
    if (frameBoundaryStartTime_ == 0 || inputSampleTime_ == 0) {
        return;
    }
    
    double inputLagMs = 0.0;
    
#ifdef _WIN32
    LARGE_INTEGER frequency;
    QueryPerformanceFrequency(&frequency);
    
    int64_t diff = inputSampleTime_ - frameBoundaryStartTime_;
    inputLagMs = static_cast<double>(diff) * 1000.0 / static_cast<double>(frequency.QuadPart);
#else
    inputLagMs = static_cast<double>(inputSampleTime_ - frameBoundaryStartTime_) / 1000000.0;
#endif
    
    inputLagHistory_.push_back(inputLagMs);
    if (inputLagHistory_.size() > INPUT_LAG_HISTORY_SIZE) {
        inputLagHistory_.erase(inputLagHistory_.begin());
    }
}

FSRInferenceProfiler::FSRInferenceProfiler() {
}

FSRInferenceProfiler::~FSRInferenceProfiler() {
    cleanup();
}

bool FSRInferenceProfiler::initialize(VkDevice device, VkPhysicalDevice physicalDevice, uint32_t frameCount) {
    std::lock_guard<std::mutex> lock((profilerMutex_));
    
    device_ = device;
    physicalDevice_ = physicalDevice;
    
    VkQueryPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
    poolInfo.queryType = VK_QUERY_TYPE_TIMESTAMP;
    poolInfo.queryCount = frameCount * 2;
    
    VkResult result = vkCreateQueryPool(device, &poolInfo, nullptr, &timestampQueryPool_);
    if (result != VK_SUCCESS) {
        logError("[FSRInferenceProfiler] Failed to create timestamp query pool");
        return false;
    }
    
    inferenceHistory_.clear();
    lastInferenceNs_ = 0;
    averageInferenceNs_ = 0;
    p95InferenceNs_ = 0;
    varianceCoefficient_ = 0.0f;
    
    return true;
}

void FSRInferenceProfiler::cleanup() {
    std::lock_guard<std::mutex> lock((profilerMutex_));
    
    if (timestampQueryPool_ != VK_NULL_HANDLE && device_ != VK_NULL_HANDLE) {
        vkDestroyQueryPool(device_, timestampQueryPool_, nullptr);
        timestampQueryPool_ = VK_NULL_HANDLE;
    }
    
    inferenceHistory_.clear();
}

void FSRInferenceProfiler::beginInferenceProfiling(VkCommandBuffer cmd, uint32_t frameIndex) {
    std::lock_guard<std::mutex> lock((profilerMutex_));
    
    if (timestampQueryPool_ == VK_NULL_HANDLE) return;
    
    vkCmdResetQueryPool(cmd, timestampQueryPool_, frameIndex * 2, 2);
    vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, timestampQueryPool_, frameIndex * 2);
}

void FSRInferenceProfiler::endInferenceProfiling(VkCommandBuffer cmd, uint32_t frameIndex) {
    std::lock_guard<std::mutex> lock((profilerMutex_));
    
    if (timestampQueryPool_ == VK_NULL_HANDLE) return;
    
    vkCmdWriteTimestamp(cmd, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, timestampQueryPool_, frameIndex * 2 + 1);
}

void FSRInferenceProfiler::recordInferenceTime(uint64_t durationNs) {
    std::lock_guard<std::mutex> lock((profilerMutex_));
    
    inferenceHistory_.push_back(durationNs);
    if (inferenceHistory_.size() > INFERENCE_HISTORY_SIZE) {
        inferenceHistory_.erase(inferenceHistory_.begin());
    }
    
    lastInferenceNs_ = durationNs;
}

void FSRInferenceProfiler::updateStatistics() {
    std::lock_guard<std::mutex> lock((profilerMutex_));
    
    if (inferenceHistory_.empty()) return;
    
    std::vector<uint64_t> sorted(inferenceHistory_.begin(), inferenceHistory_.end());
    std::sort(sorted.begin(), sorted.end());
    
    uint64_t sum = 0;
    for (uint64_t t : sorted) {
        sum += t;
    }
    averageInferenceNs_ = sum / sorted.size();
    
    p95InferenceNs_ = sorted[static_cast<size_t>(sorted.size() * 0.95)];
    
    if (sorted.size() >= 3) {
        double variance = 0.0;
        for (uint64_t t : sorted) {
            double diff = static_cast<double>(t) - static_cast<double>(averageInferenceNs_);
            variance += diff * diff;
        }
        variance /= sorted.size();
        double stdDev = std::sqrt(variance);
        
        if (averageInferenceNs_ > 0) {
            varianceCoefficient_ = stdDev / static_cast<double>(averageInferenceNs_);
        }
    }
}

uint64_t FSRInferenceProfiler::getInferenceTime(uint32_t frameIndex) {
    std::lock_guard<std::mutex> lock((profilerMutex_));
    
    if (timestampQueryPool_ == VK_NULL_HANDLE || device_ == VK_NULL_HANDLE) {
        return 0;
    }
    
    uint64_t timestamps[2] = {0, 0};
    VkResult result = vkGetQueryPoolResults(
        device_, timestampQueryPool_, frameIndex * 2, 2,
        sizeof(timestamps), timestamps, sizeof(uint64_t),
        VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT
    );
    
    if (result != VK_SUCCESS) {
        return 0;
    }
    
    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(physicalDevice_, &props);
    
    uint64_t durationNs = (timestamps[1] - timestamps[0]) * static_cast<uint64_t>(props.limits.timestampPeriod);
    
    recordInferenceTime(durationNs);
    
    return durationNs;
}

bool FSRInferenceProfiler::isInferenceStable() const {
    return varianceCoefficient_ < 0.15;
}

uint64_t FSRInferenceProfiler::calculatePercentile(const std::deque<uint64_t>& data, float percentile) const {
    if (data.empty()) return 0;
    
    std::vector<uint64_t> sorted(data.begin(), data.end());
    std::sort(sorted.begin(), sorted.end());
    
    size_t index = static_cast<size_t>(sorted.size() * percentile);
    index = std::min(index, sorted.size() - 1);
    
    return sorted[index];
}

void FSRInferenceProfiler::logError(const char* message) {
    std::lock_guard<std::mutex> lock((profilerMutex_));
    if (debugCallback_) {
        debugCallback_(message);
    }
}

float FSRInferenceProfiler::calculateVarianceCoefficient() const {
    if (inferenceHistory_.size() < 3) return 0.0f;
    
    uint64_t sum = 0;
    for (uint64_t t : inferenceHistory_) {
        sum += t;
    }
    double avg = static_cast<double>(sum) / inferenceHistory_.size();
    
    if (avg < 1.0) return 0.0f;
    
    double variance = 0.0;
    for (uint64_t t : inferenceHistory_) {
        double diff = static_cast<double>(t) - avg;
        variance += diff * diff;
    }
    variance /= inferenceHistory_.size();
    double stdDev = std::sqrt(variance);
    
    return static_cast<float>(stdDev / avg);
}

uint64_t AdaptivePresentScheduler::calculateDynamicSafetyMargin() {
    std::lock_guard<std::mutex> lock((schedulerMutex_));
    updateMargin();
    return marginConfig_.totalMarginNs;
}

AdaptivePresentScheduler::AdaptivePresentScheduler() {
}

AdaptivePresentScheduler::~AdaptivePresentScheduler() {
}

void AdaptivePresentScheduler::initialize(const AdaptiveSafetyMargin& config) {
    std::lock_guard<std::mutex> lock((schedulerMutex_));
    
    marginConfig_ = config;
    refreshCycleNs_ = 16666666;
    targetRefreshRateHz_ = 60.0f;
}

void AdaptivePresentScheduler::setRefreshCycle(uint64_t refreshCycleNs) {
    std::lock_guard<std::mutex> lock((schedulerMutex_));
    refreshCycleNs_ = refreshCycleNs;
}

void AdaptivePresentScheduler::setTargetRefreshRate(float refreshRateHz) {
    std::lock_guard<std::mutex> lock((schedulerMutex_));
    targetRefreshRateHz_ = refreshRateHz;
}

void AdaptivePresentScheduler::updateFSRInferenceTime(uint64_t inferenceTimeNs) {
    std::lock_guard<std::mutex> lock((schedulerMutex_));
    
    fsrInferenceHistory_.push_back(inferenceTimeNs);
    if (fsrInferenceHistory_.size() > 30) {
        fsrInferenceHistory_.erase(fsrInferenceHistory_.begin());
    }
    
    updateMargin();
}

void AdaptivePresentScheduler::updateRenderTime(uint64_t renderTimeNs) {
    std::lock_guard<std::mutex> lock((schedulerMutex_));
    
    renderTimeHistory_.push_back(renderTimeNs);
    if (renderTimeHistory_.size() > 30) {
        renderTimeHistory_.erase(renderTimeHistory_.begin());
    }
    
    updateMargin();
}

void AdaptivePresentScheduler::updateJitter(uint64_t jitterNs) {
    std::lock_guard<std::mutex> lock((schedulerMutex_));
    
    jitterHistory_.push_back(jitterNs);
    if (jitterHistory_.size() > 30) {
        jitterHistory_.erase(jitterHistory_.begin());
    }
    
    updateMargin();
}

uint64_t AdaptivePresentScheduler::calculateSubmitDeadline(uint64_t nextVBlankNs) {
    std::lock_guard<std::mutex> lock((schedulerMutex_));
    
    uint64_t estimatedRender = estimateRenderTime();
    uint64_t estimatedFSR = estimateFSRInferenceTime();
    
    return nextVBlankNs - estimatedRender - estimatedFSR - marginConfig_.totalMarginNs;
}

bool AdaptivePresentScheduler::shouldSubmitNow(uint64_t currentTimeNs, uint64_t nextVBlankNs) {
    uint64_t deadline = calculateSubmitDeadline(nextVBlankNs);
    return currentTimeNs >= deadline;
}

void AdaptivePresentScheduler::updateMargin() {
    if (fsrInferenceHistory_.empty()) {
        marginConfig_.fsrInferenceMarginNs = 0;
    } else {
        std::vector<uint64_t> sorted(fsrInferenceHistory_.begin(), fsrInferenceHistory_.end());
        std::sort(sorted.begin(), sorted.end());
        uint64_t p95 = sorted[static_cast<size_t>(sorted.size() * 0.95)];
        marginConfig_.fsrInferenceMarginNs = static_cast<uint64_t>(p95 * 1.2);
    }
    
    if (jitterHistory_.empty()) {
        marginConfig_.jitterMarginNs = 0;
    } else {
        uint64_t avgJitter = 0;
        for (uint64_t j : jitterHistory_) {
            avgJitter += j;
        }
        avgJitter /= jitterHistory_.size();
        marginConfig_.jitterMarginNs = static_cast<uint64_t>(avgJitter * 0.5);
    }
    
    marginConfig_.totalMarginNs = marginConfig_.baseMarginNs + 
                                 marginConfig_.fsrInferenceMarginNs + 
                                 marginConfig_.jitterMarginNs;
}

uint64_t AdaptivePresentScheduler::estimateRenderTime() {
    if (renderTimeHistory_.empty()) return 4000000;
    
    uint64_t sum = 0;
    for (uint64_t t : renderTimeHistory_) {
        sum += t;
    }
    return sum / renderTimeHistory_.size();
}

uint64_t AdaptivePresentScheduler::estimateFSRInferenceTime() {
    if (fsrInferenceHistory_.empty()) return 4000000;
    
    std::vector<uint64_t> sorted(fsrInferenceHistory_.begin(), fsrInferenceHistory_.end());
    std::sort(sorted.begin(), sorted.end());
    return sorted[static_cast<size_t>(sorted.size() * 0.90)];
}

FSRVersionManager::FSRVersionManager() {
}

FSRVersionManager::~FSRVersionManager() {
}

void FSRVersionManager::initialize(VkPhysicalDevice physicalDevice) {
    std::lock_guard<std::mutex> lock((versionMutex_));
    
    physicalDevice_ = physicalDevice;
    hardwareTier_ = detectHardwareTier(physicalDevice);
    updateActiveConfig();
}

FSRHardwareTier FSRVersionManager::detectHardwareTier(VkPhysicalDevice physicalDevice) {
    if (physicalDevice == VK_NULL_HANDLE) {
        return FSRHardwareTier::FALLBACK;
    }
    
    VkPhysicalDeviceProperties2 props2 = {};
    props2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
    vkGetPhysicalDeviceProperties2(physicalDevice, &props2);
    
    uint32_t vendorID = props2.properties.vendorID;
    uint32_t deviceID = props2.properties.deviceID;
    
    if (vendorID == 0x1002) {
        if (deviceID >= 0x7400 && deviceID < 0x7800) {
            return FSRHardwareTier::RDNA4_NATIVE;
        }
        if (deviceID >= 0x7400 - 0x400 && deviceID < 0x7400) {
            return FSRHardwareTier::RDNA3_SIMULATED;
        }
    }
    
    if (props2.properties.apiVersion >= VK_API_VERSION_1_2) {
        return FSRHardwareTier::GENERIC_COMPUTE;
    }
    
    return FSRHardwareTier::FALLBACK;
}

void FSRVersionManager::configure(const FSRConfig& config) {
    std::lock_guard<std::mutex> lock((versionMutex_));
    requestedConfig_ = config;
    updateActiveConfig();
}

bool FSRVersionManager::shouldFallbackToFSR31() const {
    std::lock_guard<std::mutex> lock((versionMutex_));
    
    if (inferenceHistory_.size() < 30) return false;
    
    uint64_t avg = 0, maxVal = 0, minVal = UINT64_MAX;
    for (uint64_t t : inferenceHistory_) {
        avg += t;
        maxVal = (std::max)(maxVal, t);
        minVal = (std::min)(minVal, t);
    }
    avg /= inferenceHistory_.size();
    
    double variance = 0;
    for (uint64_t t : inferenceHistory_) {
        double diff = static_cast<double>(t) - static_cast<double>(avg);
        variance += diff * diff;
    }
    variance /= inferenceHistory_.size();
    double stdDev = std::sqrt(variance);
    
    double coefficient = avg > 0 ? stdDev / static_cast<double>(avg) : 0;
    
    if (coefficient > requestedConfig_.varianceThreshold) return true;
    if (maxVal > avg * 2) return true;
    if (avg > static_cast<uint64_t>(requestedConfig_.inferenceTimeThresholdMs * 1000000)) return true;
    
    return false;
}

void FSRVersionManager::performAutoFallback() {
    std::lock_guard<std::mutex> lock((versionMutex_));
    
    if (activeConfig_.version == FSRVersion::FSR_4_0) {
        activeConfig_.version = FSRVersion::FSR_3_1;
        activeConfig_.maxInferenceTimeMs = 6;
    }
}

float FSRVersionManager::calculateTimeScale(float actualFrameTimeMs) {
    std::lock_guard<std::mutex> lock((versionMutex_));
    
    float targetFrameTimeMs = 1000.0f / requestedConfig_.targetRefreshRate;
    float timeScale = actualFrameTimeMs / targetFrameTimeMs;
    
    return std::clamp(timeScale, 0.5f, 2.0f);
}

void FSRVersionManager::updateActiveConfig() {
    switch (hardwareTier_) {
        case FSRHardwareTier::RDNA4_NATIVE:
            activeConfig_.version = requestedConfig_.version;
            activeConfig_.maxInferenceTimeMs = 4;
            activeConfig_.quality = FSRQualityMode::Quality;
            break;
            
        case FSRHardwareTier::RDNA3_SIMULATED:
            if (requestedConfig_.version == FSRVersion::FSR_4_0) {
                activeConfig_.version = FSRVersion::FSR_4_0;
                activeConfig_.maxInferenceTimeMs = 8;
                activeConfig_.quality = FSRQualityMode::Balanced;
            } else {
                activeConfig_ = requestedConfig_;
            }
            break;
            
        case FSRHardwareTier::GENERIC_COMPUTE:
            activeConfig_.version = FSRVersion::FSR_3_1;
            activeConfig_.maxInferenceTimeMs = 6;
            activeConfig_.quality = FSRQualityMode::Quality;
            break;
            
        default:
            activeConfig_.version = FSRVersion::FSR_3_1;
            activeConfig_.maxInferenceTimeMs = 5;
            activeConfig_.quality = FSRQualityMode::Performance;
            break;
    }
}

LateLatchManager::LateLatchManager() {}

LateLatchManager::~LateLatchManager() {
    cleanup();
}

bool LateLatchManager::initialize(VkDevice device, VkPhysicalDevice physicalDevice) {
    std::lock_guard<std::mutex> lock((latchMutex_));
    
    device_ = device;
    physicalDevice_ = physicalDevice;
    
    if (!createBuffer()) {
        logError("[LateLatchManager] Failed to create buffer");
        return false;
    }
    
    initialized_ = true;
    logDebug("[LateLatchManager] Initialized successfully");
    return true;
}

void LateLatchManager::cleanup() {
    std::lock_guard<std::mutex> lock((latchMutex_));
    
    if (!initialized_) return;
    
    destroyBuffer();
    initialized_ = false;
}

bool LateLatchManager::createBuffer() {
    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = sizeof(LateLatchData);
    bufferInfo.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    
    VkResult result = vkCreateBuffer(device_, &bufferInfo, nullptr, &latchBuffer_);
    if (result != VK_SUCCESS) {
        logError("[LateLatchManager] vkCreateBuffer failed");
        return false;
    }
    
    VkMemoryRequirements memReqs;
    vkGetBufferMemoryRequirements(device_, latchBuffer_, &memReqs);
    
    VkPhysicalDeviceMemoryProperties memProps;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProps);
    
    uint32_t memoryTypeIndex = UINT32_MAX;
    VkMemoryPropertyFlags requiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
    
    for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
        if ((memReqs.memoryTypeBits & (1 << i)) && 
            (memProps.memoryTypes[i].propertyFlags & requiredFlags) == requiredFlags) {
            memoryTypeIndex = i;
            break;
        }
    }
    
    if (memoryTypeIndex == UINT32_MAX) {
        logError("[LateLatchManager] No suitable memory type found");
        vkDestroyBuffer(device_, latchBuffer_, nullptr);
        latchBuffer_ = VK_NULL_HANDLE;
        return false;
    }
    
    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memReqs.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;
    
    result = vkAllocateMemory(device_, &allocInfo, nullptr, &latchMemory_);
    if (result != VK_SUCCESS) {
        logError("[LateLatchManager] vkAllocateMemory failed");
        vkDestroyBuffer(device_, latchBuffer_, nullptr);
        latchBuffer_ = VK_NULL_HANDLE;
        return false;
    }
    
    result = vkBindBufferMemory(device_, latchBuffer_, latchMemory_, 0);
    if (result != VK_SUCCESS) {
        logError("[LateLatchManager] vkBindBufferMemory failed");
        vkFreeMemory(device_, latchMemory_, nullptr);
        vkDestroyBuffer(device_, latchBuffer_, nullptr);
        latchMemory_ = VK_NULL_HANDLE;
        latchBuffer_ = VK_NULL_HANDLE;
        return false;
    }
    
    result = vkMapMemory(device_, latchMemory_, 0, sizeof(LateLatchData), 0, &mappedMemory_);
    if (result != VK_SUCCESS || mappedMemory_ == nullptr) {
        logError("[LateLatchManager] vkMapMemory failed");
        vkFreeMemory(device_, latchMemory_, nullptr);
        vkDestroyBuffer(device_, latchBuffer_, nullptr);
        latchMemory_ = VK_NULL_HANDLE;
        latchBuffer_ = VK_NULL_HANDLE;
        return false;
    }
    
    return true;
}

void LateLatchManager::destroyBuffer() {
    if (mappedMemory_) {
        vkUnmapMemory(device_, latchMemory_);
        mappedMemory_ = nullptr;
    }
    if (latchMemory_) {
        vkFreeMemory(device_, latchMemory_, nullptr);
        latchMemory_ = VK_NULL_HANDLE;
    }
    if (latchBuffer_) {
        vkDestroyBuffer(device_, latchBuffer_, nullptr);
        latchBuffer_ = VK_NULL_HANDLE;
    }
}

void LateLatchManager::updateAtLastMoment(const float* viewMatrix, const float* projMatrix) {
    std::lock_guard<std::mutex> lock((latchMutex_));
    
    latchData_.frameId++;
    
    if (viewMatrix) {
        memcpy(latchData_.viewMatrix, viewMatrix, sizeof(float) * 16);
    }
    
    if (projMatrix) {
        memcpy(latchData_.projectionMatrix, projMatrix, sizeof(float) * 16);
    }
    
    auto now = std::chrono::high_resolution_clock::now();
    auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count();
    latchData_.inputTimestamp = static_cast<uint64_t>(ns);
    latchData_.dataReady = 1;
    
    if (mappedMemory_) {
        memcpy(mappedMemory_, &latchData_, sizeof(LateLatchData));
    }
}

void LateLatchManager::logDebug(const char* message) {
    if (debugCallback_) {
        debugCallback_(message);
    }
}

void LateLatchManager::logError(const char* message) {
    if (debugCallback_) {
        debugCallback_(message);
    }
}

#ifdef _WIN32
ExclusiveFullscreenManager::ExclusiveFullscreenManager() {}

ExclusiveFullscreenManager::~ExclusiveFullscreenManager() {
    disableExclusiveFullscreen();
}

bool ExclusiveFullscreenManager::enableExclusiveFullscreen(HWND hwnd) {
    std::lock_guard<std::mutex> lock((fullscreenMutex_));
    
    if (isExclusive_) return true;
    
    hwnd_ = hwnd;
    originalStyle_ = GetWindowLongPtr(hwnd, GWL_STYLE);
    GetWindowRect(hwnd, &originalRect_);
    
    EnumDisplaySettings(nullptr, ENUM_CURRENT_SETTINGS, &originalDisplayMode_);
    
    LONG_PTR newStyle = WS_POPUP | WS_VISIBLE | WS_SYSMENU;
    SetWindowLongPtr(hwnd, GWL_STYLE, newStyle);
    
    HMONITOR hmon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi = { sizeof(mi) };
    GetMonitorInfo(hmon, &mi);
    
    DEVMODE dm = { sizeof(dm) };
    dm.dmPelsWidth = mi.rcMonitor.right - mi.rcMonitor.left;
    dm.dmPelsHeight = mi.rcMonitor.bottom - mi.rcMonitor.top;
    dm.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
    
    LONG dispResult = ChangeDisplaySettings(&dm, CDS_FULLSCREEN);
    if (dispResult != DISP_CHANGE_SUCCESSFUL) {
        logError("[ExclusiveFullscreenManager] ChangeDisplaySettings failed");
        SetWindowLongPtr(hwnd, GWL_STYLE, originalStyle_);
        return false;
    }
    
    SetWindowPos(hwnd, HWND_TOPMOST,
                 mi.rcMonitor.left, mi.rcMonitor.top,
                 dm.dmPelsWidth, dm.dmPelsHeight,
                 SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    
    SetForegroundWindow(hwnd);
    SetFocus(hwnd);
    
#pragma warning(push)
#pragma warning(disable: 4995)
    DwmEnableComposition(DWM_EC_DISABLECOMPOSITION);
#pragma warning(pop)
    
    isExclusive_ = true;
    logDebug("[ExclusiveFullscreenManager] Exclusive fullscreen enabled");
    return true;
}

void ExclusiveFullscreenManager::disableExclusiveFullscreen() {
    std::lock_guard<std::mutex> lock((fullscreenMutex_));
    
    if (!isExclusive_) return;
    
#pragma warning(push)
#pragma warning(disable: 4995)
    DwmEnableComposition(DWM_EC_ENABLECOMPOSITION);
#pragma warning(pop)
    
    ChangeDisplaySettings(nullptr, 0);
    
    if (hwnd_) {
        SetWindowLongPtr(hwnd_, GWL_STYLE, originalStyle_);
        SetWindowPos(hwnd_, HWND_NOTOPMOST,
                     originalRect_.left, originalRect_.top,
                     originalRect_.right - originalRect_.left,
                     originalRect_.bottom - originalRect_.top,
                     SWP_FRAMECHANGED | SWP_SHOWWINDOW);
    }
    
    isExclusive_ = false;
    logDebug("[ExclusiveFullscreenManager] Exclusive fullscreen disabled");
}

bool ExclusiveFullscreenManager::isDWMActive(HWND hwnd) {
    BOOL compositionEnabled = FALSE;
    DwmIsCompositionEnabled(&compositionEnabled);
    
    if (!compositionEnabled) return false;
    
    HWND foreground = GetForegroundWindow();
    if (foreground != hwnd) return true;
    
    RECT windowRect, screenRect;
    GetWindowRect(hwnd, &windowRect);
    GetClientRect(GetDesktopWindow(), &screenRect);
    
    bool isFullscreen = 
        windowRect.left <= screenRect.left &&
        windowRect.top <= screenRect.top &&
        windowRect.right >= screenRect.right &&
        windowRect.bottom >= screenRect.bottom;
    
    return !isFullscreen;
}

void ExclusiveFullscreenManager::logDebug(const char* message) {
    if (debugCallback_) {
        debugCallback_(message);
    }
}

void ExclusiveFullscreenManager::logError(const char* message) {
    if (debugCallback_) {
        debugCallback_(message);
    }
}
#endif

FSRInferenceCompensator::FSRInferenceCompensator() {}

void FSRInferenceCompensator::initialize() {
    std::lock_guard<std::mutex> lock((compensatorMutex_));
    inferenceHistory_.clear();
    predictedInferenceNs_ = 4000000;
    minInferenceNs_ = UINT64_MAX;
    maxInferenceNs_ = 0;
}

void FSRInferenceCompensator::recordInference(uint64_t durationNs) {
    std::lock_guard<std::mutex> lock((compensatorMutex_));
    
    inferenceHistory_.push_back(durationNs);
    if (inferenceHistory_.size() > HISTORY_SIZE) {
        inferenceHistory_.erase(inferenceHistory_.begin());
    }
    
    minInferenceNs_ = std::min(minInferenceNs_, durationNs);
    maxInferenceNs_ = std::max(maxInferenceNs_, durationNs);
    
    updatePrediction();
}

void FSRInferenceCompensator::updatePrediction() {
    if (inferenceHistory_.empty()) return;
    
    std::vector<uint64_t> sorted(inferenceHistory_.begin(), inferenceHistory_.end());
    std::sort(sorted.begin(), sorted.end());
    
    predictedInferenceNs_ = sorted[sorted.size() * 90 / 100];
}

bool FSRInferenceCompensator::isInferenceStable() const {
    std::lock_guard<std::mutex> lock((compensatorMutex_));
    
    if (inferenceHistory_.size() < 10) return true;
    
    return (maxInferenceNs_ - minInferenceNs_) < 2000000;
}

double FSRInferenceCompensator::getCompensationFactor() const {
    std::lock_guard<std::mutex> lock((compensatorMutex_));
    
    if (inferenceHistory_.empty()) return 1.0;
    
    double jitter = calculateJitter();
    double avgInference = static_cast<double>(predictedInferenceNs_);
    
    return 1.0 + (jitter / avgInference) * 0.5;
}

uint64_t FSRInferenceCompensator::getCompensatedWaitTime(uint64_t targetWaitNs) const {
    std::lock_guard<std::mutex> lock((compensatorMutex_));

    double jitter = calculateJitterInternal();
    double avgInference = static_cast<double>(predictedInferenceNs_);
    double factor = (avgInference > 0.0) ? (1.0 + (jitter / avgInference) * 0.5) : 1.0;

    return static_cast<uint64_t>(static_cast<double>(targetWaitNs) * factor);
}

double FSRInferenceCompensator::calculateJitter() const {
    std::lock_guard<std::mutex> lock((compensatorMutex_));
    return calculateJitterInternal();
}

double FSRInferenceCompensator::calculateJitterInternal() const {
    if (inferenceHistory_.size() < 2) return 0.0;
    
    double avg = 0;
    for (uint64_t v : inferenceHistory_) {
        avg += static_cast<double>(v);
    }
    avg /= static_cast<double>(inferenceHistory_.size());
    
    double variance = 0;
    for (uint64_t v : inferenceHistory_) {
        double diff = static_cast<double>(v) - avg;
        variance += diff * diff;
    }
    variance /= static_cast<double>(inferenceHistory_.size());
    
    return std::sqrt(variance) / 1000000.0;
}

ScanlineSynchronizer::ScanlineSynchronizer() 
    : hardwareScanlineSupported_(false)
    , d3dkmtHandle_(nullptr)
    , adapterHandle_(nullptr)
    , hMonitor_(nullptr) {
}

void ScanlineSynchronizer::initialize(uint32_t totalScanlines, double refreshRateHz) {
    totalScanlines_.store(totalScanlines);
    refreshRateHz_.store(refreshRateHz);
    
#ifdef _WIN32
    detectHardwareScanlineSupport();
#endif
}

#ifdef _WIN32
void ScanlineSynchronizer::detectHardwareScanlineSupport() {
    hardwareScanlineSupported_ = false;
    
    DISPLAY_DEVICEA dd = {};
    dd.cb = sizeof(dd);
    
    for (DWORD i = 0; EnumDisplayDevicesA(nullptr, i, &dd, 0); i++) {
        if (dd.StateFlags & DISPLAY_DEVICE_ACTIVE) {
            DEVMODEA dm = {};
            dm.dmSize = sizeof(dm);
            
            if (EnumDisplaySettingsA(dd.DeviceName, ENUM_CURRENT_SETTINGS, &dm)) {
                if (dm.dmDisplayFrequency > 0) {
                    refreshRateHz_.store(static_cast<double>(dm.dmDisplayFrequency));
                }
                if (dm.dmPelsHeight > 0) {
                    totalScanlines_.store(dm.dmPelsHeight);
                }
                
                HMONITOR hmon = MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
                if (hmon) {
                    hMonitor_ = hmon;
                    
                    MONITORINFOEXA mi = {};
                    mi.cbSize = sizeof(mi);
                    if (GetMonitorInfoA(hmon, &mi)) {
                        if (strcmp(mi.szDevice, dd.DeviceName) == 0) {
                            hardwareScanlineSupported_ = tryInitializeD3DKMT(dd.DeviceName);
                        }
                    }
                }
                break;
            }
        }
    }
    
    if (!hardwareScanlineSupported_) {
        logDebug("[ScanlineSynchronizer] Hardware scanline detection not available, using software estimation");
    }
}

bool ScanlineSynchronizer::tryInitializeD3DKMT(const char* deviceName) {
    typedef NTSTATUS (WINAPI *D3DKMTOpenAdapterFromHdcFunc)(D3DKMT_OPENADAPTERFROMHDC*);
    typedef NTSTATUS (WINAPI *D3DKMTCloseAdapterFunc)(const D3DKMT_CLOSEADAPTER*);
    typedef NTSTATUS (WINAPI *D3DKMTGetScanLineFunc)(D3DKMT_GETSCANLINE*);
    
    static HMODULE gdi32Module = LoadLibraryA("gdi32.dll");
    if (!gdi32Module) return false;
    
    static D3DKMTOpenAdapterFromHdcFunc pD3DKMTOpenAdapterFromHdc = 
        reinterpret_cast<D3DKMTOpenAdapterFromHdcFunc>(GetProcAddress(gdi32Module, "D3DKMTOpenAdapterFromHdc"));
    static D3DKMTCloseAdapterFunc pD3DKMTCloseAdapter = 
        reinterpret_cast<D3DKMTCloseAdapterFunc>(GetProcAddress(gdi32Module, "D3DKMTCloseAdapter"));
    static D3DKMTGetScanLineFunc pD3DKMTGetScanLine = 
        reinterpret_cast<D3DKMTGetScanLineFunc>(GetProcAddress(gdi32Module, "D3DKMTGetScanLine"));
    
    if (!pD3DKMTOpenAdapterFromHdc || !pD3DKMTCloseAdapter || !pD3DKMTGetScanLine) {
        return false;
    }
    
    HDC hdc = CreateDCA(nullptr, deviceName, nullptr, nullptr);
    if (!hdc) return false;
    
    D3DKMT_OPENADAPTERFROMHDC openAdapter = {};
    openAdapter.hDc = hdc;
    
    NTSTATUS status = pD3DKMTOpenAdapterFromHdc(&openAdapter);
    DeleteDC(hdc);
    
    if (status != 0) {
        return false;
    }
    
    adapterHandle_ = reinterpret_cast<void*>(openAdapter.hAdapter);
    
    D3DKMT_GETSCANLINE getScanLine = {};
    getScanLine.hAdapter = openAdapter.hAdapter;
    getScanLine.VidPnSourceId = openAdapter.VidPnSourceId;
    
    status = pD3DKMTGetScanLine(&getScanLine);
    
    D3DKMT_CLOSEADAPTER closeAdapter = {};
    closeAdapter.hAdapter = openAdapter.hAdapter;
    pD3DKMTCloseAdapter(&closeAdapter);
    adapterHandle_ = nullptr;
    
    if (status == 0) {
        d3dkmtOpenAdapterFromHdc_ = pD3DKMTOpenAdapterFromHdc;
        d3dkmtCloseAdapter_ = pD3DKMTCloseAdapter;
        d3dkmtGetScanLine_ = pD3DKMTGetScanLine;
        vidPnSourceId_ = openAdapter.VidPnSourceId;
        logDebug("[ScanlineSynchronizer] Hardware scanline detection initialized successfully");
        return true;
    }
    
    return false;
}

uint32_t ScanlineSynchronizer::getHardwareScanline() {
    if (!hardwareScanlineSupported_ || !d3dkmtGetScanLine_) {
        return UINT32_MAX;
    }
    
    HDC hdc = GetDC(nullptr);
    if (!hdc) return UINT32_MAX;
    
    D3DKMT_OPENADAPTERFROMHDC openAdapter = {};
    openAdapter.hDc = hdc;
    
    NTSTATUS status = d3dkmtOpenAdapterFromHdc_(&openAdapter);
    ReleaseDC(nullptr, hdc);
    
    if (status != 0) {
        return UINT32_MAX;
    }
    
    D3DKMT_GETSCANLINE getScanLine = {};
    getScanLine.hAdapter = openAdapter.hAdapter;
    getScanLine.VidPnSourceId = openAdapter.VidPnSourceId;
    
    status = d3dkmtGetScanLine_(&getScanLine);
    
    D3DKMT_CLOSEADAPTER closeAdapter = {};
    closeAdapter.hAdapter = openAdapter.hAdapter;
    d3dkmtCloseAdapter_(&closeAdapter);
    
    if (status != 0) {
        return UINT32_MAX;
    }
    
    if (getScanLine.InVerticalBlank) {
        return 0;
    }
    
    return getScanLine.ScanLine;
}
#endif

uint32_t ScanlineSynchronizer::getCurrentScanline() {
    std::lock_guard<std::mutex> lock(syncMutex_);
#ifdef _WIN32
    if (hardwareScanlineSupported_) {
        uint32_t hwScanline = getHardwareScanline();
        if (hwScanline != UINT32_MAX) {
            return hwScanline;
        }
    }
    
    LARGE_INTEGER counter, frequency;
    QueryPerformanceCounter(&counter);
    QueryPerformanceFrequency(&frequency);
    
    uint64_t currentTimeNs = (counter.QuadPart * 1000000000ULL) / frequency.QuadPart;
    uint64_t refreshCycleNs = static_cast<uint64_t>(1000000000.0 / refreshRateHz_.load());
    uint64_t scanlineTimeNs = refreshCycleNs / totalScanlines_.load();
    
    uint64_t cyclePosition = currentTimeNs % refreshCycleNs;
    return static_cast<uint32_t>(cyclePosition / scanlineTimeNs);
#else
    LOGW("getCurrentScanline: Windows，0");
    return 0;
#endif
}

bool ScanlineSynchronizer::waitForScanline(uint32_t targetLine, uint32_t tolerance) {
    std::lock_guard<std::mutex> lock(syncMutex_);
    if (!enabled_) return true;
    
    uint32_t currentLine = getCurrentScanline();
    
    if (currentLine > targetLine) {
        return false;
    }
    
    while (getCurrentScanline() < targetLine) {
#ifdef _WIN32
        _mm_pause();
#else
        std::this_thread::yield();
#endif
    }
    
    return true;
}

uint32_t ScanlineSynchronizer::calculateSafeScanline(double marginMs) {
    std::lock_guard<std::mutex> lock(syncMutex_);
    double scanlineTime = getScanlineTime();
    uint64_t renderTimeNs = static_cast<uint64_t>(marginMs * 1000000.0);
    uint32_t linesNeeded = static_cast<uint32_t>(renderTimeNs / static_cast<uint64_t>(scanlineTime));
    
    uint32_t safeLine = totalScanlines_.load() - linesNeeded - 10;
    return (std::max)(10u, safeLine);
}

double ScanlineSynchronizer::getScanlineTime() const {
    std::lock_guard<std::mutex> lock(const_cast<std::mutex&>(syncMutex_));
    uint64_t refreshCycleNs = static_cast<uint64_t>(1000000000.0 / refreshRateHz_.load());
    return static_cast<double>(refreshCycleNs / totalScanlines_.load());
}

static ZeroFrameSyncManager g_zeroFrameSyncManager;

ZeroFrameSyncManager* getZeroFrameSyncManager() {
    return &g_zeroFrameSyncManager;
}

void zeroFrameSyncResetMotionVectors() {
    auto* manager = getZeroFrameSyncManager();
    if (manager && manager->isInitialized()) {
        manager->setMotionVectorVisualizationEnabled(false);
    }
}

void zeroFrameSyncResetReactiveMask() {
    auto* manager = getZeroFrameSyncManager();
    if (manager && manager->isInitialized()) {
        manager->setReactiveMaskVisualizationEnabled(false);
    }
}

void zeroFrameSyncResetUIBuffer() {
    auto* manager = getZeroFrameSyncManager();
    if (manager && manager->isInitialized()) {
        manager->setDepthVisualizationEnabled(false);
    }
}

void zeroFrameSyncDestroyDepthBuffer() {
    auto* manager = getZeroFrameSyncManager();
    if (manager && manager->isInitialized()) {
        manager->cleanup();
    }
}

void zeroFrameSyncDestroyReactiveMask() {
    auto* manager = getZeroFrameSyncManager();
    if (manager && manager->isInitialized()) {
        manager->setReactiveMaskVisualizationEnabled(false);
    }
}

void zeroFrameSyncDestroyFSR2History() {
    auto* manager = getZeroFrameSyncManager();
    if (manager && manager->isInitialized()) {
        manager->cleanup();
    }
}

void zeroFrameSyncDestroyUIComposite() {
    auto* manager = getZeroFrameSyncManager();
    if (manager && manager->isInitialized()) {
        manager->setPerformanceOverlayEnabled(false);
    }
}

void zeroFrameSyncDestroyFSR4() {
    auto* manager = getZeroFrameSyncManager();
    if (manager && manager->isInitialized()) {
        manager->cleanup();
    }
}

void zeroFrameSyncResetAll() {
    auto* manager = getZeroFrameSyncManager();
    if (manager && manager->isInitialized()) {
        manager->cleanup();
    }
}

}