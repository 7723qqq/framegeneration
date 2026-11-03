---
name: "null-safety"
description: "原子技能：如何避免空指针。包含空指针检查、智能指针、引用语义、防御性编程。适用于所有C++代码编写，尤其是Vulkan和Native开发。"
---

# 如何避免空指针

这是量子技能中的"空指针安全"原子能力，专注于防止空指针解引用和资源泄漏。

## 核心原则

### 1. 空指针的危害

**空指针解引用的后果**：
- ✅ 程序崩溃（Segmentation Fault）
- ✅ 未定义行为（Undefined Behavior）
- ✅ 安全漏洞（缓冲区溢出）
- ✅ 数据损坏（野指针写入）

**Vulkan 中的空指针场景**：

```cpp
// 场景 1：VK_NULL_HANDLE vs nullptr
VkDevice device = VK_NULL_HANDLE;  // Vulkan 句柄空值
VkDevice* pDevice = nullptr;         // C++ 指针空值

vkDestroyDevice(device, nullptr);   // ✅ 安全：VK 函数检查 VK_NULL_HANDLE
device->destroy();                   // ❌ 崩溃：尝试解引用 VK_NULL_HANDLE

// 场景 2：Vulkan 对象的空值
VkImage image = VK_NULL_HANDLE;     // 初始化为空
if (image != VK_NULL_HANDLE) {       // ✅ 正确检查
    vkDestroyImage(device, image, nullptr);
}

// 场景 3：智能指针的空值
std::unique_ptr<Device> device;
if (device) {                        // ✅ 隐式转换检查
    device->destroy();
}
```

### 2. 防御性编程策略

**策略层级**：

```
防御层级：
┌─────────────────────────────┐
│ L5: 使用智能指针            │  ← 最高安全级别
├─────────────────────────────┤
│ L4: 引用代替指针            │
├─────────────────────────────┤
│ L3: 显式空值检查            │
├─────────────────────────────┤
│ L2: 断言验证               │
├─────────────────────────────┤
│ L1: 构造函数初始化          │  ← 基础防御
└─────────────────────────────┘
```

**防御原则**：

```cpp
// L1: 构造函数初始化
class VulkanDevice {
private:
    VkDevice device_ = VK_NULL_HANDLE;  // ✅ 默认初始化
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
};

// L2: 断言验证
void processImage(VkImage image) {
    assert(image != VK_NULL_HANDLE && "Image must be valid");
    // 继续处理
}

// L3: 显式检查
bool createImage(VkImage* pImage) {
    if (pImage == nullptr) {              // ✅ 检查指针本身
        return false;
    }
    
    VkImageCreateInfo info{};
    // ... 配置
    
    VkImage image;
    VkResult result = vkCreateImage(device_, &info, nullptr, &image);
    
    if (result != VK_SUCCESS) {
        return false;
    }
    
    *pImage = image;                       // 安全赋值
    return true;
}

// L4: 引用代替指针（优先使用）
class Pipeline {
public:
    // ✅ 使用引用：调用者保证非空
    void setDevice(VkDevice& device) {
        device_ = device;
    }
    
    // ❌ 避免使用：需要额外检查
    void setDevice(VkDevice* device) {
        if (device) {
            device_ = *device;
        }
    }
    
private:
    VkDevice device_ = VK_NULL_HANDLE;
};

// L5: 智能指针（最佳实践）
class ResourceManager {
public:
    using DevicePtr = std::unique_ptr<VkDevice_T, decltype([](VkDevice d) {
        vkDestroyDevice(d, nullptr);
    })>;
    
    bool createDevice() {
        device_ = DevicePtr(new VkDevice_T(), [](VkDevice d) {
            vkDestroyDevice(d, nullptr);
        });
        return device_ != nullptr;
    }
    
private:
    DevicePtr device_;
};
```

## 防御性检查模式

### 模式 1：Guard Clause（卫语句）

**适用场景**：函数入口检查

