#include "fsr3_memory_pool.h"
#include "fsr3_logging.h"
#include <cstring>
#include <algorithm>
#include <iostream>

namespace FSR3 {

constexpr VkDeviceSize BUFFER_ALIGNMENT = 256;
constexpr uint32_t INVALID_MEMORY_TYPE = UINT32_MAX;
constexpr uint64_t BUFFER_RELEASE_DELAY = 3;
constexpr size_t MAX_BUFFER_CACHE_SIZE = 64;
constexpr VkDeviceSize MAX_BUFFER_SIZE = 256 * 1024 * 1024;

BufferPool::BufferPool(VkDevice device, uint32_t memoryTypeIndex, VkBufferUsageFlags usage)
    : device_(device), memoryTypeIndex_(memoryTypeIndex), usage_(usage) {
}

BufferPool::~BufferPool() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (auto& info : buffers_) {
        if (info->buffer != VK_NULL_HANDLE) {
            vkDestroyBuffer(device_, info->buffer, nullptr);
        }
        if (info->memory != VK_NULL_HANDLE) {
            vkFreeMemory(device_, info->memory, nullptr);
        }
    }
    buffers_.clear();
}

BufferPool::BufferInfo* BufferPool::AcquireBuffer(VkDeviceSize minSize) {
    std::lock_guard<std::mutex> lock(mutex_);

    if (minSize > UINT64_MAX - BUFFER_ALIGNMENT) {
        LOG_ERROR("Buffer size overflow: size=%llu", static_cast<unsigned long long>(minSize));
        return nullptr;
    }
    VkDeviceSize alignedSize = (minSize + BUFFER_ALIGNMENT - 1) & ~(BUFFER_ALIGNMENT - 1);

    if (alignedSize == 0 || alignedSize > MAX_BUFFER_SIZE) {
        LOG_ERROR("Invalid buffer size: alignedSize=%llu", static_cast<unsigned long long>(alignedSize));
        return nullptr;
    }

    BufferInfo* found = nullptr;

    auto it = availableBuffersBySize_.lower_bound(alignedSize);
    if (it != availableBuffersBySize_.end()) {
        found = it->second;
        availableBuffersBySize_.erase(it);
        stats_.cacheHits++;
    } else {
        stats_.cacheMisses++;
    }

    if (found) {
        found->inUse = true;
        found->lastUsedFrame = 0;
        return found;
    }

    BufferInfo* newBuffer = CreateBuffer(alignedSize);
    if (newBuffer) {
        newBuffer->inUse = true;
        buffers_.emplace_back(newBuffer);
        stats_.allocations++;

        if (buffers_.size() > MAX_BUFFER_CACHE_SIZE) {
            cleanupUnusedLocked(0, 1);
        }
    }

    return newBuffer;
}

void BufferPool::ReleaseBuffer(BufferInfo* buffer) {
    if (!buffer) return;

    std::lock_guard<std::mutex> lock(mutex_);
    buffer->inUse = false;
    availableBuffersBySize_.emplace(buffer->size, buffer);
}

void BufferPool::CleanupUnused(uint64_t currentFrame, uint64_t maxAge) {
    std::lock_guard<std::mutex> lock(mutex_);
    cleanupUnusedLocked(currentFrame, maxAge);
}

void BufferPool::cleanupUnusedLocked(uint64_t currentFrame, uint64_t maxAge) {
    buffers_.erase(
        std::remove_if(buffers_.begin(), buffers_.end(),
            [&](const std::unique_ptr<BufferInfo>& info) {
                if (!info->inUse && (currentFrame - info->lastUsedFrame) > maxAge) {
                    LOG_DEBUG("Cleaning up unused buffer: size=%zu, age=%llu",
                             info->size, currentFrame - info->lastUsedFrame);
                    vkDestroyBuffer(device_, info->buffer, nullptr);
                    vkFreeMemory(device_, info->memory, nullptr);
                    return true;
                }
                return false;
            }),
        buffers_.end()
    );

    availableBuffersBySize_.clear();
    for (auto& info : buffers_) {
        if (!info->inUse) {
            availableBuffersBySize_.emplace(info->size, info.get());
        }
    }
}

BufferPool::Stats BufferPool::GetStats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    Stats stats = {};
    stats.totalBuffers = buffers_.size();
    stats.availableBuffers = availableBuffersBySize_.size();
    stats.cacheHits = stats_.cacheHits;
    stats.cacheMisses = stats_.cacheMisses;
    stats.allocations = stats_.allocations;

    for (const auto& info : buffers_) {
        if (info->inUse) {
            stats.inUseBuffers++;
        }
        stats.totalMemory += info->size;
    }

    return stats;
}

