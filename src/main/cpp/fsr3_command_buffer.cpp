#include "fsr3_command_buffer.h"
#include "fsr3_error_handling.h"
#include <vulkan/vulkan.h>

namespace fsr3 {

CommandBufferManager& CommandBufferManager::getInstance() {
    static CommandBufferManager instance;
    return instance;
}

void CommandBufferManager::initialize(VkDevice device, VkCommandPool pool) {
    device_ = device;
    commandPool_ = pool;
    initialized_ = true;
}

VkCommandBuffer CommandBufferManager::allocate() {
    if (!initialized_) return VK_NULL_HANDLE;

    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = commandPool_;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer cmd;
    VkResult result = vkAllocateCommandBuffers(device_, &allocInfo, &cmd);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("Failed to allocate command buffer: %s", vkResultToString(result));
        return VK_NULL_HANDLE;
    }

    return cmd;
}

void CommandBufferManager::free(VkCommandBuffer cmd) {
    if (!initialized_ || cmd == VK_NULL_HANDLE) return;
    vkFreeCommandBuffers(device_, commandPool_, 1, &cmd);
}

VkCommandBuffer CommandBufferManager::beginOneTime() {
    VkCommandBuffer cmd = allocate();
    if (cmd == VK_NULL_HANDLE) return VK_NULL_HANDLE;

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    VkResult result = vkBeginCommandBuffer(cmd, &beginInfo);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("Failed to begin command buffer: %s", vkResultToString(result));
        free(cmd);
        return VK_NULL_HANDLE;
    }
    return cmd;
}

void CommandBufferManager::endAndSubmit(VkCommandBuffer cmd, VkQueue queue) {
    if (cmd == VK_NULL_HANDLE) return;

    VkResult result = vkEndCommandBuffer(cmd);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("Failed to end command buffer: %s", vkResultToString(result));
        free(cmd);
        return;
    }

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmd;

    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    vkCreateFence(device_, &fenceInfo, nullptr, &fence);
    result = vkQueueSubmit(queue, 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("Failed to submit queue: %s", vkResultToString(result));
        vkDestroyFence(device_, fence, nullptr);
    } else {
        vkWaitForFences(device_, 1, &fence, VK_TRUE, UINT64_MAX);
        vkDestroyFence(device_, fence, nullptr);
    }

    free(cmd);
}

ScopedCommandBuffer::ScopedCommandBuffer(VkDevice device, VkCommandPool pool, VkQueue queue)
    : device_(device), pool_(pool), queue_(queue) {

    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = pool_;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkResult result = vkAllocateCommandBuffers(device_, &allocInfo, &commandBuffer_);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("Failed to allocate command buffers: %s", vkResultToString(result));
        commandBuffer_ = VK_NULL_HANDLE;
        return;
    }

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    result = vkBeginCommandBuffer(commandBuffer_, &beginInfo);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("Failed to begin command buffer: %s", vkResultToString(result));
        vkFreeCommandBuffers(device_, pool_, 1, &commandBuffer_);
        commandBuffer_ = VK_NULL_HANDLE;
    }
}

ScopedCommandBuffer::~ScopedCommandBuffer() {
    if (commandBuffer_ == VK_NULL_HANDLE) return;

    VkResult result = vkEndCommandBuffer(commandBuffer_);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("Failed to end command buffer: %s", vkResultToString(result));
        vkFreeCommandBuffers(device_, pool_, 1, &commandBuffer_);
        return;
    }

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer_;

    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    VkFence fence = VK_NULL_HANDLE;
    vkCreateFence(device_, &fenceInfo, nullptr, &fence);
    result = vkQueueSubmit(queue_, 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("Failed to submit queue: %s", vkResultToString(result));
        vkDestroyFence(device_, fence, nullptr);
    } else {
        vkWaitForFences(device_, 1, &fence, VK_TRUE, UINT64_MAX);
        vkDestroyFence(device_, fence, nullptr);
    }

    vkFreeCommandBuffers(device_, pool_, 1, &commandBuffer_);
}

}
