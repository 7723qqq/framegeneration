# 异步布局转换管理器

## 概述

`async_layout_transition.cpp` 实现了异步 Vulkan 图像布局转换，支持在独立工作线程中进行布局转换，使用 Transfer 队列避免阻塞 Graphics 队列。

**源码位置**: `src/main/cpp/async_layout_transition.cpp`

---

## 命名空间

```cpp
namespace framegen {
namespace zerocopy {
```

---

## 单例模式

```cpp
AsyncLayoutTransitionManager* AsyncLayoutTransitionManager::instance_ = nullptr;
std::mutex AsyncLayoutTransitionManager::instanceMutex_;

AsyncLayoutTransitionManager* AsyncLayoutTransitionManager::GetInstance() {
    std::lock_guard<std::mutex> lock(instanceMutex_);
    if (!instance_) {
        instance_ = new AsyncLayoutTransitionManager();
    }
    return instance_;
}
```

---

## 初始化

```cpp
bool AsyncLayoutTransitionManager::Initialize(
    VkDevice device,
    uint32_t transferQueueFamilyIndex,
    VkQueue graphicsQueue,
    VkQueue transferQueue) {

    device_ = device;
    transferQueueFamilyIndex_ = transferQueueFamilyIndex;
    graphicsQueue_ = graphicsQueue;
    transferQueue_ = transferQueue;

    if (!CreateCommandPool()) {
        return false;
    }

    shouldStop_ = false;
    workerThread_ = std::thread(&AsyncLayoutTransitionManager::WorkerThread, this);

    return true;
}
```

---

## 布局转换信息查询

```cpp
void AsyncLayoutTransitionManager::GetLayoutTransitionInfo(
    VkImageLayout layout,
    VkAccessFlags& accessMask,
    VkPipelineStageFlags& stageFlags) {

    switch (layout) {
        case VK_IMAGE_LAYOUT_UNDEFINED:
            accessMask = 0;
            stageFlags = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
            break;
        case VK_IMAGE_LAYOUT_GENERAL:
            accessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_SHADER_WRITE_BIT;
            stageFlags = VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
            break;
        case VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL:
            accessMask = VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            stageFlags = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
            break;
        case VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL:
            accessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            stageFlags = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
            break;
        case VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL:
            accessMask = VK_ACCESS_SHADER_READ_BIT | VK_ACCESS_INPUT_ATTACHMENT_READ_BIT;
            stageFlags = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT;
            break;
        case VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL:
            accessMask = VK_ACCESS_TRANSFER_READ_BIT;
            stageFlags = VK_PIPELINE_STAGE_TRANSFER_BIT;
            break;
        case VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL:
            accessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
            stageFlags = VK_PIPELINE_STAGE_TRANSFER_BIT;
            break;
        case VK_IMAGE_LAYOUT_PRESENT_SRC_KHR:
            accessMask = VK_ACCESS_MEMORY_READ_BIT;
            stageFlags = VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT;
            break;
    }
}
```

---

## 异步请求

```cpp
bool AsyncLayoutTransitionManager::RequestAsyncLayoutTransition(
    const AsyncLayoutTransitionRequest& request) {

    if (device_ == VK_NULL_HANDLE || request.image == VK_NULL_HANDLE) {
        return false;
    }

    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        requestQueue_.push(request);
    }

    queueCondition_.notify_one();
    return true;
}
```

---

## 即时布局转换

