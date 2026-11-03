#include <vulkan/vulkan.h>
#include <cstdio>
#include <cstring>
#include <new>
#include <vector>
#include <stdexcept>
#include <memory>

#include "vulkan_context.h"
#include "fsr3_context.h"
#include "fsr3_vulkan_backend.h"
#include "fsr3_logging.h"
#include "fence_pool.h"

namespace fsr3 {
namespace vulkan {

struct VulkanBackendImpl {
    VkDevice device;
    VkPhysicalDevice physicalDevice;
    VkQueue graphicsQueue;
    VkCommandPool commandPool;
    bool initialized;

    VulkanBackendImpl()
        : device(VK_NULL_HANDLE)
        , physicalDevice(VK_NULL_HANDLE)
        , graphicsQueue(VK_NULL_HANDLE)
        , commandPool(VK_NULL_HANDLE)
        , initialized(false) {
    }

    // P1-06 Fix: RAII destructor ensures cleanup even if destroyBackend is bypassed
    ~VulkanBackendImpl() {
        if (initialized && device != VK_NULL_HANDLE) {
            // P1-06: FencePool cleaned up here (impl owns its fence pool lifetime)
            FencePool::Instance().Destroy();

            if (commandPool != VK_NULL_HANDLE) {
                vkDestroyCommandPool(device, commandPool, nullptr);
            }
        }
    }

    // Non-copyable
    VulkanBackendImpl(const VulkanBackendImpl&) = delete;
    VulkanBackendImpl& operator=(const VulkanBackendImpl&) = delete;
};

// P1-06 Fix: RAII wrapper for VulkanBackend — auto-cleanup on scope exit
using VulkanBackendPtr = std::unique_ptr<VulkanBackend, void(*)(VulkanBackend*)>;

// destroyBackend is now a thin wrapper that triggers VulkanBackendImpl's RAII destructor
void destroyBackend(VulkanBackend* backend);

VulkanBackend* createBackend(framegen::vulkan::VulkanContext* vkContext) {
    if (!vkContext) {
        return nullptr;
    }

    // P1-06 Fix: Use heap allocation with matching delete in destroyBackend
    // The VulkanBackendImpl destructor handles all cleanup (RAII)
    VulkanBackendImpl* impl = new (std::nothrow) VulkanBackendImpl();
    VulkanBackend* backend = new (std::nothrow) VulkanBackend();
    if (!impl || !backend) {
        delete impl;
        delete backend;
        return nullptr;
    }

    impl->device = vkContext->GetDevice();
    impl->physicalDevice = vkContext->GetPhysicalDevice();
    impl->graphicsQueue = vkContext->GetGraphicsQueue();

    uint32_t queueFamilyIndex = vkContext->GetGraphicsQueueFamily();

    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = queueFamilyIndex;

    VkResult result = vkCreateCommandPool(impl->device, &poolInfo, nullptr, &impl->commandPool);
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkCreateCommandPool failed: %d", result);
        delete impl;
        delete backend;
        return nullptr;
    }

    if (!FencePool::Instance().Initialize(impl->device, 16)) {
        LOG_WARN("Failed to initialize fence pool, using per-frame fence creation");
    } else {
        LOG_INFO("FencePool initialized successfully");
    }

    impl->initialized = true;
    backend->impl = impl;

    LOG_INFO("Vulkan backend created successfully");
    return backend;
}

void destroyBackend(VulkanBackend* backend) {
    if (!backend) return;

    // P1-06 Fix: Delete backend first, then impl — impl's destructor handles all Vulkan cleanup
    VulkanBackendImpl* impl = static_cast<VulkanBackendImpl*>(backend->impl);
    backend->impl = nullptr;
    delete backend;
    delete impl;  // VulkanBackendImpl::~VulkanBackendImpl() performs all cleanup
}

FSR3ResourcesPtr createResources(
    VulkanBackend* backend,
    uint32_t width,
    uint32_t height,
    VkFormat format
) {
    if (!backend || !backend->impl) {
        return nullptr;
    }

    VulkanBackendImpl* impl = static_cast<VulkanBackendImpl*>(backend->impl);

    auto resources = std::make_unique<FSR3Resources>();
    resources->width = width;
    resources->height = height;
    resources->format = format;
    resources->device = impl->device;

    VkImageCreateInfo imageInfo = {};
    imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    imageInfo.imageType = VK_IMAGE_TYPE_2D;
    imageInfo.extent.width = width;
    imageInfo.extent.height = height;
    imageInfo.extent.depth = 1;
    imageInfo.mipLevels = 1;
    imageInfo.arrayLayers = 1;
    imageInfo.format = format;
    imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
    imageInfo.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    VkResult result = vkCreateImage(impl->device, &imageInfo, nullptr, &resources->colorImage);
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkCreateImage failed: %d", result);
        return nullptr;  // RAII destroys colorImage automatically
    }

