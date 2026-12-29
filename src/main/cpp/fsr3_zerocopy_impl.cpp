#include "fsr3_zerocopy_internal.h"
#include "fence_pool.h"

namespace framegen {
namespace zerocopy {

void ClearAllGLErrors() {
    GLenum err;
    int maxIterations = 100;
    int iteration = 0;
    while ((err = glGetError()) != GL_NO_ERROR && iteration < maxIterations) {
        iteration++;
    }
}

GLenum CheckAndLogGLError(const char* context) {
    GLenum err = glGetError();
    if (err != GL_NO_ERROR) {
        ZEROCOPY_LOG_ERROR("GL error in %s: 0x%X", context, err);
    }
    return err;
}

ResourceTracker g_resourceTracker;
static FencePool g_zeroCopyFencePool;
FSRCommandPool g_commandPool;
ZeroCopyResources g_resources;

FSRCommandPool& framegen::zerocopy::GetFSRCommandPool() {
    return g_commandPool;
}

bool FSRCommandPool::Initialize(VkDevice dev, uint32_t queueFamilyIndex) {
    if (!dev) {
        ZEROCOPY_LOG_ERROR("FSRCommandPool::Initialize: device is null");
        return false;
    }
    if (pool != VK_NULL_HANDLE) {
        return device == dev;
    }

    VkCommandPoolCreateInfo poolInfo = {};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT | VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = queueFamilyIndex;

    VkResult result = vkCreateCommandPool(dev, &poolInfo, nullptr, &pool);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("FSRCommandPool::Initialize: vkCreateCommandPool failed: %d", result);
        pool = VK_NULL_HANDLE;
        return false;
    }
    device = dev;

    if (!g_zeroCopyFencePool.Initialize(dev, static_cast<uint32_t>(MAX_POOL_SIZE))) {
        ZEROCOPY_LOG_ERROR("FSRCommandPool::Initialize: fence pool initialization failed");
        vkDestroyCommandPool(device, pool, nullptr);
        pool = VK_NULL_HANDLE;
        device = VK_NULL_HANDLE;
        return false;
    }

    availableBuffers.reserve(MAX_POOL_SIZE);
    waitFences.reserve(MAX_POOL_SIZE);
    g_resourceTracker.TrackVkCommandPoolCreated();

    ZEROCOPY_LOG_INFO("FSRCommandPool::Initialize: command pool created");
    return true;
}

VkCommandBuffer FSRCommandPool::Acquire() {
    std::lock_guard<std::mutex> lock(mutex);

    VkResult reclaimResult = ReclaimCompletedLocked();
    if (reclaimResult != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("FSRCommandPool::Acquire: fence status query failed: %d", reclaimResult);
        return VK_NULL_HANDLE;
    }

    if (pool == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("FSRCommandPool::Acquire: pool not initialized");
        return VK_NULL_HANDLE;
    }

    if (!availableBuffers.empty()) {
        VkCommandBuffer cmd = availableBuffers.back();
        availableBuffers.pop_back();

        VkResult result = vkResetCommandBuffer(cmd, 0);
        if (result != VK_SUCCESS) {
            ZEROCOPY_LOG_ERROR("FSRCommandPool::Acquire: vkResetCommandBuffer failed: %d", result);
            vkFreeCommandBuffers(device, pool, 1, &cmd);
            return VK_NULL_HANDLE;
        }

        return cmd;
    }

    if (inFlightBuffers.Count() >= MAX_POOL_SIZE) {
        ZEROCOPY_LOG_ERROR("FSRCommandPool::Acquire: in-flight command buffer limit reached");
        return VK_NULL_HANDLE;
    }

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = pool;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer cmd;
    VkResult result = vkAllocateCommandBuffers(device, &allocInfo, &cmd);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("FSRCommandPool::Acquire: vkAllocateCommandBuffers failed: %d", result);
        return VK_NULL_HANDLE;
    }

    return cmd;
}

