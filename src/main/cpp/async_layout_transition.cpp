#include "async_layout_transition.h"
#include <stdio.h>
#include <string.h>

#define ASYNC_LOG_INFO(fmt, ...) printf("[AsyncLayout] " fmt "\n", ##__VA_ARGS__)
#define ASYNC_LOG_ERROR(fmt, ...) printf("[AsyncLayout ERROR] " fmt "\n", ##__VA_ARGS__)
#define ASYNC_LOG_WARN(fmt, ...) printf("[AsyncLayout WARN] " fmt "\n", ##__VA_ARGS__)
#define ASYNC_LOG_DEBUG(fmt, ...) printf("[AsyncLayout DEBUG] " fmt "\n", ##__VA_ARGS__)

namespace framegen {
namespace zerocopy {

AsyncLayoutTransitionManager* AsyncLayoutTransitionManager::instance_ = nullptr;
std::mutex AsyncLayoutTransitionManager::instanceMutex_;

AsyncLayoutTransitionManager::AsyncLayoutTransitionManager()
    : device_(VK_NULL_HANDLE)
    , transferQueueFamilyIndex_(UINT32_MAX)
    , graphicsQueue_(VK_NULL_HANDLE)
    , transferQueue_(VK_NULL_HANDLE)
    , commandPool_(VK_NULL_HANDLE)
    , shouldStop_(false) {
}

AsyncLayoutTransitionManager::~AsyncLayoutTransitionManager() {
    shouldStop_.store(true);
    queueCondition_.notify_one();

    {
        std::unique_lock<std::mutex> lock(queueMutex_);
        queueCondition_.wait(lock, [this]() {
            return requestQueue_.empty();
        });
    }

    if (workerThread_.joinable()) {
        workerThread_.join();
    }

    {
        std::lock_guard<std::mutex> lock(fencePoolMutex_);
        for (VkFence fence : fencePool_) {
            if (fence != VK_NULL_HANDLE) {
                vkDestroyFence(device_, fence, nullptr);
            }
        }
        fencePool_.clear();
    }

    if (commandPool_ != VK_NULL_HANDLE && device_ != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device_, commandPool_, nullptr);
    }
}

bool AsyncLayoutTransitionManager::Initialize(VkDevice device,
                                               uint32_t transferQueueFamilyIndex,
                                               VkQueue graphicsQueue,
                                               VkQueue transferQueue) {
    if (device == VK_NULL_HANDLE) {
        ASYNC_LOG_ERROR("Invalid device");
        return false;
    }

    device_ = device;
    transferQueueFamilyIndex_ = transferQueueFamilyIndex;
    graphicsQueue_ = graphicsQueue;
    transferQueue_ = transferQueue;

    ASYNC_LOG_INFO("Initializing async layout transition manager");
    ASYNC_LOG_INFO("  Device: %p", device);
    ASYNC_LOG_INFO("  Transfer Queue Family: %d", transferQueueFamilyIndex);
    ASYNC_LOG_INFO("  Graphics Queue: %p", graphicsQueue);
    ASYNC_LOG_INFO("  Transfer Queue: %p", transferQueue);

    if (!CreateCommandPool()) {
        ASYNC_LOG_ERROR("Failed to create command pool");
        return false;
    }

    shouldStop_.store(false);
    workerThread_ = std::thread(&AsyncLayoutTransitionManager::WorkerThread, this);

    ASYNC_LOG_INFO("Async layout transition manager started");
    return true;
}

bool AsyncLayoutTransitionManager::CreateCommandPool() {
    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = transferQueueFamilyIndex_;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;

    VkResult result = vkCreateCommandPool(device_, &poolInfo, nullptr, &commandPool_);
    if (result != VK_SUCCESS) {
        ASYNC_LOG_ERROR("vkCreateCommandPool failed: %d", result);
        return false;
    }

    ASYNC_LOG_DEBUG("Command pool: %p", commandPool_);
    return true;
}

VkCommandBuffer AsyncLayoutTransitionManager::AllocateCommandBuffer() {
    std::lock_guard<std::mutex> lock(commandBufferMutex_);

    if (!availableCommandBuffers_.empty()) {
        VkCommandBuffer buffer = availableCommandBuffers_.back();
        availableCommandBuffers_.pop_back();

        VkResult resetResult = vkResetCommandBuffer(buffer, 0);
        if (resetResult != VK_SUCCESS) {
            ASYNC_LOG_ERROR("vkResetCommandBuffer failed: %d", resetResult);
        }
        return buffer;
    }

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = commandPool_;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer buffer;
    VkResult result = vkAllocateCommandBuffers(device_, &allocInfo, &buffer);
    if (result != VK_SUCCESS) {
        ASYNC_LOG_ERROR("vkAllocateCommandBuffers failed: %d", result);
        return VK_NULL_HANDLE;
    }

    ASYNC_LOG_DEBUG("Allocated buffer: %p", buffer);
    return buffer;
}

void AsyncLayoutTransitionManager::FreeCommandBuffer(VkCommandBuffer buffer) {
    if (buffer == VK_NULL_HANDLE) return;

    std::lock_guard<std::mutex> lock(commandBufferMutex_);
    availableCommandBuffers_.push_back(buffer);
}

bool AsyncLayoutTransitionManager::RequestAsyncLayoutTransition(
    const AsyncLayoutTransitionRequest& request) {
    if (device_ == VK_NULL_HANDLE) {
        ASYNC_LOG_ERROR("Device not initialized");
        return false;
    }

    if (request.image == VK_NULL_HANDLE) {
        ASYNC_LOG_ERROR("Invalid image handle");
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        requestQueue_.push(request);
    }

    queueCondition_.notify_one();
    ASYNC_LOG_DEBUG("Queued transition: %p (%d -> %d)", 
                    request.image, request.oldLayout, request.newLayout);

    return true;
}

void AsyncLayoutTransitionManager::GetLayoutTransitionInfo(
    VkImageLayout layout,
    VkAccessFlags& accessMask,
    VkPipelineStageFlags& stageFlags) {

    switch (layout) {
        case VK_IMAGE_LAYOUT_UNDEFINED:
            accessMask = 0;
            stageFlags = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            break;
        case VK_IMAGE_LAYOUT_GENERAL:
            accessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
            stageFlags = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
            break;
        case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
            accessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            stageFlags = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
            break;
        case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
            accessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            stageFlags = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
            break;
        case VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL:
            accessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
            stageFlags = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
            break;
        case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
            accessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_INPUT_ATTACHMENT_READ_BIT;
            stageFlags = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
            break;
        case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
            accessMask = VK_ACCESS_TRANSFER_READ_BIT;
            stageFlags = VK_PIPELINE_STAGE_TRANSFER_BIT;
            break;
        case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
            accessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            stageFlags = VK_PIPELINE_STAGE_TRANSFER_BIT;
            break;
        case VK_IMAGE_LAYOUT_PREINITIALIZED:
            accessMask = VK_ACCESS_HOST_WRITE_BIT;
            stageFlags = VK_PIPELINE_STAGE_HOST_BIT;
            break;
        case VK_IMAGE_LAYOUT_PRESENT_SRC_KHR:
            accessMask = VK_ACCESS_MEMORY_READ_BIT;
            stageFlags = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
            break;
        default:
            accessMask = 0;
            stageFlags = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            break;
    }
}

bool AsyncLayoutTransitionManager::ValidateLayoutTransition(
    VkImageLayout oldLayout, VkImageLayout newLayout) {
    if (oldLayout == newLayout) {
        return true;
    }

    if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED) {
        return true;
    }