```cpp
// ❌ 错误：嵌套检查
bool initialize() {
    if (instance_ != nullptr) {
        if (instance_->isValid()) {
            if (createResources()) {
                return true;
            }
        }
    }
    return false;
}

// ✅ 正确：卫语句
bool initialize() {
    if (instance_ == nullptr) {
        return false;
    }
    
    if (!instance_->isValid()) {
        return false;
    }
    
    if (!createResources()) {
        return false;
    }
    
    return true;
}

// ✅ 更好的卫语句（提前返回并记录）
bool initialize() {
    if (instance_ == nullptr) {
        logError("Instance not created");
        return false;
    }
    
    if (!instance_->isValid()) {
        logError("Instance validation failed");
        return false;
    }
    
    if (!createResources()) {
        logError("Resource creation failed");
        return false;
    }
    
    return true;
}
```

### 模式 2：Early Return（提前返回）

**适用场景**：条件不满足时立即退出

```cpp
// ❌ 错误：单一退出点
Result processData(Data* data) {
    Result result;
    
    if (data != nullptr) {
        if (validate(data)) {
            if (transform(data)) {
                result = Result::Success;
            } else {
                result = Result::TransformFailed;
            }
        } else {
            result = Result::ValidationFailed;
        }
    } else {
        result = Result::InvalidInput;
    }
    
    return result;
}

// ✅ 正确：提前返回
Result processData(Data* data) {
    if (data == nullptr) {
        return Result::InvalidInput;
    }
    
    if (!validate(data)) {
        return Result::ValidationFailed;
    }
    
    if (!transform(data)) {
        return Result::TransformFailed;
    }
    
    return Result::Success;
}
```

### 模式 3：nullptr 检查与日志

**适用场景**：调试和错误追踪

```cpp
bool VulkanBackend::createImageView(VkImage image, VkImageView* pView) {
    // 检查输入参数
    if (image == VK_NULL_HANDLE) {
        logError("createImageView: image is VK_NULL_HANDLE");
        return false;
    }
    
    if (pView == nullptr) {
        logError("createImageView: pView pointer is nullptr");
        return false;
    }
    
    // 创建 ImageView
    VkImageViewCreateInfo createInfo{};
    createInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    createInfo.image = image;
    // ... 其他配置
    
    VkImageView view;
    VkResult result = vkCreateImageView(device_, &createInfo, nullptr, &view);
    
    if (result != VK_SUCCESS) {
        logError("vkCreateImageView failed: {}", vkResultToString(result));
        return false;
    }
    
    *pView = view;
    return true;
}
```

### 模式 4：断言 vs 运行时检查

**适用场景**：区分开发期和运行期检查

```cpp
class Pipeline {
public:
    void bind() {
        // 断言：开发期发现错误（Release 会被优化掉）
        assert(device_ != VK_NULL_HANDLE && "Device must be set before binding");
        assert(pipeline_ != VK_NULL_HANDLE && "Pipeline must be created");
        
        vkCmdBindPipeline(commandBuffer_, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);
    }
    
private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;
};

// 运行时检查：生产环境也需要
bool Pipeline::create(const PipelineConfig& config) {
    // 运行时检查（生产环境）
    if (config.device == VK_NULL_HANDLE) {
        logError("Invalid device");
        return false;
    }
    
    if (config.renderPass == VK_NULL_HANDLE) {
        logError("Invalid render pass");
        return false;
    }
    
    // ... 创建逻辑
}
```

## 智能指针使用

### 1. unique_ptr（独占所有权）

**适用场景**：单个对象的所有权

```cpp
// Vulkan 资源管理
class ResourceManager {
public:
    // 创建 Vulkan 对象
    bool createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkBuffer* pBuffer) {
        VkBufferCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        info.size = size;
        info.usage = usage;
        info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        
        VkResult result = vkCreateBuffer(device_, &info, nullptr, pBuffer);
        if (result != VK_SUCCESS) {
            return false;
        }
        
        // 记录以便后续销毁
        buffers_.push_back(*pBuffer);
        return true;
    }
    
    // 销毁所有资源
    void cleanup() {
        for (VkBuffer buffer : buffers_) {
            vkDestroyBuffer(device_, buffer, nullptr);
        }
        buffers_.clear();
    }
    
private:
    std::vector<VkBuffer> buffers_;  // 手动跟踪
};
```