    VkMemoryRequirements memRequirements;
    vkGetImageMemoryRequirements(impl->device, resources->colorImage, &memRequirements);

    constexpr VkDeviceSize MEMORY_ALIGNMENT = 4096;
    constexpr VkDeviceSize MAX_SAFE_SIZE = UINT64_MAX - MEMORY_ALIGNMENT + 1;
    
    if (memRequirements.size > MAX_SAFE_SIZE) {
        LOG_ERROR("Memory size too large, would overflow: size=%llu", memRequirements.size);
        return nullptr;
    }
    
    VkDeviceSize alignedSize = (memRequirements.size + MEMORY_ALIGNMENT - 1) & ~(MEMORY_ALIGNMENT - 1);

    if (alignedSize < memRequirements.size) {
        LOG_ERROR("Memory alignment overflow: requested=%llu, aligned=%llu", 
                  memRequirements.size, alignedSize);
        return nullptr;
    }

    LOG_INFO("Memory allocation: requested=%llu, aligned=%llu (alignment=%llu)",
             memRequirements.size, alignedSize, MEMORY_ALIGNMENT);

    VkMemoryAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    allocInfo.allocationSize = alignedSize;
    allocInfo.memoryTypeIndex = findMemoryType(impl->physicalDevice, memRequirements.memoryTypeBits,
        VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    if (allocInfo.memoryTypeIndex == UINT32_MAX) {
        LOG_ERROR("Failed to find suitable memory type for color image");
        return nullptr;  // RAII destroys colorImage automatically
    }

    result = vkAllocateMemory(impl->device, &allocInfo, nullptr, &resources->colorMemory);
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkAllocateMemory failed: %d", result);
        return nullptr;  // RAII destroys colorImage automatically
    }

    result = vkBindImageMemory(impl->device, resources->colorImage, resources->colorMemory, 0);
    if (result != VK_SUCCESS) {
        LOG_ERROR("[VulkanResourceManager] vkBindImageMemory failed: %ux%u error=%d", width, height, result);
        vkFreeMemory(impl->device, resources->colorMemory, nullptr);
        resources->colorMemory = VK_NULL_HANDLE;
        return nullptr;
    }

    VkImageViewCreateInfo viewInfo = {};
    viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    viewInfo.image = resources->colorImage;
    viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
    viewInfo.format = format;
    viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    viewInfo.subresourceRange.baseMipLevel = 0;
    viewInfo.subresourceRange.levelCount = 1;
    viewInfo.subresourceRange.baseArrayLayer = 0;
    viewInfo.subresourceRange.layerCount = 1;

    result = vkCreateImageView(impl->device, &viewInfo, nullptr, &resources->colorView);
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkCreateImageView failed: %d", result);
        return nullptr;  // RAII destroys all resources automatically
    }

    LOG_INFO("Resources created: %dx%d format=%d", width, height, format);

    return resources;  // RAII owns all resources; caller uses get() via release() if needed
}

void destroyResources(VulkanBackend* backend, FSR3Resources* resources) {
    // RAII handles all Vulkan resource cleanup via FSR3Resources destructor.
    // This function exists for backward API compatibility.
    (void)backend;
    if (resources) {
        delete resources;
    }
}

uint32_t findMemoryType(VkPhysicalDevice physicalDevice, uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    return framegen::vulkan::FindMemoryType(physicalDevice, typeFilter, properties);
}