    if (oldLayout == VK_IMAGE_LAYOUT_PREINITIALIZED && 
        newLayout != VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL &&
        newLayout != VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL &&
        newLayout != VK_IMAGE_LAYOUT_GENERAL) {
        ASYNC_LOG_DEBUG("Skipping PREINITIALIZED -> %d", newLayout);
        return true;
    }

    return true;
}

void AsyncLayoutTransitionManager::ImmediateLayoutTransition(
    VkCommandBuffer commandBuffer,
    VkImage image,
    VkImageLayout oldLayout,
    VkImageLayout newLayout,
    VkPipelineStageFlags srcStageMask,
    VkPipelineStageFlags dstStageMask) {

    if (commandBuffer == VK_NULL_HANDLE || image == VK_NULL_HANDLE) {
        return;
    }

    if (!ValidateLayoutTransition(oldLayout, newLayout)) {
        ASYNC_LOG_DEBUG("Invalid transition");
    }

    VkAccessFlags srcAccessMask = 0;
    VkAccessFlags dstAccessMask = 0;
    VkPipelineStageFlags computedSrcStage = srcStageMask;
    VkPipelineStageFlags computedDstStage = dstStageMask;

    GetLayoutTransitionInfo(oldLayout, srcAccessMask, computedSrcStage);
    GetLayoutTransitionInfo(newLayout, dstAccessMask, computedDstStage);

    if (srcStageMask != 0) {
        computedSrcStage = srcStageMask;
    }
    if (dstStageMask != 0) {
        computedDstStage = dstStageMask;
    }

    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = srcAccessMask;
    barrier.dstAccessMask = dstAccessMask;

    vkCmdPipelineBarrier(
        commandBuffer,
        computedSrcStage,
        computedDstStage,
        0,
        0, nullptr,
        0, nullptr,
        1, &barrier
    );

    ASYNC_LOG_DEBUG("Transition complete: %p (%d -> %d)", image, oldLayout, newLayout);
}