**改进版本（使用 unique_ptr）**：

```cpp
class ResourceManager {
public:
    struct BufferDeleter {
        VkDevice device;
        void operator()(VkBuffer buffer) const {
            vkDestroyBuffer(device, buffer, nullptr);
        }
    };
    
    using UniqueBuffer = std::unique_ptr<VkBuffer_T, BufferDeleter>;
    
    UniqueBuffer createBuffer(VkDeviceSize size, VkBufferUsageFlags usage) {
        VkBufferCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        info.size = size;
        info.usage = usage;
        
        VkBuffer buffer;
        if (vkCreateBuffer(device_, &info, nullptr, &buffer) != VK_SUCCESS) {
            return nullptr;
        }
        
        return UniqueBuffer(buffer, BufferDeleter{device_});
    }
    
private:
    VkDevice device_;
};
```

### 2. shared_ptr（共享所有权）

**适用场景**：多个对象共享同一资源

```cpp
// 共享 Vulkan Device
class SharedDevice {
public:
    SharedDevice() {
        VkDeviceCreateInfo info{};
        // ... 配置
        
        vkCreateDevice(physicalDevice_, &info, nullptr, &device_);
    }
    
    ~SharedDevice() {
        if (device_) {
            vkDestroyDevice(device_, nullptr);
        }
    }
    
    VkDevice get() const { return device_; }
    
private:
    VkDevice device_ = VK_NULL_HANDLE;
};

// 多个组件共享同一个 Device
class CommandBuffer {
public:
    CommandBuffer(std::shared_ptr<SharedDevice> device)
        : device_(std::move(device)) {}
    
    bool create() {
        if (!device_ || device_->get() == VK_NULL_HANDLE) {
            return false;
        }
        
        VkCommandBufferAllocateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        info.commandPool = commandPool_;
        info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        info.commandBufferCount = 1;
        
        return vkAllocateCommandBuffers(device_->get(), &info, &buffer_) == VK_SUCCESS;
    }
    
private:
    std::shared_ptr<SharedDevice> device_;  // 共享所有权
    VkCommandBuffer buffer_ = VK_NULL_HANDLE;
};
```

### 3. weak_ptr（打破循环引用）

**适用场景**：观察者模式、缓存

```cpp
class Device {
public:
    using CommandPoolPtr = std::shared_ptr<CommandPool>;
    
    CommandPoolPtr createCommandPool() {
        auto pool = std::make_shared<CommandPool>(device_);
        pool->init();
        pools_.push_back(pool);
        return pool;
    }
    
    // 清理失效的池
    void cleanupStalePools() {
        pools_.erase(
            std::remove_if(pools_.begin(), pools_.end(),
                [](const CommandPoolPtr& pool) {
                    return pool.use_count() == 1;  // 只有 Device 持有
                }),
            pools_.end()
        );
    }
    
private:
    std::vector<CommandPoolPtr> pools_;
};

class CommandPool {
public:
    explicit CommandPool(VkDevice device) : device_(device) {}
    
    void init() {
        VkCommandPoolCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        info.queueFamilyIndex = 0;
        
        vkCreateCommandPool(device_, &info, nullptr, &pool_);
    }
    
    ~CommandPool() {
        if (pool_) {
            vkDestroyCommandPool(device_, pool_, nullptr);
        }
    }
    
private:
    VkDevice device_;
    VkCommandPool pool_ = VK_NULL_HANDLE;
};
```

## 常见错误与避免

### ❌ 错误 1：忽略 VK_NULL_HANDLE

```cpp
// ❌ 错误：假设 Vulkan 句柄总是有效
void render(VkImageView view) {
    vkCmdBindDescriptorSets(commandBuffer_, ..., 1, &view, ...);
}

// ✅ 正确：检查句柄
void render(VkImageView view) {
    if (view == VK_NULL_HANDLE) {
        return;  // 或抛出异常
    }
    vkCmdBindDescriptorSets(commandBuffer_, ..., 1, &view, ...);
}
```

