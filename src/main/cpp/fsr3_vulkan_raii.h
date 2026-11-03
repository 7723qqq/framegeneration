#ifndef FSR3_VULKAN_RAII_H
#define FSR3_VULKAN_RAII_H

#include <vulkan/vulkan.h>
#include <vector>
#include <memory>
#include <functional>

namespace fsr3 {
namespace vulkan {

/**
 * RAII wrapper for vkMapMemory / vkUnmapMemory
 * Ensures mapped memory is automatically unmapped when scope ends
 */
class ScopedMappedMemory {
public:
    ScopedMappedMemory() 
        : device_(VK_NULL_HANDLE)
        , memory_(VK_NULL_HANDLE)
        , mappedData_(nullptr)
        , size_(0) {}

    ScopedMappedMemory(VkDevice device, VkDeviceMemory memory, 
                       VkDeviceSize offset, VkDeviceSize size)
        : device_(device)
        , memory_(memory)
        , mappedData_(nullptr)
        , size_(size) {
        if (device_ != VK_NULL_HANDLE && memory_ != VK_NULL_HANDLE && size_ > 0) {
            VkResult result = vkMapMemory(device_, memory_, offset, size_, 0, &mappedData_);
            if (result != VK_SUCCESS) {
                mappedData_ = nullptr;
            }
        }
    }

    ScopedMappedMemory(ScopedMappedMemory&& other) noexcept
        : device_(other.device_)
        , memory_(other.memory_)
        , mappedData_(other.mappedData_)
        , size_(other.size_) {
        other.device_ = VK_NULL_HANDLE;
        other.memory_ = VK_NULL_HANDLE;
        other.mappedData_ = nullptr;
        other.size_ = 0;
    }

    ScopedMappedMemory& operator=(ScopedMappedMemory&& other) noexcept {
        if (this != &other) {
            unmap();
            device_ = other.device_;
            memory_ = other.memory_;
            mappedData_ = other.mappedData_;
            size_ = other.size_;
            other.device_ = VK_NULL_HANDLE;
            other.memory_ = VK_NULL_HANDLE;
            other.mappedData_ = nullptr;
            other.size_ = 0;
        }
        return *this;
    }

    ScopedMappedMemory(const ScopedMappedMemory&) = delete;
    ScopedMappedMemory& operator=(const ScopedMappedMemory&) = delete;

    ~ScopedMappedMemory() {
        unmap();
    }

    void unmap() {
        if (device_ != VK_NULL_HANDLE && memory_ != VK_NULL_HANDLE && mappedData_ != nullptr) {
            vkUnmapMemory(device_, memory_);
            mappedData_ = nullptr;
        }
    }

    explicit operator bool() const {
        return mappedData_ != nullptr;
    }

    void* getData() const {
        return mappedData_;
    }

    VkDeviceSize getSize() const {
        return size_;
    }

    template<typename T>
    T* getDataAs() const {
        return static_cast<T*>(mappedData_);
    }

private:
    VkDevice device_;
    VkDeviceMemory memory_;
    void* mappedData_;
    VkDeviceSize size_;
};

/**
 * RAII wrapper for Vulkan memory allocation and image creation
 */
class VulkanImage {
public:
    VulkanImage() 
        : device_(VK_NULL_HANDLE)
        , physicalDevice_(VK_NULL_HANDLE)
        , image_(VK_NULL_HANDLE)
        , memory_(VK_NULL_HANDLE)
        , view_(VK_NULL_HANDLE)
        , width_(0)
        , height_(0)
        , format_(VK_FORMAT_UNDEFINED) {}

    VulkanImage(VkDevice device, VkPhysicalDevice physicalDevice)
        : device_(device)
        , physicalDevice_(physicalDevice)
        , image_(VK_NULL_HANDLE)
        , memory_(VK_NULL_HANDLE)
        , view_(VK_NULL_HANDLE)
        , width_(0)
        , height_(0)
        , format_(VK_FORMAT_UNDEFINED) {}

    ~VulkanImage() {
        destroy();
    }

