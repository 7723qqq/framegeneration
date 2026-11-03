#include "render_target_manager.h"
#include "fsr3_logging.h"
#include <algorithm>

namespace framegen {
namespace render {

bool RenderTargetManager::Initialize(VkDevice device, VkPhysicalDevice physicalDevice, const RenderTargetPoolConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (initialized_) {
        LOG_WARNING("RenderTargetManager already initialized");
        return true;
    }
    
    device_ = device;
    physicalDevice_ = physicalDevice;
    config_ = config;

    pool_.reserve(config_.initialCapacity);
    
    LOG_INFO("=== RenderTargetManager Initialized ===");
    LOG_INFO("  Initial Capacity: %u", config_.initialCapacity);
    LOG_INFO("  Max Capacity: %u", config_.maxCapacity);
    LOG_INFO("  Recycle Delay: %llu frames", config_.recycleDelayFrames);
    LOG_INFO("  Auto Recycle: %s", config_.enableAutoRecycle ? "enabled" : "disabled");
    
    initialized_ = true;
    return true;
}

void RenderTargetManager::Destroy() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!initialized_) return;
    
    LOG_INFO("Destroying RenderTargetManager...");

    for (auto& pair : targets_) {
        size_t memUsage = CalculateMemoryUsage(pair.second.desc);
        DestroyRenderTargetResources(pair.second);
        stats_.totalMemoryBytes -= memUsage;
        stats_.activeMemoryBytes -= memUsage;
    }
    targets_.clear();
    stats_.totalTargets = 0;
    stats_.activeTargets = 0;

    for (auto& target : pool_) {
        size_t memUsage = CalculateMemoryUsage(target.desc);
        DestroyRenderTargetResources(target);
        stats_.totalMemoryBytes -= memUsage;
        stats_.pooledMemoryBytes -= memUsage;
    }
    pool_.clear();
    stats_.pooledTargets = 0;
    
    stats_ = RenderTargetStats();
    initialized_ = false;
    
    PrintStats();
}

RenderTargetWrapper* RenderTargetManager::GetOrCreateRenderTarget(
    const RenderTargetDesc& desc,
    uint64_t currentFrame
) {
    std::unique_lock<std::mutex> lock(mutex_);
    
    auto it = targets_.find(desc.name);
    if (it != targets_.end()) {
        auto& target = it->second;
        
        if (target.isValid && 
            target.desc.width == desc.width && 
            target.desc.height == desc.height) {

            target.isInUse = true;
            target.lastUsedFrame = currentFrame;
            target.useCount++;
            
            stats_.activeTargets++;
            stats_.poolHits++;
            
            LOG_DEBUG("[HIT] Target: %ls", desc.name.c_str());
            
            return &target;
        }
        
        LOG_INFO("[RESIZE] Target: %ls (%ux%u -> %ux%u)",
                desc.name.c_str(),
                target.desc.width, target.desc.height,
                desc.width, desc.height);
        
        DestroyRenderTargetResources(target);
    }
    
    RenderTargetWrapper* pooledTarget = FindInPool(desc, currentFrame);
    if (pooledTarget) {
        LOG_DEBUG("[POOL] Target: %ls", desc.name.c_str());
        
        pooledTarget->desc.name = desc.name;
        pooledTarget->isInUse = true;
        pooledTarget->lastUsedFrame = currentFrame;
        pooledTarget->useCount++;
        pooledTarget->isValid = true;
        
        targets_[desc.name] = *pooledTarget;
        stats_.activeTargets++;
        stats_.poolHits++;
        
        return &targets_[desc.name];
    }
    
    stats_.poolMisses++;
    stats_.createdThisFrame++;
    
    RenderTargetWrapper newTarget = CreateNewRenderTarget(desc);
    newTarget.creationFrame = currentFrame;
    newTarget.lastUsedFrame = currentFrame;
    newTarget.useCount = 1;
    newTarget.isInUse = true;
    newTarget.isValid = true;
    
    targets_[desc.name] = newTarget;
    stats_.activeTargets++;
    stats_.totalTargets++;

    size_t memUsage = CalculateMemoryUsage(desc);
    stats_.totalMemoryBytes += memUsage;
    stats_.activeMemoryBytes += memUsage;
    
    LOG_INFO("[NEW] Target: %ls (%ux%u, fmt=%d)", 
             desc.name.c_str(), 
             desc.width, desc.height,
             static_cast<int>(desc.format));
    
    return &targets_[desc.name];
}