VkResult FSRCommandPool::Submit(
    VkQueue queue,
    VkCommandBuffer cmd,
    const VkSubmitInfo& submitInfo,
    VkFence* submittedFence
) {
    std::lock_guard<std::mutex> lock(mutex);
    if (submittedFence) {
        *submittedFence = VK_NULL_HANDLE;
    }
    if (cmd == VK_NULL_HANDLE) {
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    if (pool == VK_NULL_HANDLE || queue == VK_NULL_HANDLE) {
        if (pool != VK_NULL_HANDLE) {
            ReleaseLocked(cmd);
        }
        return VK_ERROR_INITIALIZATION_FAILED;
    }
    if (inFlightBuffers.Contains(cmd)) {
        ZEROCOPY_LOG_ERROR("FSRCommandPool::Submit: command buffer is already in flight");
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    VkFence fence = g_zeroCopyFencePool.Acquire();
    if (fence == VK_NULL_HANDLE) {
        ReleaseLocked(cmd);
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    VkResult result = vkResetFences(device, 1, &fence);
    if (result != VK_SUCCESS) {
        g_zeroCopyFencePool.ReleaseUnsubmitted(fence);
        ReleaseLocked(cmd);
        return result;
    }

    if (!inFlightBuffers.Track(cmd, fence)) {
        g_zeroCopyFencePool.ReleaseUnsubmitted(fence);
        ZEROCOPY_LOG_ERROR("FSRCommandPool::Submit: failed to reserve in-flight fence");
        return VK_ERROR_INITIALIZATION_FAILED;
    }

    result = vkQueueSubmit(queue, 1, &submitInfo, fence);
    if (result != VK_SUCCESS) {
        inFlightBuffers.Remove(cmd);
        g_zeroCopyFencePool.ReleaseUnsubmitted(fence);
        ReleaseLocked(cmd);
        return result;
    }

    if (submittedFence) {
        *submittedFence = fence;
    }
    return VK_SUCCESS;
}

VkResult FSRCommandPool::ReclaimCompletedLocked() {
    if (pool == VK_NULL_HANDLE || inFlightBuffers.Count() == 0) {
        return VK_SUCCESS;
    }
    return inFlightBuffers.Reclaim(
        [this](VkFence fence) { return vkGetFenceStatus(device, fence); },
        [this](VkCommandBuffer cmd, VkFence fence) {
            g_zeroCopyFencePool.Release(fence);
            ReleaseLocked(cmd);
        });
}

VkResult FSRCommandPool::ReclaimCompleted() {
    std::lock_guard<std::mutex> lock(mutex);
    return ReclaimCompletedLocked();
}

VkResult FSRCommandPool::WaitForInflight(uint64_t timeoutNs) {
    std::lock_guard<std::mutex> lock(mutex);
    if (pool == VK_NULL_HANDLE) {
        return VK_SUCCESS;
    }
    inFlightBuffers.CopyFencesTo(waitFences);
    if (waitFences.empty()) {
        return VK_SUCCESS;
    }

    VkResult result = vkWaitForFences(
        device,
        static_cast<uint32_t>(waitFences.size()),
        waitFences.data(),
        VK_TRUE,
        timeoutNs);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("FSRCommandPool::WaitForInflight: bounded wait failed: %d", result);
        return result;
    }
    return ReclaimCompletedLocked();
}

void FSRCommandPool::ReleaseLocked(VkCommandBuffer cmd) {
    if (availableBuffers.size() >= MAX_POOL_SIZE) {
        vkFreeCommandBuffers(device, pool, 1, &cmd);
        return;
    }
    availableBuffers.push_back(cmd);
}

void FSRCommandPool::Release(VkCommandBuffer cmd) {
    if (!cmd) {
        return;
    }

    std::lock_guard<std::mutex> lock(mutex);
    if (pool == VK_NULL_HANDLE) {
        ZEROCOPY_LOG_ERROR("FSRCommandPool::Release: pool not initialized");
        return;
    }
    if (inFlightBuffers.Contains(cmd)) {
        ZEROCOPY_LOG_ERROR("FSRCommandPool::Release: refusing to recycle in-flight command buffer");
        return;
    }
    ReleaseLocked(cmd);
}

void FSRCommandPool::Reset() {
    std::lock_guard<std::mutex> lock(mutex);

    if (pool == VK_NULL_HANDLE) {
        return;
    }
    if (ReclaimCompletedLocked() != VK_SUCCESS || inFlightBuffers.Count() != 0) {
        ZEROCOPY_LOG_ERROR("FSRCommandPool::Reset: in-flight command buffers prevent pool reset");
        return;
    }

    if (!availableBuffers.empty()) {
        for (auto& cmd : availableBuffers) {
            VkResult resetResult = vkResetCommandBuffer(cmd, VK_COMMAND_BUFFER_RESET_RELEASE_RESOURCES_BIT);
            if (resetResult != VK_SUCCESS) {
                ZEROCOPY_LOG_ERROR("FSRCommandPool::Reset: vkResetCommandBuffer failed: %d", resetResult);
            }
        }
    }

    VkResult result = vkResetCommandPool(device, pool, 0);
    if (result != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("FSRCommandPool::Reset: vkResetCommandPool failed: %d", result);
    }
}

bool FSRCommandPool::Cleanup() {
    VkResult waitResult = WaitForInflight();
    if (waitResult != VK_SUCCESS) {
        ZEROCOPY_LOG_ERROR("FSRCommandPool::Cleanup: in-flight work was not drained: %d", waitResult);
        return false;
    }

    std::lock_guard<std::mutex> lock(mutex);
    g_zeroCopyFencePool.Destroy();
    if (pool == VK_NULL_HANDLE) {
        device = VK_NULL_HANDLE;
        return true;
    }

    for (auto& cmd : availableBuffers) {
        vkFreeCommandBuffers(device, pool, 1, &cmd);
    }
    availableBuffers.clear();

    vkDestroyCommandPool(device, pool, nullptr);
    pool = VK_NULL_HANDLE;
    device = VK_NULL_HANDLE;

    g_resourceTracker.TrackVkCommandPoolDestroyed();
    ZEROCOPY_LOG_INFO("FSRCommandPool::Cleanup: command pool destroyed");
    return true;
}

}
}
