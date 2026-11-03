#pragma once

#include <vulkan/vulkan.h>
#include <vector>
#include <mutex>
#include <functional>
#include <thread>
#include <condition_variable>
#include <queue>
#include <unordered_map>

namespace framegen {
namespace zerocopy {

struct AsyncLayoutTransitionRequest {
    VkImage image;
    VkImageLayout oldLayout;
    VkImageLayout newLayout;
    VkPipelineStageFlags srcStageMask;
    VkPipelineStageFlags dstStageMask;
    VkSemaphore waitSemaphore;
    uint64_t waitValue;
    VkSemaphore signalSemaphore;
    uint64_t signalValue;
    std::function<void()> callback;
};

class AsyncLayoutTransitionManager {
public:
    AsyncLayoutTransitionManager();
    ~AsyncLayoutTransitionManager();

    bool Initialize(VkDevice device, 
                   uint32_t transferQueueFamilyIndex,
                   VkQueue graphicsQueue,
                   VkQueue transferQueue);

    bool RequestAsyncLayoutTransition(const AsyncLayoutTransitionRequest& request);

    static void ImmediateLayoutTransition(
        VkCommandBuffer commandBuffer,
        VkImage image,
        VkImageLayout oldLayout,
        VkImageLayout newLayout,
        VkPipelineStageFlags srcStageMask = 0,
        VkPipelineStageFlags dstStageMask = 0
    );

    static void ImmediateBatchLayoutTransition(
        VkCommandBuffer commandBuffer,
        const std::vector<VkImage>& images,
        const std::vector<VkImageLayout>& oldLayouts,
        const std::vector<VkImageLayout>& newLayouts,
        VkPipelineStageFlags srcStageMask = 0,
        VkPipelineStageFlags dstStageMask = 0
    );

    static AsyncLayoutTransitionManager* GetInstance();

private:

    static void GetLayoutTransitionInfo(
        VkImageLayout layout,
        VkAccessFlags& accessMask,
        VkPipelineStageFlags& stageFlags
    );

    static bool ValidateLayoutTransition(VkImageLayout oldLayout, VkImageLayout newLayout);

    void WorkerThread();

    bool CreateCommandPool();

    VkCommandBuffer AllocateCommandBuffer();

    void FreeCommandBuffer(VkCommandBuffer buffer);

private:
    VkDevice device_;
    uint32_t transferQueueFamilyIndex_;
    VkQueue graphicsQueue_;
    VkQueue transferQueue_;

    VkCommandPool commandPool_;
    std::vector<VkCommandBuffer> availableCommandBuffers_;
    std::mutex commandBufferMutex_;

    std::vector<VkFence> fencePool_;
    std::mutex fencePoolMutex_;
    
    static constexpr uint64_t DEFAULT_FENCE_TIMEOUT_NS = 1000000000ULL;
    static constexpr size_t MAX_FENCE_POOL_SIZE = 16;

    VkFence AcquireFence();
    void ReleaseFence(VkFence fence);

    std::thread workerThread_;
    std::queue<AsyncLayoutTransitionRequest> requestQueue_;
    std::mutex queueMutex_;
    std::condition_variable queueCondition_;
    std::atomic<bool> shouldStop_{false};

    static AsyncLayoutTransitionManager* instance_;
    static std::mutex instanceMutex_;
};

}
}
