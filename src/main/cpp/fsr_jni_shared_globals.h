#ifndef FSR_JNI_SHARED_GLOBALS_H
#define FSR_JNI_SHARED_GLOBALS_H

// Shared struct definitions and global declarations for split JNI files.
// Definitions are in fsr_jni_impl.cpp; this header provides extern access.

#include <vulkan/vulkan.h>
#include <vector>
#include <array>
#include <queue>
#include <mutex>
#include <atomic>
#include <map>
#include <cstdint>
#include "fsr_log.h"

// Forward declarations
struct LightweightNNPipeline;

// ==================== FencePool ====================
struct FencePool {
    static constexpr size_t MAX_FENCES = 8;
    std::array<VkFence, MAX_FENCES> fences;
    std::array<bool, MAX_FENCES> inUse;
    std::queue<size_t> availableSlots;
    std::mutex mutex;

    FencePool() {
        for (size_t i = 0; i < MAX_FENCES; i++) {
            fences[i] = VK_NULL_HANDLE;
            inUse[i] = false;
            availableSlots.push(i);
        }
    }

    VkFence acquire(VkDevice device) {
        std::lock_guard<std::mutex> lock(mutex);
        if (availableSlots.empty()) {
            return VK_NULL_HANDLE;
        }
        size_t slot = availableSlots.front();
        availableSlots.pop();
        if (fences[slot] == VK_NULL_HANDLE && device != VK_NULL_HANDLE) {
            VkFenceCreateInfo createInfo = {};
            createInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
            if (vkCreateFence(device, &createInfo, nullptr, &fences[slot]) != VK_SUCCESS) {
                return VK_NULL_HANDLE;
            }
        }
        inUse[slot] = true;
        return fences[slot];
    }

    void release(VkFence fence) {
        std::lock_guard<std::mutex> lock(mutex);
        for (size_t i = 0; i < MAX_FENCES; ++i) {
            if (fences[i] == fence) {
                inUse[i] = false;
                availableSlots.push(i);
                return;
            }
        }
    }

    void cleanup(VkDevice device) {
        std::lock_guard<std::mutex> lock(mutex);
        for (size_t i = 0; i < MAX_FENCES; ++i) {
            if (fences[i] != VK_NULL_HANDLE && device != VK_NULL_HANDLE) {
                vkDestroyFence(device, fences[i], nullptr);
            }
            fences[i] = VK_NULL_HANDLE;
            inUse[i] = false;
        }
        while (!availableSlots.empty()) availableSlots.pop();
        for (size_t i = 0; i < MAX_FENCES; ++i) availableSlots.push(i);
    }

    bool waitForFence(VkDevice device, VkFence fence, uint64_t timeoutNs = 1000000000ULL) {
        if (device == VK_NULL_HANDLE || fence == VK_NULL_HANDLE) return false;
        VkResult result = vkWaitForFences(device, 1, &fence, VK_TRUE, timeoutNs);
        return result == VK_SUCCESS;
    }
};
// All FencePool methods are now inline in the header.


// ==================== HistoryBufferPool ====================
struct HistoryBufferPool {
    static constexpr size_t NUM_BUFFERS = 4;
    std::array<std::vector<uint8_t>, NUM_BUFFERS> colorBuffers;
    std::array<VkBuffer, NUM_BUFFERS> transferBuffers{VK_NULL_HANDLE};
    std::array<VkDeviceMemory, NUM_BUFFERS> transferMemory{VK_NULL_HANDLE};
    std::atomic<uint32_t> currentIndex{0};
    std::atomic<uint32_t> historyCount{0};
    int32_t bufferWidth{0};
    int32_t bufferHeight{0};
    bool initialized{false};