VkDeviceMemory BufferPool::AllocateMemory(VkDeviceSize size) {
    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = size;
    allocInfo.memoryTypeIndex = memoryTypeIndex_;

    VkDeviceMemory memory;
    if (vkAllocateMemory(device_, &allocInfo, nullptr, &memory) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }
    return memory;
}

BufferPool::BufferInfo* BufferPool::CreateBuffer(VkDeviceSize size) {
    if (size > UINT64_MAX - BUFFER_ALIGNMENT) {
        LOG_ERROR("Buffer size overflow: size=%llu", static_cast<unsigned long long>(size));
        return nullptr;
    }
    size = (size + BUFFER_ALIGNMENT - 1) & ~(BUFFER_ALIGNMENT - 1);

    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = size;
    bufferInfo.usage = usage_;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkBuffer buffer;
    VkResult result = vkCreateBuffer(device_, &bufferInfo, nullptr, &buffer);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to create buffer: size=%zu, usage=%u, error=%d", 
                 size, usage_, result);
        return nullptr;
    }

    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(device_, buffer, &memRequirements);

    VkDeviceMemory memory = AllocateMemory(memRequirements.size);
    if (memory == VK_NULL_HANDLE) {
        LOG_ERROR("Failed to allocate buffer memory: size=%zu", memRequirements.size);
        vkDestroyBuffer(device_, buffer, nullptr);
        return nullptr;
    }

    result = vkBindBufferMemory(device_, buffer, memory, 0);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to bind buffer memory: size=%zu, error=%d", size, result);
        vkDestroyBuffer(device_, buffer, nullptr);
        vkFreeMemory(device_, memory, nullptr);
        return nullptr;
    }

    auto info = std::make_unique<BufferInfo>();
    info->buffer = buffer;
    info->memory = memory;
    info->size = size;
    info->lastUsedFrame = 0;
    info->inUse = false;

    BufferInfo* rawPtr = info.get();
    buffers_.push_back(std::move(info));

    LOG_DEBUG("Created new buffer: size=%zu MB, usage=%u", 
             size / (1024 * 1024), usage_);

    return rawPtr;
}

StagingBufferPool::StagingBufferPool(VkDevice device) : device_(device) {
}

StagingBufferPool::~StagingBufferPool() {
    std::lock_guard<std::mutex> lock(mutex_);

    for (auto& buf : buffers_) {
        if (buf->buffer != VK_NULL_HANDLE) {
            vkDestroyBuffer(device_, buf->buffer, nullptr);
        }
        if (buf->memory != VK_NULL_HANDLE) {
            vkFreeMemory(device_, buf->memory, nullptr);
        }
    }
    buffers_.clear();
}

bool StagingBufferPool::Initialize(VkPhysicalDevice physicalDevice) {
    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((memProperties.memoryTypes[i].propertyFlags & 
             (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) ==
            (VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT)) {
            memoryTypeIndex_ = i;
            break;
        }
    }

    if (memoryTypeIndex_ == INVALID_MEMORY_TYPE) {
        LOG_ERROR("Failed to find suitable memory type for staging buffer (requires HOST_VISIBLE | HOST_COHERENT)");
        return false;
    }

    LOG_INFO("Staging buffer pool initialized: memoryTypeIndex=%u", memoryTypeIndex_);
    return true;
}

