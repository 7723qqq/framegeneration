#pragma once

/**
 * @file gpu_sync_helpers.h
 * @brief GPU sync helpers: fence + timeout, RAII VkFence wrapper (FenceGuard).
 */

#include <vulkan/vulkan.h>
#include <cstdint>

namespace gpu_sync {

constexpr uint64_t kDefaultFenceTimeoutNs = 5ULL * 1000ULL * 1000ULL * 1000ULL; // 5 seconds

inline VkResult WaitFenceWithTimeout(VkDevice device, VkFence fence,
                                     uint64_t timeout_ns = kDefaultFenceTimeoutNs) {
    if (fence == VK_NULL_HANDLE) {
        return VK_SUCCESS;
    }
    return vkWaitForFences(device, 1, &fence, VK_TRUE, timeout_ns);
}

inline VkResult WaitFencesAllWithTimeout(VkDevice device, uint32_t fence_count,
                                         const VkFence* fences,
                                         uint64_t timeout_ns = kDefaultFenceTimeoutNs) {
    if (fence_count == 0 || fences == nullptr) {
        return VK_SUCCESS;
    }
    return vkWaitForFences(device, fence_count, fences, VK_TRUE, timeout_ns);
}

inline VkResult WaitAnyFenceWithTimeout(VkDevice device, uint32_t fence_count,
                                         const VkFence* fences,
                                         uint32_t* out_completed_index,
                                         uint64_t timeout_ns = kDefaultFenceTimeoutNs) {
    if (fence_count == 0 || fences == nullptr || out_completed_index == nullptr) {
        return VK_INCOMPLETE;
    }
    return vkWaitForFences(device, fence_count, fences, VK_FALSE, timeout_ns);
}

class FenceGuard {
public:
    FenceGuard() = default;
    FenceGuard(VkDevice device, VkFenceCreateFlags flags = 0) : device_(device) {
        if (device_ != VK_NULL_HANDLE) {
            VkFenceCreateInfo info = {};
            info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
            info.flags = flags;
            if (vkCreateFence(device_, &info, nullptr, &fence_) != VK_SUCCESS) {
                fence_ = VK_NULL_HANDLE;
            }
        }
    }
    ~FenceGuard() {
        if (device_ != VK_NULL_HANDLE && fence_ != VK_NULL_HANDLE) {
            vkDestroyFence(device_, fence_, nullptr);
        }
    }
    FenceGuard(const FenceGuard&) = delete;
    FenceGuard& operator=(const FenceGuard&) = delete;
    FenceGuard(FenceGuard&& o) noexcept : device_(o.device_), fence_(o.fence_) {
        o.device_ = VK_NULL_HANDLE;
        o.fence_ = VK_NULL_HANDLE;
    }
    FenceGuard& operator=(FenceGuard&& o) noexcept {
        if (this != &o) {
            if (device_ != VK_NULL_HANDLE && fence_ != VK_NULL_HANDLE) {
                vkDestroyFence(device_, fence_, nullptr);
            }
            device_ = o.device_;
            fence_ = o.fence_;
            o.device_ = VK_NULL_HANDLE;
            o.fence_ = VK_NULL_HANDLE;
        }
        return *this;
    }
    VkFence get() const { return fence_; }
    bool valid() const { return fence_ != VK_NULL_HANDLE; }
private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkFence fence_ = VK_NULL_HANDLE;
};

inline VkResult WaitQueueIdleWithTimeout(
    VkDevice device,
    VkQueue queue,
    uint64_t timeout_ns = kDefaultFenceTimeoutNs
) {
    if (device == VK_NULL_HANDLE || queue == VK_NULL_HANDLE) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    VkFenceCreateInfo info = {};
    info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    VkResult result = vkCreateFence(device, &info, nullptr, &fence);
    if (result != VK_SUCCESS) {
        return result;
    }

    result = vkQueueSubmit(queue, 0, nullptr, fence);
    if (result == VK_SUCCESS) {
        result = WaitFenceWithTimeout(device, fence, timeout_ns);
    }
    vkDestroyFence(device, fence, nullptr);
    return result;
}

inline VkResult SubmitAndWait(VkQueue queue, VkDevice device,
                               const VkSubmitInfo& submit_info,
                               VkFence fence,
                               uint64_t timeout_ns = kDefaultFenceTimeoutNs) {
    if (fence == VK_NULL_HANDLE) {
        VkResult res = vkQueueSubmit(queue, 1, &submit_info, VK_NULL_HANDLE);
        if (res != VK_SUCCESS) return res;
        return vkQueueWaitIdle(queue);
    }
    VkResult res = vkQueueSubmit(queue, 1, &submit_info, fence);
    if (res != VK_SUCCESS) return res;
    return vkWaitForFences(device, 1, &fence, VK_TRUE, timeout_ns);
}

} // namespace gpu_sync