void AsyncLayoutTransitionManager::ImmediateBatchLayoutTransition(
    VkCommandBuffer commandBuffer,
    const std::vector<VkImage>& images,
    const std::vector<VkImageLayout>& oldLayouts,
    const std::vector<VkImageLayout>& newLayouts,
    VkPipelineStageFlags srcStageMask,
    VkPipelineStageFlags dstStageMask) {

    if (images.empty() || images.size() != oldLayouts.size() || images.size() != newLayouts.size()) {
        ASYNC_LOG_ERROR("Invalid batch transition parameters");
        return;
    }

    std::vector<VkImageMemoryBarrier> barriers(images.size());

    const size_t imageCount = images.size();
    for (size_t i = 0; i < imageCount; ++i) {
        VkAccessFlags srcAccessMask = 0;
        VkAccessFlags dstAccessMask = 0;
        VkPipelineStageFlags computedSrcStage = srcStageMask;
        VkPipelineStageFlags computedDstStage = dstStageMask;

        GetLayoutTransitionInfo(oldLayouts[i], srcAccessMask, computedSrcStage);
        GetLayoutTransitionInfo(newLayouts[i], dstAccessMask, computedDstStage);

        barriers[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barriers[i].oldLayout = oldLayouts[i];
        barriers[i].newLayout = newLayouts[i];
        barriers[i].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barriers[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barriers[i].image = images[i];
        barriers[i].subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barriers[i].subresourceRange.baseMipLevel = 0;
        barriers[i].subresourceRange.levelCount = 1;
        barriers[i].subresourceRange.baseArrayLayer = 0;
        barriers[i].subresourceRange.layerCount = 1;
        barriers[i].srcAccessMask = srcAccessMask;
        barriers[i].dstAccessMask = dstAccessMask;
    }

    vkCmdPipelineBarrier(
        commandBuffer,
        srcStageMask,
        dstStageMask,
        0,
        0, nullptr,
        0, nullptr,
        static_cast<uint32_t>(barriers.size()),
        barriers.data()
    );

    ASYNC_LOG_DEBUG("Batch transition: %zu images", images.size());
}

void AsyncLayoutTransitionManager::WorkerThread() {
    ASYNC_LOG_INFO("Worker thread started");

    while (!shouldStop_.load()) {
        AsyncLayoutTransitionRequest request;

        {
            std::unique_lock<std::mutex> lock(queueMutex_);
            queueCondition_.wait(lock, [this] {
                return shouldStop_.load() || !requestQueue_.empty();
            });

            if (shouldStop_.load() && requestQueue_.empty()) {
                break;
            }

            if (!requestQueue_.empty()) {
                request = requestQueue_.front();
                requestQueue_.pop();
            } else {
                continue;
            }
        }

        VkCommandBuffer cmdBuffer = AllocateCommandBuffer();
        if (cmdBuffer == VK_NULL_HANDLE) {
            ASYNC_LOG_ERROR("Failed to allocate command buffer");
            continue;
        }

        VkCommandBufferBeginInfo beginInfo = {};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

        VkResult result = vkBeginCommandBuffer(cmdBuffer, &beginInfo);
        if (result != VK_SUCCESS) {
            ASYNC_LOG_ERROR("vkBeginCommandBuffer failed: %d", result);
            FreeCommandBuffer(cmdBuffer);
            continue;
        }

        ImmediateLayoutTransition(
            cmdBuffer,
            request.image,
            request.oldLayout,
            request.newLayout,
            request.srcStageMask,
            request.dstStageMask
        );

        result = vkEndCommandBuffer(cmdBuffer);
        if (result != VK_SUCCESS) {
            ASYNC_LOG_ERROR("vkEndCommandBuffer failed: %d", result);
            FreeCommandBuffer(cmdBuffer);
            continue;
        }

        VkTimelineSemaphoreSubmitInfoKHR timelineInfo = {};
        timelineInfo.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO_KHR;

        VkSubmitInfo submitInfo = {};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.pNext = nullptr;

        std::vector<VkSemaphore> waitSemaphores;
        std::vector<VkPipelineStageFlags> waitStages;
        std::vector<uint64_t> waitValues;

        if (request.waitSemaphore != VK_NULL_HANDLE) {
            waitSemaphores.push_back(request.waitSemaphore);
            waitStages.push_back(VK_PIPELINE_STAGE_TRANSFER_BIT);
            waitValues.push_back(request.waitValue);

            timelineInfo.waitSemaphoreValueCount = static_cast<uint32_t>(waitValues.size());
            timelineInfo.pWaitSemaphoreValues = waitValues.data();
            submitInfo.pNext = &timelineInfo;
        }

        submitInfo.waitSemaphoreCount = static_cast<uint32_t>(waitSemaphores.size());
        submitInfo.pWaitSemaphores = waitSemaphores.data();
        submitInfo.pWaitDstStageMask = waitStages.data();
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &cmdBuffer;

        std::vector<VkSemaphore> signalSemaphores;
        std::vector<uint64_t> signalValues;

        if (request.signalSemaphore != VK_NULL_HANDLE) {
            signalSemaphores.push_back(request.signalSemaphore);
            signalValues.push_back(request.signalValue);

            timelineInfo.signalSemaphoreValueCount = static_cast<uint32_t>(signalValues.size());
            timelineInfo.pSignalSemaphoreValues = signalValues.data();
        }

        submitInfo.signalSemaphoreCount = static_cast<uint32_t>(signalSemaphores.size());
        submitInfo.pSignalSemaphores = signalSemaphores.data();

        VkFence fence = AcquireFence();
        if (fence == VK_NULL_HANDLE) {
            ASYNC_LOG_ERROR("AcquireFence failed");
            FreeCommandBuffer(cmdBuffer);
            continue;
        }

        result = vkQueueSubmit(transferQueue_, 1, &submitInfo, fence);
        if (result != VK_SUCCESS) {
            ASYNC_LOG_ERROR("vkQueueSubmit failed: %d", result);
            vkDestroyFence(device_, fence, nullptr);
            FreeCommandBuffer(cmdBuffer);
            continue;
        }

        result = vkWaitForFences(device_, 1, &fence, VK_TRUE, DEFAULT_FENCE_TIMEOUT_NS);
        if (result == VK_TIMEOUT) {
            ASYNC_LOG_WARN("vkWaitForFences timeout, retrying");
            result = vkWaitForFences(device_, 1, &fence, VK_TRUE, DEFAULT_FENCE_TIMEOUT_NS * 5);
        }
        if (result != VK_SUCCESS) {
            ASYNC_LOG_ERROR("vkWaitForFences failed: %d", result);
        }

        VkResult resetResult = vkResetFences(device_, 1, &fence);
        if (resetResult != VK_SUCCESS) {
            ASYNC_LOG_ERROR("vkResetFences failed: %d, destroying fence instead of recycling", resetResult);
            vkDestroyFence(device_, fence, nullptr);
        } else {
            ReleaseFence(fence);
        }
        FreeCommandBuffer(cmdBuffer);

        if (request.callback) {
            request.callback();
        }

        ASYNC_LOG_DEBUG("Processed image: %p", request.image);
    }

    ASYNC_LOG_INFO("Worker thread stopped");
}

AsyncLayoutTransitionManager* AsyncLayoutTransitionManager::GetInstance() {
    std::lock_guard<std::mutex> lock(instanceMutex_);
    if (!instance_) {
        instance_ = new AsyncLayoutTransitionManager();
    }
    return instance_;
}

VkFence AsyncLayoutTransitionManager::AcquireFence() {
    std::lock_guard<std::mutex> lock(fencePoolMutex_);
    
    if (!fencePool_.empty()) {
        VkFence fence = fencePool_.back();
        fencePool_.pop_back();
        return fence;
    }
    
    VkFence fence = VK_NULL_HANDLE;
    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
    
    VkResult result = vkCreateFence(device_, &fenceInfo, nullptr, &fence);
    if (result != VK_SUCCESS) {
        ASYNC_LOG_ERROR("vkCreateFence failed: %d", result);
        return VK_NULL_HANDLE;
    }
    
    return fence;
}

void AsyncLayoutTransitionManager::ReleaseFence(VkFence fence) {
    if (fence == VK_NULL_HANDLE) return;
    
    std::lock_guard<std::mutex> lock(fencePoolMutex_);
    
    if (fencePool_.size() < MAX_FENCE_POOL_SIZE) {
        fencePool_.push_back(fence);
    } else {
        vkDestroyFence(device_, fence, nullptr);
    }
}

} // namespace zerocopy
} // namespace framegen