VkBuffer StagingBufferPool::AcquireStagingBuffer(VkDeviceSize size, VkDeviceMemory* outMemory) {
    if (!outMemory) {
        LOG_ERROR("Null output memory pointer");
        return VK_NULL_HANDLE;
    }

    std::lock_guard<std::mutex> lock(mutex_);

    size = std::max(size, minBufferSize_);
    if (size > UINT64_MAX - BUFFER_ALIGNMENT) {
        LOG_ERROR("Staging buffer size overflow: size=%llu", static_cast<unsigned long long>(size));
        return VK_NULL_HANDLE;
    }
    VkDeviceSize alignedSize = (size + BUFFER_ALIGNMENT - 1) & ~(BUFFER_ALIGNMENT - 1);

    if (alignedSize == 0 || alignedSize > MAX_BUFFER_SIZE) {
        LOG_ERROR("Invalid staging buffer size: alignedSize=%llu", static_cast<unsigned long long>(alignedSize));
        return VK_NULL_HANDLE;
    }

    StagingBuffer* found = nullptr;

    auto it = availableBuffersBySize_.lower_bound(alignedSize);
    if (it != availableBuffersBySize_.end()) {
        found = it->second;
        availableBuffersBySize_.erase(it);
        stats_.cacheHits++;
    } else {
        stats_.cacheMisses++;
    }

    if (found) {
        found->inUse = true;
        found->releaseFrame = UINT64_MAX;
        *outMemory = found->memory;
        LOG_DEBUG("Reused staging buffer: size=%zu MB", found->size / (1024 * 1024));
        return found->buffer;
    }

    VkBufferCreateInfo bufferInfo = {};
    bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bufferInfo.size = alignedSize;
    bufferInfo.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
    bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VkBuffer buffer;
    VkResult result = vkCreateBuffer(device_, &bufferInfo, nullptr, &buffer);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to create staging buffer: size=%zu, error=%d", alignedSize, result);
        return VK_NULL_HANDLE;
    }

    VkMemoryRequirements memRequirements;
    vkGetBufferMemoryRequirements(device_, buffer, &memRequirements);

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex_;

    VkDeviceMemory memory;
    result = vkAllocateMemory(device_, &allocInfo, nullptr, &memory);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to allocate staging buffer memory: size=%zu, error=%d",
                 memRequirements.size, result);
        vkDestroyBuffer(device_, buffer, nullptr);
        return VK_NULL_HANDLE;
    }

    result = vkBindBufferMemory(device_, buffer, memory, 0);
    if (result != VK_SUCCESS) {
        LOG_ERROR("Failed to bind staging buffer memory: size=%zu, error=%d", alignedSize, result);
        vkDestroyBuffer(device_, buffer, nullptr);
        vkFreeMemory(device_, memory, nullptr);
        return VK_NULL_HANDLE;
    }

    auto newBuf = std::make_unique<StagingBuffer>();
    newBuf->buffer = buffer;
    newBuf->memory = memory;
    newBuf->size = alignedSize;
    newBuf->inUse = true;
    newBuf->releaseFrame = UINT64_MAX;

    *outMemory = memory;
    buffers_.push_back(std::move(newBuf));
    bufferLookup_[buffer] = buffers_.size() - 1;
    stats_.allocations++;

    LOG_DEBUG("Created new staging buffer: size=%zu MB", alignedSize / (1024 * 1024));

    return buffer;
}

void StagingBufferPool::ReleaseStagingBuffer(VkBuffer buffer) {
    std::lock_guard<std::mutex> lock(mutex_);

    auto it = bufferLookup_.find(buffer);
    if (it != bufferLookup_.end() && it->second < buffers_.size()) {
        auto& buf = buffers_[it->second];
        if (buf->inUse) {
            buf->inUse = false;
            buf->releaseFrame = currentFrame_ + BUFFER_RELEASE_DELAY;
        }
    }
}

void StagingBufferPool::UpdateFrame(uint64_t frameNumber) {
    std::lock_guard<std::mutex> lock(mutex_);
    currentFrame_ = frameNumber;

    std::vector<VkBuffer> destroyedBuffers;
    buffers_.erase(
        std::remove_if(buffers_.begin(), buffers_.end(),
            [&](const std::unique_ptr<StagingBuffer>& buf) {
                if (!buf->inUse && buf->releaseFrame <= currentFrame_) {
                    destroyedBuffers.push_back(buf->buffer);
                    vkDestroyBuffer(device_, buf->buffer, nullptr);
                    vkFreeMemory(device_, buf->memory, nullptr);
                    LOG_DEBUG("Destroyed staging buffer of size %zu MB", buf->size / (1024 * 1024));
                    return true;
                }
                return false;
            }),
        buffers_.end()
    );

    for (VkBuffer buf : destroyedBuffers) {
        bufferLookup_.erase(buf);
    }

    availableBuffersBySize_.clear();
    for (size_t i = 0; i < buffers_.size(); ++i) {
        if (!buffers_[i]->inUse) {
            availableBuffersBySize_.emplace(buffers_[i]->size, buffers_[i].get());
            bufferLookup_[buffers_[i]->buffer] = i;
        }
    }
}

StagingBufferPool::Stats StagingBufferPool::GetStats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    Stats stats = {};
    stats.totalBuffers = buffers_.size();
    stats.inUseBuffers = 0;
    for (const auto& buf : buffers_) {
        if (buf->inUse) stats.inUseBuffers++;
    }
    stats.cacheHits = stats_.cacheHits;
    stats.cacheMisses = stats_.cacheMisses;
    stats.allocations = stats_.allocations;
    return stats;
}