    bool initialize(VkDevice device, VkPhysicalDevice physicalDevice, int32_t width, int32_t height) {
        if (initialized && bufferWidth == width && bufferHeight == height) return true;
        if (device == VK_NULL_HANDLE || physicalDevice == VK_NULL_HANDLE) return false;
        if (width <= 0 || height <= 0) return false;
        cleanup(device);

        bufferWidth = width;
        bufferHeight = height;
        currentIndex.store(0, std::memory_order_relaxed);
        historyCount.store(0, std::memory_order_relaxed);

        VkDeviceSize bufferSize = static_cast<VkDeviceSize>(width) * height * 4;

        VkPhysicalDeviceMemoryProperties memProperties;
        vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);

        for (size_t i = 0; i < NUM_BUFFERS; ++i) {
            colorBuffers[i].clear();
            colorBuffers[i].resize(static_cast<size_t>(bufferSize), 0);

            VkBufferCreateInfo bufferInfo = {};
            bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
            bufferInfo.size = bufferSize;
            bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
            bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

            if (vkCreateBuffer(device, &bufferInfo, nullptr, &transferBuffers[i]) != VK_SUCCESS) {
                LOGE("[HistoryBufferPool] Failed to create transfer buffer %zu", i);
                cleanup(device);
                return false;
            }

            VkMemoryRequirements memReq;
            vkGetBufferMemoryRequirements(device, transferBuffers[i], &memReq);

            uint32_t memTypeIndex = 0;
            bool found = false;
            for (uint32_t j = 0; j < memProperties.memoryTypeCount; j++) {
                if ((memReq.memoryTypeBits & (1 << j)) &&
                    (memProperties.memoryTypes[j].propertyFlags &
                     (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT))) {
                    memTypeIndex = j;
                    found = true;
                    break;
                }
            }
            if (!found) {
                LOGE("[HistoryBufferPool] No host-visible memory type found for buffer %zu", i);
                cleanup(device);
                return false;
            }

            VkMemoryAllocateInfo allocInfo = {};
            allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
            allocInfo.allocationSize = memReq.size;
            allocInfo.memoryTypeIndex = memTypeIndex;

            if (vkAllocateMemory(device, &allocInfo, nullptr, &transferMemory[i]) != VK_SUCCESS) {
                LOGE("[HistoryBufferPool] Failed to allocate memory for buffer %zu", i);
                cleanup(device);
                return false;
            }

            if (vkBindBufferMemory(device, transferBuffers[i], transferMemory[i], 0) != VK_SUCCESS) {
                LOGE("[HistoryBufferPool] Failed to bind memory for buffer %zu", i);
                cleanup(device);
                return false;
            }
        }

