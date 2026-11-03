# 命令缓冲管理器

## 概述

`fsr3_command_buffer.cpp` 实现了 Vulkan 命令缓冲的管理，包括分配、释放和单次提交模式。

**源码位置**: `src/main/cpp/fsr3_command_buffer.cpp`

---

## 单例模式

```cpp
CommandBufferManager& CommandBufferManager::getInstance() {
    static CommandBufferManager instance;
    return instance;
}
```

---

## 初始化

```cpp
void CommandBufferManager::initialize(VkDevice device, VkCommandPool pool) {
    device_ = device;
    commandPool_ = pool;
    initialized_ = true;
}
```

---

## 分配命令缓冲

```cpp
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
```

---

## 释放命令缓冲

```cpp
void CommandBufferManager::free(VkCommandBuffer cmd) {
    if (!initialized_ || cmd == VK_NULL_HANDLE) return;
    vkFreeCommandBuffers(device_, commandPool_, 1, &cmd);
}
```

---

## 单次提交缓冲

### 开始单次缓冲

```cpp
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
```

### 结束并提交

```cpp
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

    result = vkQueueSubmit(queue, 1, &submitInfo, VK_NULL_HANDLE);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("Failed to submit queue: %s", vkResultToString(result));
    }
    result = vkQueueWaitIdle(queue);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("Failed to wait queue idle: %s", vkResultToString(result));
    }

    free(cmd);
}
```

---

## ScopedCommandBuffer  RAII 封装

```cpp
ScopedCommandBuffer::ScopedCommandBuffer(VkDevice device, VkCommandPool pool, VkQueue queue)
    : device_(device), pool_(pool), queue_(queue) {

    VkCommandBufferAllocateInfo allocInfo{};
    allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    allocInfo.commandPool = pool_;
    allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    allocInfo.commandBufferCount = 1;

    VkResult result = vkAllocateCommandBuffers(device_, &allocInfo, &commandBuffer_);
    if (result != VK_SUCCESS) {
        commandBuffer_ = VK_NULL_HANDLE;
        return;
    }

    VkCommandBufferBeginInfo beginInfo{};
    beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    result = vkBeginCommandBuffer(commandBuffer_, &beginInfo);
    if (result != VK_SUCCESS) {
        vkFreeCommandBuffers(device_, pool_, 1, &commandBuffer_);
        commandBuffer_ = VK_NULL_HANDLE;
    }
}
```

### 析构函数自动提交

```cpp
ScopedCommandBuffer::~ScopedCommandBuffer() {
    if (commandBuffer_ == VK_NULL_HANDLE) return;

    VkResult result = vkEndCommandBuffer(commandBuffer_);
    if (result != VK_SUCCESS) {
        vkFreeCommandBuffers(device_, pool_, 1, &commandBuffer_);
        return;
    }

    VkSubmitInfo submitInfo{};
    submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    submitInfo.commandBufferCount = 1;
    submitInfo.pCommandBuffers = &commandBuffer_;

    result = vkQueueSubmit(queue_, 1, &submitInfo, VK_NULL_HANDLE);
    if (result != VK_SUCCESS) {
        FSR_LOG_ERROR("Failed to submit queue: %s", vkResultToString(result));
    }
    vkQueueWaitIdle(queue_);

    vkFreeCommandBuffers(device_, pool_, 1, &commandBuffer_);
}
```

---

## 使用示例

### 手动管理

```cpp
// 获取管理器实例
CommandBufferManager& manager = CommandBufferManager::getInstance();

// 初始化
manager.initialize(device, commandPool);

// 分配命令缓冲
VkCommandBuffer cmd = manager.allocate();
if (cmd == VK_NULL_HANDLE) {
    // 处理错误
}

// 开始录制
VkCommandBufferBeginInfo beginInfo{};
beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
vkBeginCommandBuffer(cmd, &beginInfo);

// 添加命令
vkCmdPipelineBarrier(cmd, ...);

// 结束并提交
manager.endAndSubmit(cmd, queue);
```

### RAII 封装

```cpp
{
    ScopedCommandBuffer scopedCmd(device, commandPool, queue);

    if (scopedCmd.getCommandBuffer() == VK_NULL_HANDLE) {
        // 处理错误
        return;
    }

    // 添加命令 - 作用域结束自动提交
    VkCommandBuffer cmd = scopedCmd.getCommandBuffer();
    vkCmdPipelineBarrier(cmd, ...);

} // 析构函数自动结束、提交、等待完成、释放
```

---

## 命令缓冲标志

| 标志 | 说明 |
|------|------|
| `VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT` | 单次提交 |
| `VK_COMMAND_BUFFER_LEVEL_PRIMARY` | 主级命令缓冲 |
| `VK_COMMAND_BUFFER_LEVEL_SECONDARY` | 次级命令缓冲 |

---

## 相关文档

- [命令缓冲池](command-pool.md)
- [描述符池](descriptor-pool.md)
- [Vulkan 后端实现](vulkan-backend-impl.md)