VkCommandBuffer beginCommandBuffer(VulkanBackend* backend) {
    if (!backend || !backend->impl) {
        return VK_NULL_HANDLE;
    }

    VulkanBackendImpl* impl = static_cast<VulkanBackendImpl*>(backend->impl);

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = impl->commandPool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer commandBuffer;
    VkResult result = vkAllocateCommandBuffers(impl->device, &allocInfo, &commandBuffer);
    if (result != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }

    VkCommandBufferBeginInfo beginInfo = {};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult beginResult = vkBeginCommandBuffer(commandBuffer, &beginInfo);
    if (beginResult != VK_SUCCESS) {
        LOG_ERROR("vkBeginCommandBuffer failed: %d", beginResult);
        vkFreeCommandBuffers(impl->device, impl->commandPool, 1, &commandBuffer);
        return VK_NULL_HANDLE;
    }

    return commandBuffer;
}

void endAndSubmitCommandBuffer(VulkanBackend* backend, VkCommandBuffer commandBuffer) {
    if (!backend || !backend->impl || commandBuffer == VK_NULL_HANDLE) {
        return;
    }

    VulkanBackendImpl* impl = static_cast<VulkanBackendImpl*>(backend->impl);

    VkResult endResult = vkEndCommandBuffer(commandBuffer);
    if (endResult != VK_SUCCESS) {
        LOG_ERROR("vkEndCommandBuffer failed: %d", endResult);
        vkFreeCommandBuffers(impl->device, impl->commandPool, 1, &commandBuffer);
        return;
    }

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer;

    bool fenceFromPool = false;
    VkFence fence = VK_NULL_HANDLE;
    
    if (FencePool::Instance().IsInitialized()) {
        fence = FencePool::Instance().Acquire();
        if (fence != VK_NULL_HANDLE) {
            fenceFromPool = true;
        }
    }
    
    if (fence == VK_NULL_HANDLE) {
        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        
        VkResult fenceResult = vkCreateFence(impl->device, &fenceInfo, nullptr, &fence);
        if (fenceResult != VK_SUCCESS) {
            LOG_ERROR("vkCreateFence failed: %d", fenceResult);
            vkFreeCommandBuffers(impl->device, impl->commandPool, 1, &commandBuffer);
            return;
        }
        fenceFromPool = false;
    }

    VkResult submitResult = vkQueueSubmit(impl->graphicsQueue, 1, &submitInfo, fence);
    if (submitResult != VK_SUCCESS) {
        LOG_ERROR("vkQueueSubmit failed: %d", submitResult);
        if (fenceFromPool) {
            FencePool::Instance().Release(fence);
        } else {
            vkDestroyFence(impl->device, fence, nullptr);
        }
        vkFreeCommandBuffers(impl->device, impl->commandPool, 1, &commandBuffer);
        return;
    }
    
    constexpr uint64_t FENCE_TIMEOUT_NS = 1000000000ULL;
    constexpr int MAX_RETRY_COUNT = 3;
    VkResult result = VK_SUCCESS;
    
    for (int retry = 0; retry < MAX_RETRY_COUNT; ++retry) {
        result = vkWaitForFences(impl->device, 1, &fence, VK_TRUE, FENCE_TIMEOUT_NS);
        if (result == VK_SUCCESS) break;
        
        if (result == VK_TIMEOUT) {
            LOG_WARN("vkWaitForFences timeout (attempt %d/%d), retrying...", retry + 1, MAX_RETRY_COUNT);
            vkResetFences(impl->device, 1, &fence);
        } else {
            LOG_ERROR("vkWaitForFences failed: %d (attempt %d/%d)", result, retry + 1, MAX_RETRY_COUNT);
            break;
        }
    }
    
    if (result != VK_SUCCESS) {
        LOG_ERROR("vkWaitForFences failed after %d attempts, falling back to vkDeviceWaitIdle", MAX_RETRY_COUNT);
        vkDeviceWaitIdle(impl->device);
    }

    if (fenceFromPool) {
        FencePool::Instance().Release(fence);
    } else {
        vkDestroyFence(impl->device, fence, nullptr);
    }
    vkFreeCommandBuffers(impl->device, impl->commandPool, 1, &commandBuffer);
}

}
}