### ❌ 错误 2：空指针解引用

```cpp
// ❌ 错误：直接使用指针
void process(VkBuffer* buffer) {
    vkDestroyBuffer(device_, *buffer, nullptr);  // ❌ buffer 可能为 nullptr
}

// ✅ 正确：检查指针本身
void process(VkBuffer* buffer) {
    if (buffer == nullptr) {
        return;
    }
    if (*buffer != VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, *buffer, nullptr);
    }
}
```

### ❌ 错误 3：函数返回后访问已释放资源

```cpp
// ❌ 错误：返回悬空引用
const VkBuffer& getBuffer() {
    VkBuffer buffer;
    createBuffer(&buffer);
    return buffer;  // ❌ 返回局部变量的引用
}

// ✅ 正确：使用智能指针
std::unique_ptr<VkBuffer, BufferDeleter> getBuffer() {
    VkBuffer buffer;
    if (!createBuffer(&buffer)) {
        return nullptr;
    }
    return std::unique_ptr<VkBuffer, BufferDeleter>(buffer, ...);
}
```

### ❌ 错误 4：内存泄漏

```cpp
// ❌ 错误：忘记释放
bool init() {
    VkBuffer buffer;
    if (!createBuffer(&buffer)) {
        return false;
    }
    
    if (!doSomething(buffer)) {
        return false;  // ❌ buffer 未释放
    }
    
    destroyBuffer(buffer);
    return true;
}

// ✅ 正确：使用 RAII
bool init() {
    auto buffer = createManagedBuffer();
    if (!buffer) {
        return false;
    }
    
    if (!doSomething(buffer.get())) {
        return false;  // ✅ buffer 自动释放
    }
    
    return true;
}
```

### ❌ 错误 5：双重释放

```cpp
// ❌ 错误：手动和自动双重释放
void cleanup() {
    vkDestroyBuffer(device_, buffer_, nullptr);  // 第一次释放
    // ...
    delete buffer_;                             // ❌ 第二次释放（如果 buffer_ 是 new 的）
}

// ✅ 正确：单一释放点
void cleanup() {
    if (buffer_ != VK_NULL_HANDLE) {
        vkDestroyBuffer(device_, buffer_, nullptr);
        buffer_ = VK_NULL_HANDLE;  // 标记为已释放
    }
}
```

## 验证清单

编写代码后，检查：

- [ ] 所有指针参数都检查了？
- [ ] Vulkan 句柄都检查了 VK_NULL_HANDLE？
- [ ] 构造函数初始化了所有成员？
- [ ] 析构函数释放了所有资源？
- [ ] 使用了智能指针？
- [ ] 引用语义优于指针（当适用时）？
- [ ] 有明确的错误处理路径？
- [ ] 资源获取和释放配对？
- [ ] 没有悬空引用/指针？
- [ ] 单元测试覆盖了空指针场景？

## 应用场景

### 场景 1：Vulkan 命令缓冲安全使用

```cpp
class CommandBuffer {
public:
    // ✅ 输入参数检查
    bool begin(VkCommandBufferBeginInfo* pBeginInfo) {
        if (commandBuffer_ == VK_NULL_HANDLE) {
            logError("Command buffer not created");
            return false;
        }
        
        if (pBeginInfo == nullptr) {
            logError("Begin info is nullptr");
            return false;
        }
        
        VkResult result = vkBeginCommandBuffer(commandBuffer_, pBeginInfo);
        if (result != VK_SUCCESS) {
            logError("vkBeginCommandBuffer failed: {}", result);
            return false;
        }
        
        recording_ = true;
        return true;
    }
    
    // ✅ 隐式检查
    bool end() {
        if (!recording_) {
            logError("Command buffer not in recording state");
            return false;
        }
        
        VkResult result = vkEndCommandBuffer(commandBuffer_);
        recording_ = false;
        
        if (result != VK_SUCCESS) {
            logError("vkEndCommandBuffer failed: {}", result);
            return false;
        }
        
        return true;
    }
    
private:
    VkCommandBuffer commandBuffer_ = VK_NULL_HANDLE;
    bool recording_ = false;
};
```

