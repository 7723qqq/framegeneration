#pragma once

#include <vulkan/vulkan.h>
#include <utility>
#include <cstdint>
#include <cstring>

namespace vulkan_raii {

class VulkanImageAllocation {
public:
    VulkanImageAllocation() = default;

    VulkanImageAllocation(VkDevice device, const VkImageCreateInfo& createInfo,
                          VkMemoryPropertyFlags memoryFlags,
                          VkPhysicalDevice physDevice = VK_NULL_HANDLE)
        : device_(device), physDevice_(physDevice) {
        if (device_ == VK_NULL_HANDLE) return;

        VkResult res = vkCreateImage(device_, &createInfo, nullptr, &image_);
        if (res != VK_SUCCESS) {
            image_ = VK_NULL_HANDLE;
            return;
        }

        VkMemoryRequirements memReq;
        vkGetImageMemoryRequirements(device_, image_, &memReq);

        if (physDevice_ == VK_NULL_HANDLE) {
            vkDestroyImage(device_, image_, nullptr);
            image_ = VK_NULL_HANDLE;
            return;
        }

        VkPhysicalDeviceMemoryProperties memProps;
        vkGetPhysicalDeviceMemoryProperties(physDevice_, &memProps);

        uint32_t memoryTypeIndex = UINT32_MAX;
        for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
            if ((memReq.memoryTypeBits & (1u << i)) &&
                (memProps.memoryTypes[i].propertyFlags & memoryFlags) == memoryFlags) {
                memoryTypeIndex = i;
                break;
            }
        }

        if (memoryTypeIndex == UINT32_MAX) {
            vkDestroyImage(device_, image_, nullptr);
            image_ = VK_NULL_HANDLE;
            return;
        }

        VkMemoryAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = memReq.size;
        allocInfo.memoryTypeIndex = memoryTypeIndex;

        res = vkAllocateMemory(device_, &allocInfo, nullptr, &memory_);
        if (res != VK_SUCCESS) {
            vkDestroyImage(device_, image_, nullptr);
            image_ = VK_NULL_HANDLE;
            memory_ = VK_NULL_HANDLE;
            return;
        }

        // P0-02 Fix: Check vkBindImageMemory result to comply with Vulkan spec
        VkResult bindResult = vkBindImageMemory(device_, image_, memory_, 0);
        if (bindResult != VK_SUCCESS) {
            vkDestroyImage(device_, image_, nullptr);
            image_ = VK_NULL_HANDLE;
            vkFreeMemory(device_, memory_, nullptr);
            memory_ = VK_NULL_HANDLE;
            return;
        }
    }

    ~VulkanImageAllocation() { Release(); }

    VulkanImageAllocation(const VulkanImageAllocation&) = delete;
    VulkanImageAllocation& operator=(const VulkanImageAllocation&) = delete;

    VulkanImageAllocation(VulkanImageAllocation&& other) noexcept
        : device_(other.device_),
          image_(other.image_),
          memory_(other.memory_),
          physDevice_(other.physDevice_) {
        other.device_ = VK_NULL_HANDLE;
        other.image_ = VK_NULL_HANDLE;
        other.memory_ = VK_NULL_HANDLE;
        other.physDevice_ = VK_NULL_HANDLE;
    }

    VulkanImageAllocation& operator=(VulkanImageAllocation&& other) noexcept {
        if (this != &other) {
            Release();
            device_ = other.device_;
            image_ = other.image_;
            memory_ = other.memory_;
            physDevice_ = other.physDevice_;
            other.device_ = VK_NULL_HANDLE;
            other.image_ = VK_NULL_HANDLE;
            other.memory_ = VK_NULL_HANDLE;
            other.physDevice_ = VK_NULL_HANDLE;
        }
        return *this;
    }

    void SetPhysicalDevice(VkPhysicalDevice physDevice) {
        physDevice_ = physDevice;
    }

    VkImage image() const { return image_; }
    VkDeviceMemory memory() const { return memory_; }
    bool valid() const { return image_ != VK_NULL_HANDLE && memory_ != VK_NULL_HANDLE; }

    void Release() {
        if (device_ != VK_NULL_HANDLE) {
            if (image_ != VK_NULL_HANDLE) {
                vkDestroyImage(device_, image_, nullptr);
                image_ = VK_NULL_HANDLE;
            }
            if (memory_ != VK_NULL_HANDLE) {
                vkFreeMemory(device_, memory_, nullptr);
                memory_ = VK_NULL_HANDLE;
            }
        }
    }

private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physDevice_ = VK_NULL_HANDLE;
    VkImage image_ = VK_NULL_HANDLE;
    VkDeviceMemory memory_ = VK_NULL_HANDLE;
};

class VulkanBufferAllocation {
public:
    VulkanBufferAllocation() = default;