    VulkanImage(VulkanImage&& other) noexcept
        : device_(other.device_)
        , physicalDevice_(other.physicalDevice_)
        , image_(other.image_)
        , memory_(other.memory_)
        , view_(other.view_)
        , width_(other.width_)
        , height_(other.height_)
        , format_(other.format_) {
        other.image_ = VK_NULL_HANDLE;
        other.memory_ = VK_NULL_HANDLE;
        other.view_ = VK_NULL_HANDLE;
        other.width_ = 0;
        other.height_ = 0;
    }

    VulkanImage& operator=(VulkanImage&& other) noexcept {
        if (this != &other) {
            destroy();
            device_ = other.device_;
            physicalDevice_ = other.physicalDevice_;
            image_ = other.image_;
            memory_ = other.memory_;
            view_ = other.view_;
            width_ = other.width_;
            height_ = other.height_;
            format_ = other.format_;
            other.image_ = VK_NULL_HANDLE;
            other.memory_ = VK_NULL_HANDLE;
            other.view_ = VK_NULL_HANDLE;
            other.width_ = 0;
            other.height_ = 0;
        }
        return *this;
    }

    VulkanImage(const VulkanImage&) = delete;
    VulkanImage& operator=(const VulkanImage&) = delete;

    bool create(uint32_t width, uint32_t height, VkFormat format,
                VkImageUsageFlags usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                VkImageTiling tiling = VK_IMAGE_TILING_OPTIMAL) {
        if (device_ == VK_NULL_HANDLE) {
            return false;
        }

        VkImageCreateInfo imageInfo = {};
        imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imageInfo.imageType = VK_IMAGE_TYPE_2D;
        imageInfo.extent.width = width;
        imageInfo.extent.height = height;
        imageInfo.extent.depth = 1;
        imageInfo.mipLevels = 1;
        imageInfo.arrayLayers = 1;
        imageInfo.format = format;
        imageInfo.tiling = tiling;
        imageInfo.usage = usage;
        imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        VkResult result = vkCreateImage(device_, &imageInfo, nullptr, &image_);
        if (result != VK_SUCCESS) {
            return false;
        }

        VkMemoryRequirements memRequirements;
        vkGetImageMemoryRequirements(device_, image_, &memRequirements);

        VkMemoryAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = memRequirements.size;
        
        VkPhysicalDeviceMemoryProperties memProperties;
        vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProperties);
        
        uint32_t memoryTypeIndex = UINT32_MAX;
        for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
            if ((memRequirements.memoryTypeBits & (1 << i)) &&
                (memProperties.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)) {
                memoryTypeIndex = i;
                break;
            }
        }

        if (memoryTypeIndex == UINT32_MAX) {
            vkDestroyImage(device_, image_, nullptr);
            image_ = VK_NULL_HANDLE;
            return false;
        }

        allocInfo.memoryTypeIndex = memoryTypeIndex;

        result = vkAllocateMemory(device_, &allocInfo, nullptr, &memory_);
        if (result != VK_SUCCESS) {
            vkDestroyImage(device_, image_, nullptr);
            image_ = VK_NULL_HANDLE;
            return false;
        }

        result = vkBindImageMemory(device_, image_, memory_, 0);
        if (result != VK_SUCCESS) {
            vkFreeMemory(device_, memory_, nullptr);
            vkDestroyImage(device_, image_, nullptr);
            memory_ = VK_NULL_HANDLE;
            image_ = VK_NULL_HANDLE;
            return false;
        }

        width_ = width;
        height_ = height;
        format_ = format;

        return true;
    }

    bool createView(VkImageAspectFlags aspectMask = VK_IMAGE_ASPECT_COLOR_BIT) {
        if (device_ == VK_NULL_HANDLE || image_ == VK_NULL_HANDLE) {
            return false;
        }

        VkImageViewCreateInfo viewInfo = {};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = image_;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = format_;
        viewInfo.subresourceRange.aspectMask = aspectMask;
        viewInfo.subresourceRange.baseMipLevel = 0;
        viewInfo.subresourceRange.levelCount = 1;
        viewInfo.subresourceRange.baseArrayLayer = 0;
        viewInfo.subresourceRange.layerCount = 1;

        VkResult result = vkCreateImageView(device_, &viewInfo, nullptr, &view_);
        return result == VK_SUCCESS;
    }