### 场景 2：配置对象验证

```cpp
struct PipelineConfig {
    VkDevice device = VK_NULL_HANDLE;
    VkRenderPass renderPass = VK_NULL_HANDLE;
    std::vector<VkPipelineShaderStageCreateInfo> stages;
};

bool validatePipelineConfig(const PipelineConfig& config) {
    // ✅ 检查每个必需字段
    if (config.device == VK_NULL_HANDLE) {
        logError("Device is VK_NULL_HANDLE");
        return false;
    }
    
    if (config.renderPass == VK_NULL_HANDLE) {
        logError("Render pass is VK_NULL_HANDLE");
        return false;
    }
    
    if (config.stages.empty()) {
        logError("Shader stages are empty");
        return false;
    }
    
    for (const auto& stage : config.stages) {
        if (stage.module == VK_NULL_HANDLE) {
            logError("Shader module is VK_NULL_HANDLE");
            return false;
        }
    }
    
    return true;
}

bool createPipeline(const PipelineConfig& config) {
    // ✅ 先验证，再使用
    if (!validatePipelineConfig(config)) {
        return false;
    }
    
    // ✅ 安全创建
    VkGraphicsPipelineCreateInfo info{};
    // ... 配置
    
    VkPipeline pipeline;
    VkResult result = vkCreateGraphicsPipelines(
        config.device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline
    );
    
    return result == VK_SUCCESS;
}
```

## 进阶技巧

### 1. Contracts（契约式设计）

```cpp
// 前置条件：调用者保证
#define REQUIRES(ptr) assert(ptr != nullptr && "Precondition violated")

// 后置条件：函数保证
#define ENSURES(condition) assert(condition && "Postcondition violated")

class Buffer {
public:
    void fill(VkBuffer buffer, uint32_t value) {
        REQUIRES(buffer != VK_NULL_HANDLE);
        
        void* data;
        vkMapMemory(device_, memory_, 0, VK_WHOLE_SIZE, 0, &data);
        
        memset(data, value, size_);
        vkUnmapMemory(device_, memory_);
        
        ENSURES(filled_ == true);
    }
    
private:
    bool filled_ = false;
};
```

### 2. Optional（可选值）

```cpp
// C++17 std::optional
#include <optional>

std::optional<VkBuffer> createBuffer(VkDeviceSize size) {
    VkBuffer buffer;
    VkBufferCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    info.size = size;
    
    if (vkCreateBuffer(device_, &info, nullptr, &buffer) != VK_SUCCESS) {
        return std::nullopt;
    }
    
    return buffer;
}

// 使用
auto buffer = createBuffer(1024);
if (buffer) {
    // buffer 有值
    useBuffer(*buffer);
} else {
    // buffer 为空
    handleError();
}
```

### 3. [[nodiscard]] 属性

```cpp
// C++17：标记返回值必须被使用
class Device {
public:
    [[nodiscard]]  // ✅ 警告：如果忽略返回值，编译器警告
    VkDevice createDevice() {
        VkDevice device;
        vkCreateDevice(physicalDevice_, &info_, nullptr, &device);
        return device;
    }
};

// 使用
VkDevice device = device.createDevice();  // ✅ 正确
device.createDevice();                     // ❌ 警告：返回值被忽略
```

## 总结

避免空指针的关键：

1. **防御性编程** - 假设所有输入都可能为空
2. **初始化** - 构造函数初始化所有成员
3. **检查** - 函数入口检查所有指针参数
4. **智能指针** - 优先使用 RAII 管理资源
5. **引用** - 优先使用引用代替指针
6. **断言** - 开发期使用断言验证假设
7. **日志** - 记录错误以便调试
8. **配对** - 确保获取和释放配对
9. **单一职责** - 每个函数只做一件事
10. **测试** - 单元测试覆盖边界情况

这就是"量子技能"的原子能力之一：如何避免空指针。
