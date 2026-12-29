#pragma once

#include <vulkan/vulkan.h>
#include <mutex>
#include <vector>
#include <deque>
#include <queue>
#include <unordered_set>

class FencePool {
public:
    FencePool() : device_(VK_NULL_HANDLE), maxPoolSize_(32), initialized_(false) {}
    ~FencePool() { Destroy(); }

    static FencePool& Instance() {
        static FencePool instance;
        return instance;
    }

    bool Initialize(VkDevice device, uint32_t initialSize = 32) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (initialized_) {
            return device_ == device;
        }
        
        device_ = device;
        maxPoolSize_ = initialSize * 2;  // 64 max
        
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        
        for (uint32_t i = 0; i < initialSize; ++i) {
            VkFence fence;
            VkResult result = vkCreateFence(device_, &fenceInfo, nullptr, &fence);
            if (result == VK_SUCCESS) {
                availableFences_.push(fence);
            }
        }
        
        initialized_ = true;
        return true;
    }

    void Destroy() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!initialized_) {
            return;
        }
        
        while (!availableFences_.empty()) {
            VkFence fence = availableFences_.front();
            availableFences_.pop();
            vkDestroyFence(device_, fence, nullptr);
        }
        
        for (uint64_t fence : inUseFences_) {
            vkDestroyFence(device_, (VkFence)fence, nullptr);
        }
        inUseFences_.clear();

        // P1-05 Fix: Also destroy pending fences (in-flight at time of destroy)
        for (VkFence fence : pendingFences_) {
            if (fence != VK_NULL_HANDLE) {
                vkDestroyFence(device_, fence, nullptr);
            }
        }
        pendingFences_.clear();

        initialized_ = false;
    }

    VkFence Acquire() {
        std::lock_guard<std::mutex> lock(mutex_);

        // P1-05 Fix: Reclaim pending fences that have been signaled
        ReclaimSignaledFences();

        if (availableFences_.empty()) {
            if (inUseFences_.size() + pendingFences_.size() < maxPoolSize_) {
                VkFenceCreateInfo fenceInfo = {};
                fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
                fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
                
                VkFence fence;
                VkResult result = vkCreateFence(device_, &fenceInfo, nullptr, &fence);
                if (result == VK_SUCCESS) {
                    inUseFences_.insert((uint64_t)fence);
                    return fence;
                }
            }
            return VK_NULL_HANDLE;
        }
        
        VkFence fence = availableFences_.front();
        availableFences_.pop();
        inUseFences_.insert((uint64_t)fence);
        
        vkResetFences(device_, 1, &fence);
        
        return fence;
    }
    
    void Release(VkFence fence) {
        if (fence == VK_NULL_HANDLE) {
            return;
        }
        
        std::lock_guard<std::mutex> lock(mutex_);
        
        uint64_t fenceId = (uint64_t)fence;
        auto it = inUseFences_.find(fenceId);
        if (it != inUseFences_.end()) {
            inUseFences_.erase(it);
            // P1-05 Fix: Check if fence is signaled before returning to pool.
            // If still in-flight, hold in pending list to prevent use-after-submit.
            if (device_ != VK_NULL_HANDLE) {
                VkResult status = vkGetFenceStatus(device_, fence);
                if (status == VK_SUCCESS) {
                    // Fence is signaled — safe to reuse
                    availableFences_.push(fence);
                } else {
                    // Fence still in-flight — defer until signaled
                    pendingFences_.push_back(fence);
                }
            } else {
                availableFences_.push(fence);
            }
        }
    }

    void ReleaseUnsubmitted(VkFence fence) {
        if (fence == VK_NULL_HANDLE) {
            return;
        }

        std::lock_guard<std::mutex> lock(mutex_);
        auto it = inUseFences_.find((uint64_t)fence);
        if (it == inUseFences_.end()) {
            return;
        }
        inUseFences_.erase(it);

        if (device_ != VK_NULL_HANDLE &&
            vkResetFences(device_, 1, &fence) != VK_SUCCESS) {
            vkDestroyFence(device_, fence, nullptr);
            return;
        }
        availableFences_.push(fence);
    }

    bool IsInitialized() const {
        return initialized_;
    }

    size_t GetAvailableCount() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return availableFences_.size();
    }

    size_t GetInUseCount() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return inUseFences_.size();
    }

private:
    FencePool(const FencePool&) = delete;
    FencePool& operator=(const FencePool&) = delete;

    VkDevice device_;
    mutable std::mutex mutex_;
    std::queue<VkFence> availableFences_;
    std::unordered_set<uint64_t> inUseFences_;
    uint32_t maxPoolSize_;
    bool initialized_;
    std::deque<VkFence> pendingFences_; // P1-05: Holds in-flight fences awaiting signal

    // P1-05: Move signaled pending fences back to available pool.
    // Must be called with mutex_ held.
    void ReclaimSignaledFences() {
        if (pendingFences_.empty() || device_ == VK_NULL_HANDLE) return;
        size_t initialSize = pendingFences_.size();
        for (size_t i = 0; i < initialSize; ++i) {
            VkFence f = pendingFences_.front();
            pendingFences_.pop_front();
            if (vkGetFenceStatus(device_, f) == VK_SUCCESS) {
                availableFences_.push(f);
            } else {
                pendingFences_.push_back(f); // Still in-flight
            }
        }
    }
};