        initialized = true;
        LOGI("[HistoryBufferPool] Initialized %zu buffers of %llu bytes each",
             NUM_BUFFERS, static_cast<unsigned long long>(bufferSize));
        return true;
    }

    void cleanup(VkDevice device) {
        if (!initialized) return;
        for (size_t i = 0; i < NUM_BUFFERS; ++i) {
            if (transferBuffers[i] != VK_NULL_HANDLE && device != VK_NULL_HANDLE) {
                vkDestroyBuffer(device, transferBuffers[i], nullptr);
                transferBuffers[i] = VK_NULL_HANDLE;
            }
            if (transferMemory[i] != VK_NULL_HANDLE && device != VK_NULL_HANDLE) {
                vkFreeMemory(device, transferMemory[i], nullptr);
                transferMemory[i] = VK_NULL_HANDLE;
            }
            colorBuffers[i].clear();
        }
        bufferWidth = 0;
        bufferHeight = 0;
        currentIndex.store(0, std::memory_order_relaxed);
        historyCount.store(0, std::memory_order_relaxed);
        initialized = false;
    }

    bool copyFrame(VkDevice device, VkCommandBuffer cmd, VkImage srcImage, int32_t width, int32_t height) {
        if (!initialized || width != bufferWidth || height != bufferHeight) return false;
        if (device == VK_NULL_HANDLE || cmd == VK_NULL_HANDLE || srcImage == VK_NULL_HANDLE) return false;

        uint32_t currentIdx = currentIndex.load(std::memory_order_relaxed);
        VkBuffer dstBuffer = transferBuffers[currentIdx];
        if (dstBuffer == VK_NULL_HANDLE) {
            LOGE("[HistoryBufferPool] Transfer buffer %u is null", currentIdx);
            return false;
        }

        VkImageMemoryBarrier barrier = {};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.srcAccessMask = VK_ACCESS_MEMORY_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        barrier.oldLayout = VK_IMAGE_LAYOUT_GENERAL;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = srcImage;
        barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barrier.subresourceRange.baseMipLevel = 0;
        barrier.subresourceRange.levelCount = 1;
        barrier.subresourceRange.baseArrayLayer = 0;
        barrier.subresourceRange.layerCount = 1;

        vkCmdPipelineBarrier(cmd,
            VK_PIPELINE_STAGE_ALL_COMMANDS_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT,
            0,
            0, nullptr,
            0, nullptr,
            1, &barrier);

        VkBufferImageCopy region = {};
        region.bufferOffset = 0;
        region.bufferRowLength = 0;
        region.bufferImageHeight = 0;
        region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        region.imageSubresource.mipLevel = 0;
        region.imageSubresource.baseArrayLayer = 0;
        region.imageSubresource.layerCount = 1;
        region.imageOffset = {0, 0, 0};
        region.imageExtent = {
            static_cast<uint32_t>(width),
            static_cast<uint32_t>(height),
            1
        };

        vkCmdCopyImageToBuffer(cmd, srcImage,
            VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            dstBuffer, 1, &region);

        if (historyCount.load(std::memory_order_relaxed) < NUM_BUFFERS) {
            historyCount.fetch_add(1, std::memory_order_relaxed);
        }
        return true;
    }
};
// HistoryBufferPool::initialize, cleanup, and copyFrame are inline in this header.
// copyFrame no longer updates currentIndex — the caller is responsible for
// advancing the index after mapping and reading the transfer buffer.

// ==================== UICompositeResources ====================
struct UICompositeResources {
    // OpenGL FBO used by compositeUI() in fsr_jni_framegen_core.cpp
    GLuint uiFBO = 0;
    GLuint uiTexture = 0;
    int width = 0;
    int height = 0;
    bool initialized = false;
    // Legacy fields (kept for backward compat with other callers)
    GLuint sceneTexture = 0;
    GLuint outputTexture = 0;
    GLuint tempFbo = 0;

    // Declaration only — definition in fsr_jni_framegen_core.cpp (requires GL headers)
    bool initialize(int w, int h);
    void cleanup();
};
// UICompositeResources::initialize() and cleanup() are defined in
// fsr_jni_framegen_core.cpp because they call OpenGL extension functions
// (glGenFramebuffers / glDeleteFramebuffers) that require GL headers not
// available in every translation unit that includes this header.

// ==================== Global instances (defined in fsr_jni_impl.cpp) ====================
extern FencePool g_fencePool;
extern HistoryBufferPool g_historyBufferPool;
extern UICompositeResources g_uiCompositeResources;
extern std::unique_ptr<LightweightNNPipeline> g_lightweightPipeline;

// ==================== Helper functions (defined in fsr_jni_impl.cpp) ====================
bool createLightweightNNPipelineInternal(LightweightNNPipeline* pipeline, int srcW, int srcH, int dstW, int dstH);
void destroyLightweightNNPipelineInternal(LightweightNNPipeline* pipeline);

// SEH-protected Vulkan function (defined in fsr_jni_shared_image.cpp)
#ifdef _WIN32
#include <windows.h>
VkResult WINAPI protected_vkGetMemoryWin32HandleKHR(VkDevice device, VkInstance instance, VkDeviceMemory memory, HANDLE* pHandle);
#endif

#endif // FSR_JNI_SHARED_GLOBALS_H