    void destroy() {
        if (device_ == VK_NULL_HANDLE) {
            return;
        }

        if (view_ != VK_NULL_HANDLE) {
            vkDestroyImageView(device_, view_, nullptr);
            view_ = VK_NULL_HANDLE;
        }

        if (memory_ != VK_NULL_HANDLE) {
            vkFreeMemory(device_, memory_, nullptr);
            memory_ = VK_NULL_HANDLE;
        }

        if (image_ != VK_NULL_HANDLE) {
            vkDestroyImage(device_, image_, nullptr);
            image_ = VK_NULL_HANDLE;
        }

        width_ = 0;
        height_ = 0;
    }

    VkImage getImage() const { return image_; }
    VkDeviceMemory getMemory() const { return memory_; }
    VkImageView getView() const { return view_; }
    uint32_t getWidth() const { return width_; }
    uint32_t getHeight() const { return height_; }
    VkFormat getFormat() const { return format_; }
    bool isValid() const { return image_ != VK_NULL_HANDLE; }

private:
    VkDevice device_;
    VkPhysicalDevice physicalDevice_;
    VkImage image_;
    VkDeviceMemory memory_;
    VkImageView view_;
    uint32_t width_;
    uint32_t height_;
    VkFormat format_;
};

/**
 * RAII wrapper for Vulkan buffer
 */
class VulkanBuffer {
public:
    VulkanBuffer()
        : device_(VK_NULL_HANDLE)
        , buffer_(VK_NULL_HANDLE)
        , memory_(VK_NULL_HANDLE)
        , size_(0) {}

    VulkanBuffer(VkDevice device, VkPhysicalDevice physicalDevice)
        : device_(device)
        , physicalDevice_(physicalDevice)
        , buffer_(VK_NULL_HANDLE)
        , memory_(VK_NULL_HANDLE)
        , size_(0) {}

    ~VulkanBuffer() {
        destroy();
    }

    VulkanBuffer(VulkanBuffer&& other) noexcept
        : device_(other.device_)
        , physicalDevice_(other.physicalDevice_)
        , buffer_(other.buffer_)
        , memory_(other.memory_)
        , size_(other.size_) {
        other.buffer_ = VK_NULL_HANDLE;
        other.memory_ = VK_NULL_HANDLE;
        other.size_ = 0;
    }

    VulkanBuffer& operator=(VulkanBuffer&& other) noexcept {
        if (this != &other) {
            destroy();
            device_ = other.device_;
            physicalDevice_ = other.physicalDevice_;
            buffer_ = other.buffer_;
            memory_ = other.memory_;
            size_ = other.size_;
            other.buffer_ = VK_NULL_HANDLE;
            other.memory_ = VK_NULL_HANDLE;
            other.size_ = 0;
        }
        return *this;
    }

    VulkanBuffer(const VulkanBuffer&) = delete;
    VulkanBuffer& operator=(const VulkanBuffer&) = delete;

    bool create(VkDeviceSize size, VkBufferUsageFlags usage, 
                VkSharingMode sharingMode = VK_SHARING_MODE_EXCLUSIVE,
                uint32_t queueFamilyIndexCount = 0,
                const uint32_t* queueFamilyIndices = nullptr) {
        if (device_ == VK_NULL_HANDLE) {
            return false;
        }

        VkBufferCreateInfo bufferInfo = {};
        bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufferInfo.size = size;
        bufferInfo.usage = usage;
        bufferInfo.sharingMode = sharingMode;
        bufferInfo.queueFamilyIndexCount = queueFamilyIndexCount;
        bufferInfo.pQueueFamilyIndices = queueFamilyIndices;

        VkResult result = vkCreateBuffer(device_, &bufferInfo, nullptr, &buffer_);
        if (result != VK_SUCCESS) {
            return false;
        }

        VkMemoryRequirements memRequirements;
        vkGetBufferMemoryRequirements(device_, buffer_, &memRequirements);

        VkMemoryAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = memRequirements.size;

        VkPhysicalDeviceMemoryProperties memProperties;
        vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProperties);