void RenderTargetManager::ReleaseRenderTarget(const std::wstring& name, uint64_t currentFrame) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = targets_.find(name);
    if (it == targets_.end()) {
        LOG_WARNING("Target not found: %ls", name.c_str());
        return;
    }
    
    RenderTargetWrapper targetCopy = it->second;
    size_t memUsage = CalculateMemoryUsage(targetCopy.desc);
    bool isTransient = targetCopy.desc.isTransient;
    
    targets_.erase(it);
    stats_.activeTargets--;
    stats_.activeMemoryBytes -= memUsage;
    
    if (isTransient && config_.enableAutoRecycle) {
        if (pool_.size() < config_.maxCapacity) {
            targetCopy.isInUse = false;
            targetCopy.lastUsedFrame = currentFrame;
            targetCopy.isValid = true;
            pool_.push_back(targetCopy);
            stats_.pooledTargets++;
            stats_.pooledMemoryBytes += memUsage;
            LOG_DEBUG("[POOLED] Target: %ls", name.c_str());
        } else {
            DestroyRenderTargetResources(targetCopy);
            stats_.recycledThisFrame++;
        }
        stats_.totalTargets--;
    }
}

void RenderTargetManager::DestroyRenderTarget(const std::wstring& name) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    auto it = targets_.find(name);
    if (it == targets_.end()) {
        LOG_WARNING("Target not found: %ls", name.c_str());
        return;
    }
    
    size_t memUsage = CalculateMemoryUsage(it->second.desc);
    bool wasActive = it->second.isInUse;

    DestroyRenderTargetResources(it->second);
    targets_.erase(it);

    stats_.totalTargets--;
    stats_.totalMemoryBytes -= memUsage;
    if (wasActive) {
        stats_.activeTargets--;
        stats_.activeMemoryBytes -= memUsage;
    }

    LOG_DEBUG("[DESTROYED] Target: %ls", name.c_str());
}

void RenderTargetManager::GarbageCollect(uint64_t currentFrame) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!config_.enableAutoRecycle) return;

    std::vector<size_t> toRecycle;
    
    for (size_t i = 0; i < pool_.size(); i++) {
        if (pool_[i].IsRecyclable(currentFrame, config_.recycleDelayFrames)) {
            toRecycle.push_back(i);
        }
    }

    for (auto it = toRecycle.rbegin(); it != toRecycle.rend(); ++it) {
        size_t index = *it;

        size_t memUsage = CalculateMemoryUsage(pool_[index].desc);
        DestroyRenderTargetResources(pool_[index]);

        pool_.erase(pool_.begin() + index);
        stats_.pooledTargets--;
        stats_.pooledMemoryBytes -= memUsage;
        stats_.totalMemoryBytes -= memUsage;
        stats_.recycledThisFrame++;
    }
    
    if (!toRecycle.empty()) {
        LOG_INFO("[GC] Recycled %zu targets", toRecycle.size());
    }
}

void RenderTargetManager::ResizeAllTargets(uint32_t newWidth, uint32_t newHeight, uint64_t currentFrame) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    LOG_INFO("[RESIZE] New size: %ux%u", newWidth, newHeight);
    
    for (auto& pair : targets_) {
        auto& target = pair.second;

        RenderTargetWrapper oldTarget = target;

        target.desc.width = newWidth;
        target.desc.height = newHeight;

        target = CreateNewRenderTarget(target.desc);
        target.creationFrame = currentFrame;
        target.lastUsedFrame = currentFrame;
        target.useCount = oldTarget.useCount;
        target.isInUse = oldTarget.isInUse;
        target.isValid = true;

        DestroyRenderTargetResources(oldTarget);
    }
    
    for (auto& target : pool_) {
        DestroyRenderTargetResources(target);
    }
    pool_.clear();
    stats_.pooledTargets = 0;
    stats_.pooledMemoryBytes = 0;
}

