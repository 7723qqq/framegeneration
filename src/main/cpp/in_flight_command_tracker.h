#pragma once

#include <vulkan/vulkan.h>
#include <unordered_map>
#include <vector>

namespace framegen {
namespace zerocopy {

class InFlightCommandTracker {
public:
    bool Track(VkCommandBuffer command, VkFence fence) {
        if (command == VK_NULL_HANDLE || fence == VK_NULL_HANDLE) {
            return false;
        }
        return pending_.emplace(command, fence).second;
    }

    VkFence Remove(VkCommandBuffer command) {
        auto it = pending_.find(command);
        if (it == pending_.end()) {
            return VK_NULL_HANDLE;
        }
        VkFence fence = it->second;
        pending_.erase(it);
        return fence;
    }

    template <typename StatusProvider, typename Recycler>
    VkResult Reclaim(StatusProvider&& status, Recycler&& recycle) {
        for (auto it = pending_.begin(); it != pending_.end();) {
            VkResult result = status(it->second);
            if (result == VK_NOT_READY) {
                ++it;
                continue;
            }
            if (result != VK_SUCCESS) {
                return result;
            }
            recycle(it->first, it->second);
            it = pending_.erase(it);
        }
        return VK_SUCCESS;
    }

    template <typename Recycler>
    void Drain(Recycler&& recycle) {
        for (const auto& entry : pending_) {
            recycle(entry.first, entry.second);
        }
        pending_.clear();
    }

    void CopyFencesTo(std::vector<VkFence>& fences) const {
        fences.clear();
        for (const auto& entry : pending_) {
            fences.push_back(entry.second);
        }
    }

    size_t Count() const { return pending_.size(); }
    bool Contains(VkCommandBuffer command) const { return pending_.find(command) != pending_.end(); }

private:
    std::unordered_map<VkCommandBuffer, VkFence> pending_;
};

} // namespace zerocopy
} // namespace framegen