        uint32_t memoryTypeIndex = UINT32_MAX;
        VkMemoryPropertyFlags desiredFlags = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
            if ((memRequirements.memoryTypeBits & (1 << i)) &&
                (memProperties.memoryTypes[i].propertyFlags & desiredFlags) == desiredFlags) {
                memoryTypeIndex = i;
                break;
            }
        }

        // Fallback: try any host visible memory
        if (memoryTypeIndex == UINT32_MAX) {
            for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
                if ((memRequirements.memoryTypeBits & (1 << i)) &&
                    (memProperties.memoryTypes[i].propertyFlags & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)) {
                    memoryTypeIndex = i;
                    break;
                }
            }
        }

        if (memoryTypeIndex == UINT32_MAX) {
            vkDestroyBuffer(device_, buffer_, nullptr);
            buffer_ = VK_NULL_HANDLE;
            return false;
        }

        allocInfo.memoryTypeIndex = memoryTypeIndex;

        result = vkAllocateMemory(device_, &allocInfo, nullptr, &memory_);
        if (result != VK_SUCCESS) {
            vkDestroyBuffer(device_, buffer_, nullptr);
            buffer_ = VK_NULL_HANDLE;
            return false;
        }

        result = vkBindBufferMemory(device_, buffer_, memory_, 0);
        if (result != VK_SUCCESS) {
            vkFreeMemory(device_, memory_, nullptr);
            vkDestroyBuffer(device_, buffer_, nullptr);
            memory_ = VK_NULL_HANDLE;
            buffer_ = VK_NULL_HANDLE;
            return false;
        }

        size_ = size;
        return true;
    }

    /**
     * Automatically manage mapped memory via RAII
     */
    ScopedMappedMemory mapMemory(VkDeviceSize offset = 0, VkDeviceSize size = VK_WHOLE_SIZE) const {
        if (size == VK_WHOLE_SIZE) {
            size = size_;
        }
        return ScopedMappedMemory(device_, memory_, offset, size);
    }

    void destroy() {
        if (device_ == VK_NULL_HANDLE) {
            return;
        }

        if (memory_ != VK_NULL_HANDLE) {
            vkFreeMemory(device_, memory_, nullptr);
            memory_ = VK_NULL_HANDLE;
        }

        if (buffer_ != VK_NULL_HANDLE) {
            vkDestroyBuffer(device_, buffer_, nullptr);
            buffer_ = VK_NULL_HANDLE;
        }

        size_ = 0;
    }

    VkBuffer getBuffer() const { return buffer_; }
    VkDeviceMemory getMemory() const { return memory_; }
    VkDeviceSize getSize() const { return size_; }
    bool isValid() const { return buffer_ != VK_NULL_HANDLE; }

private:
    VkDevice device_;
    VkPhysicalDevice physicalDevice_;
    VkBuffer buffer_;
    VkDeviceMemory memory_;
    VkDeviceSize size_;
};

/**
 * RAII wrapper for Vulkan command buffer
 */
class ScopedCommandBuffer {
public:
    ScopedCommandBuffer()
        : device_(VK_NULL_HANDLE)
        , commandPool_(VK_NULL_HANDLE)
        , commandBuffer_(VK_NULL_HANDLE) {}

    ScopedCommandBuffer(VkDevice device, VkCommandPool commandPool)
        : device_(device)
        , commandPool_(commandPool)
        , commandBuffer_(VK_NULL_HANDLE) {
        allocate();
    }

    ~ScopedCommandBuffer() {
        release();
    }

    ScopedCommandBuffer(ScopedCommandBuffer&& other) noexcept
        : device_(other.device_)
        , commandPool_(other.commandPool_)
        , commandBuffer_(other.commandBuffer_) {
        other.commandBuffer_ = VK_NULL_HANDLE;
    }

    ScopedCommandBuffer& operator=(ScopedCommandBuffer&& other) noexcept {
        if (this != &other) {
            release();
            device_ = other.device_;
            commandPool_ = other.commandPool_;
            commandBuffer_ = other.commandBuffer_;
            other.commandBuffer_ = VK_NULL_HANDLE;
        }
        return *this;
    }

    ScopedCommandBuffer(const ScopedCommandBuffer&) = delete;
    ScopedCommandBuffer& operator=(const ScopedCommandBuffer&) = delete;