```cpp
void AsyncLayoutTransitionManager::ImmediateLayoutTransition(
    VkCommandBuffer commandBuffer,
    VkImage image,
    VkImageLayout oldLayout,
    VkImageLayout newLayout,
    VkPipelineStageFlags srcStageMask,
    VkPipelineStageFlags dstStageMask) {

    VkAccessFlags srcAccessMask = 0;
    VkAccessFlags dstAccessMask = 0;
    VkPipelineStageFlags computedSrcStage = srcStageMask;
    VkPipelineStageFlags computedDstStage = dstStageMask;

    GetLayoutTransitionInfo(oldLayout, srcAccessMask, computedSrcStage);
    GetLayoutTransitionInfo(newLayout, dstAccessMask, computedDstStage);

    VkImageMemoryBarrier barrier = {};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = image;
    barrier.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    barrier.subresourceRange.baseMipLevel = 0;
    barrier.subresourceRange.levelCount = 1;
    barrier.subresourceRange.baseArrayLayer = 0;
    barrier.subresourceRange.layerCount = 1;
    barrier.srcAccessMask = srcAccessMask;
    barrier.dstAccessMask = dstAccessMask;

    vkCmdPipelineBarrier(
        commandBuffer,
        computedSrcStage,
        computedDstStage,
        0,
        0, nullptr,
        0, nullptr,
        1, &barrier
    );
}
```

---

## 批量布局转换

```cpp
void AsyncLayoutTransitionManager::ImmediateBatchLayoutTransition(
    VkCommandBuffer commandBuffer,
    const std::vector<VkImage>& images,
    const std::vector<VkImageLayout>& oldLayouts,
    const std::vector<VkImageLayout>& newLayouts,
    VkPipelineStageFlags srcStageMask,
    VkPipelineStageFlags dstStageMask) {

    if (images.empty() || images.size() != oldLayouts.size()) {
        return;
    }

    std::vector<VkImageMemoryBarrier> barriers(images.size());

    for (size_t i = 0; i < images.size(); ++i) {
        VkAccessFlags srcAccessMask = 0;
        VkAccessFlags dstAccessMask = 0;
        VkPipelineStageFlags computedSrcStage = srcStageMask;
        VkPipelineStageFlags computedDstStage = dstStageMask;

        GetLayoutTransitionInfo(oldLayouts[i], srcAccessMask, computedSrcStage);
        GetLayoutTransitionInfo(newLayouts[i], dstAccessMask, computedDstStage);

        barriers[i].sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barriers[i].oldLayout = oldLayouts[i];
        barriers[i].newLayout = newLayouts[i];
        barriers[i].srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barriers[i].dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barriers[i].image = images[i];
        barriers[i].subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
        barriers[i].subresourceRange.levelCount = 1;
        barriers[i].srcAccessMask = srcAccessMask;
        barriers[i].dstAccessMask = dstAccessMask;
    }

    vkCmdPipelineBarrier(
        commandBuffer,
        srcStageMask,
        dstStageMask,
        0,
        0, nullptr,
        0, nullptr,
        static_cast<uint32_t>(barriers.size()),
        barriers.data()
    );
}
```

---

## 工作线程

```cpp
void AsyncLayoutTransitionManager::WorkerThread() {
    while (!shouldStop_) {
        AsyncLayoutTransitionRequest request;

        {
            std::unique_lock<std::mutex> lock(queueMutex_);
            queueCondition_.wait(lock, [this] {
                return shouldStop_ || !requestQueue_.empty();
            });

            if (shouldStop_ && requestQueue_.empty()) {
                break;
            }

            if (!requestQueue_.empty()) {
                request = requestQueue_.front();
                requestQueue_.pop();
            }
        }

        VkCommandBuffer cmdBuffer = AllocateCommandBuffer();

        VkCommandBufferBeginInfo beginInfo = {};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

        vkBeginCommandBuffer(cmdBuffer, &beginInfo);

        ImmediateLayoutTransition(
            cmdBuffer,
            request.image,
            request.oldLayout,
            request.newLayout,
            request.srcStageMask,
            request.dstStageMask
        );

        vkEndCommandBuffer(cmdBuffer);

        // Timeline 信号量支持
        VkTimelineSemaphoreSubmitInfoKHR timelineInfo = {};
        timelineInfo.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO_KHR;

        VkSubmitInfo submitInfo = {};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.pNext = nullptr;

        std::vector<VkSemaphore> waitSemaphores;
        std::vector<uint64_t> waitValues;

        if (request.waitSemaphore != VK_NULL_HANDLE) {
            waitSemaphores.push_back(request.waitSemaphore);
            waitValues.push_back(request.waitValue);
            timelineInfo.waitSemaphoreValueCount = waitValues.size();
            timelineInfo.pWaitSemaphoreValues = waitValues.data();
            submitInfo.pNext = &timelineInfo;
        }

        submitInfo.waitSemaphoreCount = waitSemaphores.size();
        submitInfo.pWaitSemaphores = waitSemaphores.data();
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &cmdBuffer;

        std::vector<VkSemaphore> signalSemaphores;
        std::vector<uint64_t> signalValues;

        if (request.signalSemaphore != VK_NULL_HANDLE) {
            signalSemaphores.push_back(request.signalSemaphore);
            signalValues.push_back(request.signalValue);
        }

        VkFence fence = AcquireFence();
        vkQueueSubmit(transferQueue_, 1, &submitInfo, fence);

        vkWaitForFences(device_, 1, &fence, VK_TRUE, DEFAULT_FENCE_TIMEOUT_NS);

        vkResetFences(device_, 1, &fence);
        ReleaseFence(fence);
        FreeCommandBuffer(cmdBuffer);

        if (request.callback) {
            request.callback();
        }
    }
}
```

