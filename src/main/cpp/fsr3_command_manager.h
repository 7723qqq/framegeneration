#ifndef FSR3_COMMAND_MANAGER_H
#define FSR3_COMMAND_MANAGER_H

#include <vulkan/vulkan.h>
#include <vector>
#include <cstdio>
#include <mutex>

namespace fsr3 {
namespace vulkan {

struct CommandList {
    VkCommandPool pool = VK_NULL_HANDLE;
    VkCommandBuffer buffer = VK_NULL_HANDLE;
    VkFence fence = VK_NULL_HANDLE;
    VkSemaphore semaphore = VK_NULL_HANDLE;
    bool isRecording = false;
    bool isSubmitted = false;

    bool Create(VkDevice device, uint32_t queueFamilyIndex) {

        VkCommandPoolCreateInfo poolInfo = {};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolInfo.queueFamilyIndex = queueFamilyIndex;
        VkResult result = vkCreateCommandPool(device, &poolInfo, nullptr, &pool);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "Failed to create command pool: %d\n", result);
            return false;
        }

        VkCommandBufferAllocateInfo allocInfo = {};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = pool;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = 1;
        result = vkAllocateCommandBuffers(device, &allocInfo, &buffer);
        if (result != VK_SUCCESS) {
            vkDestroyCommandPool(device, pool, nullptr);
            fprintf(stderr, "Failed to allocate command buffer: %d\n", result);
            return false;
        }

        VkFenceCreateInfo fenceInfo = {};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        result = vkCreateFence(device, &fenceInfo, nullptr, &fence);
        if (result != VK_SUCCESS) {
            vkFreeCommandBuffers(device, pool, 1, &buffer);
            vkDestroyCommandPool(device, pool, nullptr);
            fprintf(stderr, "Failed to create fence: %d\n", result);
            return false;
        }

        VkSemaphoreCreateInfo semaphoreInfo = {};
        semaphoreInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
        result = vkCreateSemaphore(device, &semaphoreInfo, nullptr, &semaphore);
        if (result != VK_SUCCESS) {
            vkDestroyFence(device, fence, nullptr);
            vkFreeCommandBuffers(device, pool, 1, &buffer);
            vkDestroyCommandPool(device, pool, nullptr);
            fprintf(stderr, "Failed to create semaphore: %d\n", result);
            return false;
        }
        printf("[OK] CommandList created: pool=%p, buffer=%p\n", pool, buffer);
        return true;
    }

    void Destroy(VkDevice device) {
        if (semaphore != VK_NULL_HANDLE) {
            vkDestroySemaphore(device, semaphore, nullptr);
            semaphore = VK_NULL_HANDLE;
        }
        if (fence != VK_NULL_HANDLE) {
            vkDestroyFence(device, fence, nullptr);
            fence = VK_NULL_HANDLE;
        }
        if (buffer != VK_NULL_HANDLE) {
            vkFreeCommandBuffers(device, pool, 1, &buffer);
            buffer = VK_NULL_HANDLE;
        }
        if (pool != VK_NULL_HANDLE) {
            vkDestroyCommandPool(device, pool, nullptr);
            pool = VK_NULL_HANDLE;
        }
        isRecording = false;
        isSubmitted = false;
        printf("[DEL] CommandList destroyed\n");
    }

    bool BeginRecording() {
        if (!buffer || isRecording) {
            return false;
        }
        VkCommandBufferBeginInfo beginInfo = {};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        VkResult result = vkBeginCommandBuffer(buffer, &beginInfo);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "Failed to begin command buffer: %d\n", result);
            return false;
        }
        isRecording = true;
        isSubmitted = false;
        return true;
    }

    bool EndRecording() {
        if (!buffer || !isRecording) {
            return false;
        }
        VkResult result = vkEndCommandBuffer(buffer);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "Failed to end command buffer: %d\n", result);
            return false;
        }
        isRecording = false;
        return true;
    }

    bool Submit(VkDevice device, VkQueue queue, VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT) {
        if (!buffer || isRecording || isSubmitted) {
            return false;
        }

        VkResult result = vkWaitForFences(device, 1, &fence, VK_TRUE, UINT64_MAX);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "Failed to wait for fence: %d\n", result);
            return false;
        }
        result = vkResetFences(device, 1, &fence);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "Failed to reset fence: %d\n", result);
            return false;
        }

        VkSubmitInfo submitInfo = {};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &buffer;
        if (semaphore != VK_NULL_HANDLE) {
            submitInfo.waitSemaphoreCount = 0;
            submitInfo.pWaitSemaphores = nullptr;
            submitInfo.pWaitDstStageMask = &waitStage;
            submitInfo.signalSemaphoreCount = 1;
            submitInfo.pSignalSemaphores = &semaphore;
        }
        result = vkQueueSubmit(queue, 1, &submitInfo, fence);
        if (result != VK_SUCCESS) {
            fprintf(stderr, "Failed to submit command buffer: %d\n", result);
            return false;
        }
        isSubmitted = true;
        return true;
    }

    bool Wait(VkDevice device, uint64_t timeout = UINT64_MAX) {
        if (!fence || !isSubmitted) {
            return false;
        }
        VkResult result = vkWaitForFences(device, 1, &fence, VK_TRUE, timeout);
        if (result != VK_SUCCESS) {
            if (result == VK_TIMEOUT) {
                fprintf(stderr, "Command buffer execution timeout\n");
            } else {
                fprintf(stderr, "Failed to wait for fence: %d\n", result);
            }
            return false;
        }
        isSubmitted = false;
        return true;
    }
};

class CommandManager {
public:

    bool Initialize(VkDevice device, uint32_t queueFamilyIndex, size_t initialCount = 4) {
        device_ = device;
        queueFamilyIndex_ = queueFamilyIndex;

        commandLists_.resize(initialCount);
        for (size_t i = 0; i < initialCount; ++i) {
            if (!commandLists_[i].Create(device, queueFamilyIndex)) {
                fprintf(stderr, "Failed to create command list %zu\n", i);
                return false;
            }
        }
        printf("[OK] CommandManager initialized with %zu command lists\n", initialCount);
        return true;
    }

    void Destroy() {
        for (auto& cmdList : commandLists_) {
            cmdList.Destroy(device_);
        }
        commandLists_.clear();
        printf("[DEL] CommandManager destroyed\n");
    }

    CommandList* AcquireCommandList() {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& cmdList : commandLists_) {
            if (!cmdList.isRecording && !cmdList.isSubmitted) {
                return &cmdList;
            }
        }

        CommandList newCmdList;
        if (newCmdList.Create(device_, queueFamilyIndex_)) {
            commandLists_.push_back(newCmdList);
            printf("[EXPAND] CommandManager expanded to %zu command lists\n", commandLists_.size());
            return &commandLists_.back();
        }
        return nullptr;
    }

    void ReleaseCommandList(CommandList* cmdList) {
        if (!cmdList) return;
        std::lock_guard<std::mutex> lock(mutex_);

        cmdList->Wait(device_);

        cmdList->isRecording = false;
        cmdList->isSubmitted = false;
    }

    void WaitForAll() {
        std::lock_guard<std::mutex> lock(mutex_);
        for (auto& cmdList : commandLists_) {
            if (cmdList.isSubmitted) {
                cmdList.Wait(device_);
            }
        }
    }

    size_t GetCommandListCount() const {
        return commandLists_.size();
    }

private:
    VkDevice device_ = VK_NULL_HANDLE;
    uint32_t queueFamilyIndex_ = 0;
    std::vector<CommandList> commandLists_;
    std::mutex mutex_;
};

}
}

#endif