    bool allocate(VkCommandBufferLevel level = VK_COMMAND_BUFFER_LEVEL_PRIMARY) {
        if (device_ == VK_NULL_HANDLE || commandPool_ == VK_NULL_HANDLE) {
            return false;
        }

        VkCommandBufferAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = commandPool_;
        allocInfo.level = level;
        allocInfo.commandBufferCount = 1;

        VkResult result = vkAllocateCommandBuffers(device_, &allocInfo, &commandBuffer_);
        return result == VK_SUCCESS;
    }

    void release() {
        if (device_ != VK_NULL_HANDLE && commandPool_ != VK_NULL_HANDLE && commandBuffer_ != VK_NULL_HANDLE) {
            vkFreeCommandBuffers(device_, commandPool_, 1, &commandBuffer_);
            commandBuffer_ = VK_NULL_HANDLE;
        }
    }

    bool begin(VkCommandBufferUsageFlags flags = 0) {
        if (commandBuffer_ == VK_NULL_HANDLE) {
            return false;
        }

        VkCommandBufferBeginInfo beginInfo = {};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = flags;

        VkResult result = vkBeginCommandBuffer(commandBuffer_, &beginInfo);
        return result == VK_SUCCESS;
    }

    bool end() {
        if (commandBuffer_ == VK_NULL_HANDLE) {
            return false;
        }

        VkResult result = vkEndCommandBuffer(commandBuffer_);
        return result == VK_SUCCESS;
    }

    VkCommandBuffer get() const { return commandBuffer_; }
    VkCommandBuffer operator*() const { return commandBuffer_; }
    bool isValid() const { return commandBuffer_ != VK_NULL_HANDLE; }

private:
    VkDevice device_;
    VkCommandPool commandPool_;
    VkCommandBuffer commandBuffer_;
};

/**
 * RAII wrapper for Vulkan command pool
 */
class CommandPool {
public:
    CommandPool()
        : device_(VK_NULL_HANDLE)
        , commandPool_(VK_NULL_HANDLE) {}

    CommandPool(VkDevice device, uint32_t queueFamilyIndex,
                VkCommandPoolCreateFlags flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT)
        : device_(device)
        , commandPool_(VK_NULL_HANDLE) {
        create(queueFamilyIndex, flags);
    }

    ~CommandPool() {
        destroy();
    }

    CommandPool(CommandPool&& other) noexcept
        : device_(other.device_)
        , commandPool_(other.commandPool_) {
        other.commandPool_ = VK_NULL_HANDLE;
    }

    CommandPool& operator=(CommandPool&& other) noexcept {
        if (this != &other) {
            destroy();
            device_ = other.device_;
            commandPool_ = other.commandPool_;
            other.commandPool_ = VK_NULL_HANDLE;
        }
        return *this;
    }

    CommandPool(const CommandPool&) = delete;
    CommandPool& operator=(const CommandPool&) = delete;

    bool create(uint32_t queueFamilyIndex,
                VkCommandPoolCreateFlags flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT) {
        if (device_ == VK_NULL_HANDLE) {
            return false;
        }

        VkCommandPoolCreateInfo poolInfo = {};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.flags = flags;
        poolInfo.queueFamilyIndex = queueFamilyIndex;

        VkResult result = vkCreateCommandPool(device_, &poolInfo, nullptr, &commandPool_);
        return result == VK_SUCCESS;
    }

    void destroy() {
        if (device_ != VK_NULL_HANDLE && commandPool_ != VK_NULL_HANDLE) {
            vkDestroyCommandPool(device_, commandPool_, nullptr);
            commandPool_ = VK_NULL_HANDLE;
        }
    }

    /**
     * Allocate a single command buffer
     */
    ScopedCommandBuffer allocateCommandBuffer(VkCommandBufferLevel level = VK_COMMAND_BUFFER_LEVEL_PRIMARY) {
        return ScopedCommandBuffer(device_, commandPool_);
    }

    VkCommandPool get() const { return commandPool_; }
    bool isValid() const { return commandPool_ != VK_NULL_HANDLE; }

private:
    VkDevice device_;
    VkCommandPool commandPool_;
};

}  // namespace vulkan
}  // namespace fsr3

#endif  // FSR3_VULKAN_RAII_H