---

## Fence 管理

```cpp
VkFence AsyncLayoutTransitionManager::AcquireFence() {
    std::lock_guard<std::mutex> lock(fencePoolMutex_);

    if (!fencePool_.empty()) {
        VkFence fence = fencePool_.back();
        fencePool_.pop_back();
        return fence;
    }

    VkFenceCreateInfo fenceInfo = {};
    fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

    VkFence fence;
    vkCreateFence(device_, &fenceInfo, nullptr, &fence);
    return fence;
}

void AsyncLayoutTransitionManager::ReleaseFence(VkFence fence) {
    if (fence == VK_NULL_HANDLE) return;

    std::lock_guard<std::mutex> lock(fencePoolMutex_);

    if (fencePool_.size() < MAX_FENCE_POOL_SIZE) {
        fencePool_.push_back(fence);
    } else {
        vkDestroyFence(device_, fence, nullptr);
    }
}
```

---

## 命令缓冲池

```cpp
VkCommandBuffer AsyncLayoutTransitionManager::AllocateCommandBuffer() {
    std::lock_guard<std::mutex> lock(commandBufferMutex_);

    if (!availableCommandBuffers_.empty()) {
        VkCommandBuffer buffer = availableCommandBuffers_.back();
        availableCommandBuffers_.pop_back();
        vkResetCommandBuffer(buffer, 0);
        return buffer;
    }

    VkCommandBufferAllocateInfo allocInfo = {};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = commandPool_;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkCommandBuffer buffer;
    vkAllocateCommandBuffers(device_, &allocInfo, &buffer);
    return buffer;
}

void AsyncLayoutTransitionManager::FreeCommandBuffer(VkCommandBuffer buffer) {
    if (buffer == VK_NULL_HANDLE) return;
    std::lock_guard<std::mutex> lock(commandBufferMutex_);
    availableCommandBuffers_.push_back(buffer);
}
```

---

## 常量定义

| 常量 | 值 | 说明 |
|------|-----|------|
| `MAX_FENCE_POOL_SIZE` | 16 | Fence 池最大大小 |
| `DEFAULT_FENCE_TIMEOUT_NS` | 10秒 | Fence 等待超时 |

---

## 布局转换流程图

```
请求 -> 队列 -> 工作线程 -> 分配命令缓冲
                          -> 录制 barrier
                          -> 提交到 Transfer 队列
                          -> 等待 Fence
                          -> 释放资源
                          -> 调用回调
```

---

## 相关文档

- [零拷贝互操作](../09_GL_VK_Interop/zero-copy.md)
- [异步计算管理器](async-compute-manager.md)
- [Timeline 信号量](async-frame-sync.md)