void RenderTargetManager::PrintStats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    LOG_INFO("=== RenderTargetManager Stats ===");
    LOG_INFO("   Total: %u", stats_.totalTargets);
    LOG_INFO("   Active: %u", stats_.activeTargets);
    LOG_INFO("   Pooled: %u", stats_.pooledTargets);
    LOG_INFO("   Created: %u", stats_.createdThisFrame);
    LOG_INFO("   Recycled: %u", stats_.recycledThisFrame);
    LOG_INFO("   Pool Hit Rate: %.1f%%", stats_.GetPoolHitRate() * 100.0f);
    
    float totalMB = static_cast<float>(stats_.totalMemoryBytes) / (1024.0f * 1024.0f);
    float activeMB = static_cast<float>(stats_.activeMemoryBytes) / (1024.0f * 1024.0f);
    float pooledMB = static_cast<float>(stats_.pooledMemoryBytes) / (1024.0f * 1024.0f);
    
    LOG_INFO("   Total Memory: %.2f MB", totalMB);
    LOG_INFO("   Active Memory: %.2f MB", activeMB);
    LOG_INFO("   Pooled Memory: %.2f MB", pooledMB);
}

RenderTargetWrapper RenderTargetManager::CreateNewRenderTarget(const RenderTargetDesc& desc) {
    RenderTargetWrapper target;
    target.desc = desc;

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = desc.width;
    imageInfo.extent.height = desc.height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = desc.mipLevels;
    imageInfo.arrayLayers = desc.arrayLayers;
    imageInfo.format = desc.format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    imageInfo.usage = desc.usage;
    imageInfo.samples = desc.samples;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    
    if (vkCreateImage(device_, &imageInfo, nullptr, &target.image) != VK_SUCCESS) {
        LOG_ERROR("Image creation failed: %ls", desc.name.c_str());
        target.isValid = false;
        return target;
    }

    VkMemoryRequirements memRequirements = {};
    vkGetImageMemoryRequirements(device_, target.image, &memRequirements);

    uint32_t memoryTypeIndex = FindMemoryType(memRequirements.memoryTypeBits,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (memoryTypeIndex == UINT32_MAX) {
        LOG_ERROR("No compatible memory type found for: %ls", desc.name.c_str());
        vkDestroyImage(device_, target.image, nullptr);
        target.image = VK_NULL_HANDLE;
        target.isValid = false;
        return target;
    }

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = memRequirements.size;
    allocInfo.memoryTypeIndex = memoryTypeIndex;

    VkDeviceMemory imageMemory = VK_NULL_HANDLE;
    if (vkAllocateMemory(device_, &allocInfo, nullptr, &imageMemory) != VK_SUCCESS) {
        LOG_ERROR("Memory allocation failed for: %ls (size=%zu)", desc.name.c_str(), memRequirements.size);
        vkDestroyImage(device_, target.image, nullptr);
        target.image = VK_NULL_HANDLE;
        target.isValid = false;
        return target;
    }

    if (vkBindImageMemory(device_, target.image, imageMemory, 0) != VK_SUCCESS) {
        LOG_ERROR("Memory binding failed for: %ls", desc.name.c_str());
        vkFreeMemory(device_, imageMemory, nullptr);
        vkDestroyImage(device_, target.image, nullptr);
        target.image = VK_NULL_HANDLE;
        target.isValid = false;
        return target;
    }

    target.deviceMemory = imageMemory;

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = target.image;
    viewInfo.viewType = desc.arrayLayers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = desc.format;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = desc.mipLevels;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = desc.arrayLayers;
    
    if (vkCreateImageView(device_, &viewInfo, nullptr, &target.imageView) != VK_SUCCESS) {
        LOG_ERROR("ImageView creation failed: %ls", desc.name.c_str());
        vkFreeMemory(device_, imageMemory, nullptr);
        vkDestroyImage(device_, target.image, nullptr);
        target.image = VK_NULL_HANDLE;
        target.isValid = false;
        return target;
    }
    
    if (desc.usage & VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT && desc.renderPass != VK_NULL_HANDLE) {
        VkFramebufferCreateInfo fbInfo = {};
        fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
        fbInfo.renderPass = desc.renderPass;
        fbInfo.attachmentCount = 1;
        fbInfo.pAttachments = &target.imageView;
        fbInfo.width = desc.width;
        fbInfo.height = desc.height;
        fbInfo.layers = desc.arrayLayers;
        
        if (vkCreateFramebuffer(device_, &fbInfo, nullptr, &target.framebuffer) != VK_SUCCESS) {
            LOG_WARN("Framebuffer creation failed: %ls (optional)", desc.name.c_str());
            target.framebuffer = VK_NULL_HANDLE;
        }
    }
    
    target.isValid = true;
    LOG_DEBUG("[CREATED] Target: %ls", desc.name.c_str());
    
    return target;
}

void RenderTargetManager::DestroyRenderTargetResources(RenderTargetWrapper& target) {
    if (!device_) return;
    
    if (target.framebuffer != VK_NULL_HANDLE) {
        vkDestroyFramebuffer(device_, target.framebuffer, nullptr);
        target.framebuffer = VK_NULL_HANDLE;
    }

    if (target.imageView != VK_NULL_HANDLE) {
        vkDestroyImageView(device_, target.imageView, nullptr);
        target.imageView = VK_NULL_HANDLE;
    }

    if (target.image != VK_NULL_HANDLE) {
        vkDestroyImage(device_, target.image, nullptr);
        target.image = VK_NULL_HANDLE;
    }

    if (target.deviceMemory != VK_NULL_HANDLE) {
        vkFreeMemory(device_, target.deviceMemory, nullptr);
        target.deviceMemory = VK_NULL_HANDLE;
    }
    
    target.isValid = false;
    target.isInUse = false;
}

size_t RenderTargetManager::CalculateMemoryUsage(const RenderTargetDesc& desc) const {
    size_t bytesPerPixel = 4;
    
    switch (desc.format) {
        case VK_FORMAT_R8G8B8A8_UNORM:
        case VK_FORMAT_R8G8B8A8_SRGB:
            bytesPerPixel = 4;
            break;
        case VK_FORMAT_R16G16B16A16_SFLOAT:
            bytesPerPixel = 8;
            break;
        case VK_FORMAT_R32G32B32A32_SFLOAT:
            bytesPerPixel = 16;
            break;
        default:
            bytesPerPixel = 4;
            break;
    }
    
    size_t totalBytes = desc.width * desc.height * bytesPerPixel;
    totalBytes *= desc.mipLevels;
    totalBytes *= desc.arrayLayers;
    
    return totalBytes;
}

RenderTargetWrapper* RenderTargetManager::FindInPool(
    const RenderTargetDesc& desc, 
    uint64_t currentFrame
) {

    for (auto& target : pool_) {
        if (target.desc.format == desc.format &&
            target.desc.width == desc.width &&
            target.desc.height == desc.height &&
            target.desc.mipLevels == desc.mipLevels &&
            target.desc.arrayLayers == desc.arrayLayers &&
            target.IsRecyclable(currentFrame, config_.recycleDelayFrames)) {
            
            return &target;
        }
    }
    
    return nullptr;
}

uint32_t RenderTargetManager::FindMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) const {
    VkPhysicalDeviceMemoryProperties memProperties = {};
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProperties);

    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((typeFilter & (1 << i)) &&
            (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }

    return UINT32_MAX;
}

} // namespace render
} // namespace framegen