    VulkanBufferAllocation(VkDevice device, VkDeviceSize size, VkBufferUsageFlags usage,
                           VkMemoryPropertyFlags memoryFlags,
                           VkPhysicalDevice physDevice = VK_NULL_HANDLE)
        : device_(device), physDevice_(physDevice) {
        if (device_ == VK_NULL_HANDLE) return;

        VkBufferCreateInfo bufferInfo = {};
        bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufferInfo.size = size;
        bufferInfo.usage = usage;
        bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        VkResult res = vkCreateBuffer(device_, &bufferInfo, nullptr, &buffer_);
        if (res != VK_SUCCESS) {
            buffer_ = VK_NULL_HANDLE;
            return;
        }

        VkMemoryRequirements memReq;
        vkGetBufferMemoryRequirements(device_, buffer_, &memReq);

        if (physDevice_ == VK_NULL_HANDLE) {
            vkDestroyBuffer(device_, buffer_, nullptr);
            buffer_ = VK_NULL_HANDLE;
            return;
        }

        VkPhysicalDeviceMemoryProperties memProps;
        vkGetPhysicalDeviceMemoryProperties(physDevice_, &memProps);

        uint32_t memoryTypeIndex = UINT32_MAX;
        for (uint32_t i = 0; i < memProps.memoryTypeCount; i++) {
            if ((memReq.memoryTypeBits & (1u << i)) &&
                (memProps.memoryTypes[i].propertyFlags & memoryFlags) == memoryFlags) {
                memoryTypeIndex = i;
                break;
            }
        }

        if (memoryTypeIndex == UINT32_MAX) {
            vkDestroyBuffer(device_, buffer_, nullptr);
            buffer_ = VK_NULL_HANDLE;
            return;
        }

        VkMemoryAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = memReq.size;
        allocInfo.memoryTypeIndex = memoryTypeIndex;

        res = vkAllocateMemory(device_, &allocInfo, nullptr, &memory_);
        if (res != VK_SUCCESS) {
            vkDestroyBuffer(device_, buffer_, nullptr);
            buffer_ = VK_NULL_HANDLE;
            memory_ = VK_NULL_HANDLE;
            return;
        }

        VkResult bindResult = vkBindBufferMemory(device_, buffer_, memory_, 0);
        if (bindResult != VK_SUCCESS) {
            vkDestroyBuffer(device_, buffer_, nullptr);
            vkFreeMemory(device_, memory_, nullptr);
            buffer_ = VK_NULL_HANDLE;
            memory_ = VK_NULL_HANDLE;
        }
    }

    ~VulkanBufferAllocation() { Release(); }

    VulkanBufferAllocation(const VulkanBufferAllocation&) = delete;
    VulkanBufferAllocation& operator=(const VulkanBufferAllocation&) = delete;

    VulkanBufferAllocation(VulkanBufferAllocation&& other) noexcept
        : device_(other.device_),
          buffer_(other.buffer_),
          memory_(other.memory_),
          physDevice_(other.physDevice_) {
        other.device_ = VK_NULL_HANDLE;
        other.buffer_ = VK_NULL_HANDLE;
        other.memory_ = VK_NULL_HANDLE;
        other.physDevice_ = VK_NULL_HANDLE;
    }

    VulkanBufferAllocation& operator=(VulkanBufferAllocation&& other) noexcept {
        if (this != &other) {
            Release();
            device_ = other.device_;
            buffer_ = other.buffer_;
            memory_ = other.memory_;
            physDevice_ = other.physDevice_;
            other.device_ = VK_NULL_HANDLE;
            other.buffer_ = VK_NULL_HANDLE;
            other.memory_ = VK_NULL_HANDLE;
            other.physDevice_ = VK_NULL_HANDLE;
        }
        return *this;
    }

    VkBuffer buffer() const { return buffer_; }
    VkDeviceMemory memory() const { return memory_; }
    bool valid() const { return buffer_ != VK_NULL_HANDLE && memory_ != VK_NULL_HANDLE; }

    void Release() {
        if (device_ != VK_NULL_HANDLE) {
            if (buffer_ != VK_NULL_HANDLE) {
                vkDestroyBuffer(device_, buffer_, nullptr);
                buffer_ = VK_NULL_HANDLE;
            }
            if (memory_ != VK_NULL_HANDLE) {
                vkFreeMemory(device_, memory_, nullptr);
                memory_ = VK_NULL_HANDLE;
            }
        }
    }

private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkPhysicalDevice physDevice_ = VK_NULL_HANDLE;
    VkBuffer buffer_ = VK_NULL_HANDLE;
    VkDeviceMemory memory_ = VK_NULL_HANDLE;
};

class VulkanFence {
public:
    VulkanFence() = default;
    explicit VulkanFence(VkDevice device, VkFenceCreateFlags flags = 0) : device_(device) {
        if (device_ == VK_NULL_HANDLE) return;
        VkFenceCreateInfo info = {};
        info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        info.flags = flags;
        if (vkCreateFence(device_, &info, nullptr, &fence_) != VK_SUCCESS) {
            fence_ = VK_NULL_HANDLE;
        }
    }
    ~VulkanFence() {
        if (device_ != VK_NULL_HANDLE && fence_ != VK_NULL_HANDLE) {
            vkDestroyFence(device_, fence_, nullptr);
        }
    }
    VulkanFence(const VulkanFence&) = delete;
    VulkanFence& operator=(const VulkanFence&) = delete;
    VulkanFence(VulkanFence&& other) noexcept : device_(other.device_), fence_(other.fence_) {
        other.device_ = VK_NULL_HANDLE;
        other.fence_ = VK_NULL_HANDLE;
    }
    VulkanFence& operator=(VulkanFence&& other) noexcept {
        if (this != &other) {
            if (device_ != VK_NULL_HANDLE && fence_ != VK_NULL_HANDLE) {
                vkDestroyFence(device_, fence_, nullptr);
            }
            device_ = other.device_;
            fence_ = other.fence_;
            other.device_ = VK_NULL_HANDLE;
            other.fence_ = VK_NULL_HANDLE;
        }
        return *this;
    }
    VkFence get() const { return fence_; }
    bool valid() const { return fence_ != VK_NULL_HANDLE; }
private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkFence fence_ = VK_NULL_HANDLE;
};

} // namespace vulkan_raii