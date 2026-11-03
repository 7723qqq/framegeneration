# 异步帧同步器

## 概述

`async_frame_sync.cpp` 实现了基于 Vulkan Timeline Semaphore 的异步帧同步机制。

**源码位置**: `src/main/cpp/async_frame_sync.cpp`

---

## 命名空间

```cpp
namespace FSR3 {
```

---

## 初始化

```cpp
VkResult AsyncFrameSynchronizer::initialize(
    VkDevice device,
    VkPhysicalDevice physicalDevice,
    VkQueue queue
) {
    device_ = device;
    physicalDevice_ = physicalDevice;
    queue_ = queue;

    // 检查 Timeline Semaphore 支持
    VkPhysicalDeviceTimelineSemaphoreFeatures timelineFeatures = {};
    timelineFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_TIMELINE_SEMAPHORE_FEATURES;

    VkPhysicalDeviceFeatures2 features2 = {};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext = &timelineFeatures;

    vkGetPhysicalDeviceFeatures2(physicalDevice_, &features2);

    if (!timelineFeatures.timelineSemaphore) {
        ZEROCOPY_LOG_WARN("[{}] Timeline semaphore not supported", TAG);
        return VK_ERROR_FEATURE_NOT_PRESENT;
    }

    ZEROCOPY_LOG_INFO("[{}] [OK] Timeline semaphore supported", TAG);

    return VK_SUCCESS;
}
```

---

## 创建时间线信号量

```cpp
VkResult AsyncFrameSynchronizer::createTimelineSemaphore(VkSemaphore* outSemaphore) {
    if (!device_) {
        return VK_ERROR_DEVICE_LOST;
    }

    VkSemaphoreTypeCreateInfo typeCreateInfo = {};
    typeCreateInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO;
    typeCreateInfo.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
    typeCreateInfo.initialValue = 0;

    VkSemaphoreCreateInfo createInfo = {};
    createInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    createInfo.pNext = &typeCreateInfo;

    VkResult result = vkCreateSemaphore(device_, &createInfo, nullptr, outSemaphore);

    if (result == VK_SUCCESS) {
        ZEROCOPY_LOG_DEBUG("[{}] [OK] Created: 0x{:x}", TAG, *outSemaphore);
    } else {
        ZEROCOPY_LOG_ERROR("[{}] [ERROR] Create failed: {}", TAG, result);
    }

    return result;
}
```

---

## 异步提交

```cpp
VkResult AsyncFrameSynchronizer::submitAsync(
    VkCommandBuffer cmd,
    VkSemaphore waitSemaphore,
    uint64_t waitValue,
    VkSemaphore signalSemaphore,
    uint64_t signalValue
) {
    if (!device_ || !queue_) {
        return VK_ERROR_DEVICE_LOST;
    }

    VkTimelineSemaphoreSubmitInfo timelineSubmitInfo = {};
    timelineSubmitInfo.sType = VK_STRUCTURE_TYPE_TIMELINE_SEMAPHORE_SUBMIT_INFO;
    timelineSubmitInfo.waitSemaphoreValueCount = 1;
    timelineSubmitInfo.pWaitSemaphoreValues = &waitValue;
    timelineSubmitInfo.signalSemaphoreValueCount = 1;
    timelineSubmitInfo.pSignalSemaphoreValues = &signalValue;

    VkPipelineStageFlags waitStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;

    VkSubmitInfo submitInfo = {};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.pNext = &timelineSubmitInfo;
    submitInfo.waitSemaphoreCount = 1;
    submitInfo.pWaitSemaphores = &waitSemaphore;
    submitInfo.pWaitDstStageMask = &waitStage;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &cmd;
    submitInfo.signalSemaphoreCount = 1;
    submitInfo.pSignalSemaphores = &signalSemaphore;

    VkResult result = vkQueueSubmit(queue_, 1, &submitInfo, VK_NULL_HANDLE);

    if (result == VK_SUCCESS) {
        ZEROCOPY_LOG_DEBUG("[{}] Submit (wait=0x{:x}[{}], signal=0x{:x}[{}])",
            TAG, waitSemaphore, waitValue, signalSemaphore, signalValue);
    } else {
        ZEROCOPY_LOG_ERROR("[{}] Submit failed: {}", TAG, result);
    }

    return result;
}
```

---

## 信号量状态检查

```cpp
bool AsyncFrameSynchronizer::checkSemaphoreStatus(VkSemaphore semaphore, uint64_t expectedValue) {
    if (!device_) {
        return false;
    }

    uint64_t currentValue = 0;
    VkResult result = vkGetSemaphoreCounterValue(device_, semaphore, &currentValue);

    if (result != VK_SUCCESS) {
        return false;
    }

    return currentValue >= expectedValue;
}
```

---

## 等待信号量

```cpp
VkResult AsyncFrameSynchronizer::waitForSemaphore(
    VkSemaphore semaphore,
    uint64_t value,
    uint64_t timeoutNs,
    bool* outTimedOut
) {
    if (!device_) {
        return VK_ERROR_DEVICE_LOST;
    }

    VkSemaphoreWaitInfo waitInfo = {};
    waitInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_WAIT_INFO;
    waitInfo.semaphoreCount = 1;
    waitInfo.pSemaphores = &semaphore;
    waitInfo.pValues = &value;

    VkResult result = vkWaitSemaphores(device_, &waitInfo, timeoutNs);

    if (outTimedOut) {
        *outTimedOut = (result == VK_TIMEOUT);
    }

    return result;
}
```

---

## 清理

```cpp
void AsyncFrameSynchronizer::cleanup() {
    std::lock_guard<std::mutex> lock(mutex_);

    ZEROCOPY_LOG_INFO("[{}] Cleaning up", TAG);

    timingHistory_.clear();
    resetStatistics();

    device_ = VK_NULL_HANDLE;
    queue_ = VK_NULL_HANDLE;
}
```

---

## 时间线语义特点

| 特性 | 说明 |
|------|------|
| 支持增量递增 | 信号值可以递增而非重置 |
| CPU/GPU 同步 | 支持跨 API 同步 |
| 超时支持 | 支持带超时的等待 |
| 无内核卷 | 比栅栏更高效 |

---

## 使用示例

```cpp
// 创建同步器
AsyncFrameSynchronizer synchronizer;
synchronizer.initialize(device, physicalDevice, queue);

// 创建信号量
VkSemaphore waitSemaphore;
VkSemaphore signalSemaphore;
synchronizer.createTimelineSemaphore(&waitSemaphore);
synchronizer.createTimelineSemaphore(&signalSemaphore);

// 提交命令
uint64_t waitValue = frameCount;
uint64_t signalValue = frameCount + 1;

synchronizer.submitAsync(
    commandBuffer,
    waitSemaphore, waitValue,
    signalSemaphore, signalValue
);

// 检查状态
if (synchronizer.checkSemaphoreStatus(waitSemaphore, waitValue)) {
    // 信号量已达到期望值
}

// 等待完成
bool timedOut;
synchronizer.waitForSemaphore(signalSemaphore, signalValue, 1000000000ULL, &timedOut);

// 清理
synchronizer.cleanup();
```

---

## 相关文档

- [帧同步机制](frame-sync.md)
- [自旋锁](spinlock.md)
- [Vulkan 后端实现](../06_Vulkan_Backend/vulkan-backend-impl.md)