void StagingBufferPool::Cleanup() {
    std::lock_guard<std::mutex> lock(mutex_);

    for (auto& buf : buffers_) {
        if (buf->buffer != VK_NULL_HANDLE) {
            vkDestroyBuffer(device_, buf->buffer, nullptr);
        }
        if (buf->memory != VK_NULL_HANDLE) {
            vkFreeMemory(device_, buf->memory, nullptr);
        }
    }
    buffers_.clear();
}

CommandBufferPool::CommandBufferPool(VkDevice device, uint32_t queueFamilyIndex)
    : device_(device), commandPool_(VK_NULL_HANDLE), queueFamilyIndex_(queueFamilyIndex) {
}

CommandBufferPool::~CommandBufferPool() {
    if (commandPool_ != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device_, commandPool_, nullptr);
    }
}

bool CommandBufferPool::Initialize(uint32_t bufferCount) {
    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.queueFamilyIndex = queueFamilyIndex_;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;

    if (vkCreateCommandPool(device_, &poolInfo, nullptr, &commandPool_) != VK_SUCCESS) {
        LOG_ERROR("Failed to create command pool");
        return false;
    }

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = commandPool_;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = bufferCount;

    availableBuffers_.resize(bufferCount);
    if (vkAllocateCommandBuffers(device_, &allocInfo, availableBuffers_.data()) != VK_SUCCESS) {
        LOG_ERROR("Failed to allocate command buffers");
        return false;
    }

    return true;
}

VkCommandBuffer CommandBufferPool::AcquireCommandBuffer() {
    std::lock_guard<std::mutex> lock(mutex_);

    if (availableBuffers_.empty()) {
        VkCommandBufferAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = commandPool_;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = 4;

        VkCommandBuffer newBuffers[4];
        if (vkAllocateCommandBuffers(device_, &allocInfo, newBuffers) == VK_SUCCESS) {
            for (int i = 1; i < 4; i++) {
                availableBuffers_.push_back(newBuffers[i]);
            }
            inUseBuffers_.push_back(newBuffers[0]);
            return newBuffers[0];
        }
        return VK_NULL_HANDLE;
    }

    VkCommandBuffer cmd = availableBuffers_.back();
    availableBuffers_.pop_back();
    inUseBuffers_.push_back(cmd);

    VkResult resetResult = vkResetCommandBuffer(cmd, 0);
    if (resetResult != VK_SUCCESS) {
        std::cerr << "[MemoryPool] vkResetCommandBuffer : " << resetResult << std::endl;
    }

    return cmd;
}

void CommandBufferPool::SubmitAndRelease(VkCommandBuffer cmdBuffer, VkQueue queue, VkFence fence) {
    if (cmdBuffer == VK_NULL_HANDLE) return;

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmdBuffer;

    VkResult result = vkQueueSubmit(queue, 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        std::cerr << "[CommandBufferPool] vkQueueSubmit : " << result << std::endl;
    }

    std::lock_guard<std::mutex> lock(mutex_);

    auto it = std::find(inUseBuffers_.begin(), inUseBuffers_.end(), cmdBuffer);
    if (it != inUseBuffers_.end()) {
        inUseBuffers_.erase(it);
    }

    availableBuffers_.push_back(cmdBuffer);
}

void CommandBufferPool::ResetPool() {
    std::lock_guard<std::mutex> lock(mutex_);

    for (auto cmd : inUseBuffers_) {
        availableBuffers_.push_back(cmd);
    }
    inUseBuffers_.clear();

    vkResetCommandPool(device_, commandPool_, 0);
}

MemoryPoolManager& MemoryPoolManager::GetInstance() {
    static MemoryPoolManager instance;
    return instance;
}

bool MemoryPoolManager::Initialize(VkDevice device, VkPhysicalDevice physicalDevice) {
    device_ = device;

    stagingPool_ = std::make_unique<StagingBufferPool>(device);
    if (!stagingPool_->Initialize(physicalDevice)) {
        return false;
    }

    uint32_t queueFamilyIndex = 0;

    commandPool_ = std::make_unique<CommandBufferPool>(device, queueFamilyIndex);
    if (!commandPool_->Initialize(16)) {
        return false;
    }

    LOG_INFO("Memory pool manager initialized successfully");
    return true;
}

void MemoryPoolManager::UpdateFrame(uint64_t frameNumber) {
    if (stagingPool_) {
        stagingPool_->UpdateFrame(frameNumber);
    }
}

void MemoryPoolManager::Cleanup() {
    if (stagingPool_) {
        stagingPool_->Cleanup();
    }
    stagingPool_.reset();
    commandPool_.reset();
}

}
