---
name: "formatting"
description: "原子技能：如何格式化代码。包含缩进、空格、换行、注释、排版规则。适用于所有代码编写场景，提高代码可读性和一致性。"
---

# 如何格式化代码

这是量子技能中的"代码格式化"原子能力，专注于代码排版和视觉组织。

## 核心原则

### 1. 格式化重要性

**为什么格式化重要**：

| 方面 | 好处 |
|------|------|
| **可读性** | 快速理解代码意图 |
| **可维护性** | 降低维护成本 |
| **协作性** | 团队代码风格统一 |
| **调试性** | 更容易定位问题 |
| **代码审查** | 减少审查噪音 |

**格式化原则**：

```
格式化四要素：
┌─────────────────────────────────┐
│ 一致性  - 全项目统一风格        │
├─────────────────────────────────┤
│ 清晰性  - 结构层次分明          │
├─────────────────────────────────┤
│ 简洁性  - 避免过度空白          │
├─────────────────────────────────┤
│ 习惯性  - 遵循语言惯例          │
└─────────────────────────────────┘
```

### 2. 基础格式化规则

#### 规则 1：缩进

**缩进标准**：

```cpp
// ✅ 标准：4 空格缩进（C++/Java 惯例）
void function() {
    if (condition) {
        doSomething();
    }
}

// ❌ 错误：Tab 或不一致缩进
void function() {
  if (condition) {
    doSomething();
  }
}

// ✅ 替代：2 空格缩进（Python 惯例）
def function():
  if condition:
    do_something()
```

**嵌套缩进**：

```cpp
// ✅ 正确：清晰展示嵌套层级
void processData(const Data& data) {
    if (data.isValid()) {
        for (const auto& item : data.items) {
            if (item.isEnabled()) {
                transform(item);
            }
        }
    }
}

// ❌ 错误：过度嵌套
void processData(const Data& data) {
    if (data.isValid()) {
        for (const auto& item : data.items) {
            if (item.isEnabled()) {
                transform(item);
            }
        }
    }
}
```

#### 规则 2：行长度

**行长度限制**：

```cpp
// ✅ 建议：每行不超过 80-120 字符
void initialize(const VulkanDeviceConfig& config) {
    createPhysicalDevice(config.physicalDevice);
}

// ❌ 过长：需要拆分
void initialize(const VulkanDeviceConfig& config, VkSurfaceKHR surface, uint32_t width, uint32_t height) {
    createPhysicalDevice(config.physicalDevice);
}

// ✅ 正确：参数分行对齐
void initialize(
    const VulkanDeviceConfig& config,
    VkSurfaceKHR surface,
    uint32_t width,
    uint32_t height
) {
    createPhysicalDevice(config.physicalDevice);
}
```

**长函数调用**：

```cpp
// ✅ 参数分行（2-4 个参数）
vkCreateImageView(
    device,
    &imageViewInfo,
    nullptr,
    &imageView
);

// ✅ 参数分行（多个相关参数）
VkPipelineVertexInputStateCreateInfo vertexInputInfo{};
vertexInputInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
vertexInputInfo.vertexBindingDescriptionCount = 1;
vertexInputInfo.vertexAttributeDescriptionCount = static_cast<uint32_t>(attributes.size());
```

#### 规则 3：空格使用

**空格位置**：

```cpp
// ✅ 操作符周围空格
int sum = a + b;
int product = x * y;
bool isEqual = (a == b);

// ❌ 错误：无空格
int sum=a+b;
int product=x*y;

// ✅ 逗号后空格
void process(int a, int b, int c);

// ❌ 错误：逗号前空格
void process(int a , int b , int c);

// ✅ 指针/引用符号
int* pointer = &value;
const Config& config = getConfig();
void process(int* data, const Config& config);

// ❌ 错误：符号紧贴类型
int *pointer = &value;
```

**控制语句**：

```cpp
// ✅ if/while/for 关键字后空格
if (condition) {
    // ...
}

while (iterator.hasNext()) {
    // ...
}

for (int i = 0; i < size; ++i) {
    // ...
}

// ❌ 错误：括号紧贴关键字
if(condition) {
    // ...
}
```

#### 规则 4：空行使用

**空行分隔**：

```cpp
class VulkanPipeline {
public:
    // 构造函数和析构函数
    VulkanPipeline();
    ~VulkanPipeline();
    
    // 初始化方法
    bool initialize();
    void shutdown();
    
    // 核心功能
    bool create(const PipelineConfig& config);
    void bind();
    
    // 查询方法
    bool isValid() const { return pipeline_ != VK_NULL_HANDLE; }
    
private:
    // 成员变量
    VkPipeline pipeline_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
};
```

**逻辑段落**：

```cpp
// ✅ 逻辑段落用空行分隔
bool initialize() {
    // 创建实例
    VkApplicationInfo appInfo{};
    appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    appInfo.pApplicationName = "FSR4 App";
    
    VkInstanceCreateInfo instanceInfo{};
    instanceInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    instanceInfo.pApplicationInfo = &appInfo;
    
    if (vkCreateInstance(&instanceInfo, nullptr, &instance_) != VK_SUCCESS) {
        return false;
    }
    
    // 选择物理设备
    uint32_t deviceCount = 0;
    vkEnumeratePhysicalDevices(instance_, &deviceCount, nullptr);
    
    if (deviceCount == 0) {
        return false;
    }
    
    // 创建设备
    VkPhysicalDevice physicalDevices[deviceCount];
    vkEnumeratePhysicalDevices(instance_, &deviceCount, physicalDevices);
    
    // 选择第一个支持 Vulkan 1.1 的设备
    for (uint32_t i = 0; i < deviceCount; ++i) {
        VkPhysicalDeviceProperties properties;
        vkGetPhysicalDeviceProperties(physicalDevices[i], &properties);
        
        if (properties.apiVersion >= VK_API_VERSION_1_1) {
            physicalDevice_ = physicalDevices[i];
            break;
        }
    }
    
    return physicalDevice_ != VK_NULL_HANDLE;
}
```

### 3. C++ 特定格式化

#### 类格式化

```cpp
// ✅ 标准类格式
class VulkanBackend {
public:
    VulkanBackend();
    ~VulkanBackend();
    
    bool initialize();
    void shutdown();
    
    VkDevice getDevice() const { return device_; }
    
private:
    bool createInstance();
    bool createDevice();
    bool createCommandPool();
    
    VkInstance instance_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
};
```

#### 命名空间格式化

```cpp
// ✅ 命名空间格式
namespace fsr4 {
namespace vulkan {

class Backend {
public:
    Backend();
    ~Backend();
    
private:
    VkDevice device_ = VK_NULL_HANDLE;
};

} // namespace vulkan
} // namespace fsr4
```

#### 枚举格式化

```cpp
// ✅ 枚举格式
enum class ErrorCode {
    Success = 0,
    InvalidParameter = 1,
    OutOfMemory = 2,
    DeviceLost = 3,
    InitializationFailed = 4
};

// ✅ 位标志枚举
enum class QueueFlags {
    None = 0,
    Graphics = 1 << 0,
    Compute = 1 << 1,
    Transfer = 1 << 2,
    SparseBinding = 1 << 3
};
```

#### 初始化列表

```cpp
// ✅ 构造函数的初始化列表
class Pipeline {
public:
    Pipeline(VkDevice device, VkPipelineLayout layout)
        : device_(device)
        , layout_(layout)
        , pipeline_(VK_NULL_HANDLE)
    {
    }
    
private:
    VkDevice device_;
    VkPipelineLayout layout_;
    VkPipeline pipeline_;
};

// ✅ 统一初始化（C++11）
Config config{
    .device = VK_NULL_HANDLE,
    .width = 1920,
    .height = 1080,
    .enabled = true
};
```

### 4. 代码块格式化

#### 大括号位置

**BSD 风格（常用）**：

```cpp
if (condition) {
    doSomething();
} else {
    doOther();
}
```

**Linux 风格**：

```cpp
if (condition)
{
    doSomething();
}
else
{
    doOther();
}
```

**单行语句**：

```cpp
// ✅ 可以省略大括号
if (condition)
    doSomething();

// ❌ 但要注意陷阱
if (condition)
    doSomething();
    doOther();  // ❌ 这行不在 if 内！
```

#### Switch 格式化

```cpp
// ✅ 标准 switch 格式
switch (errorCode) {
    case ErrorCode::Success:
        return true;
        
    case ErrorCode::InvalidParameter:
        logError("Invalid parameter");
        return false;
        
    case ErrorCode::OutOfMemory:
        logError("Out of memory");
        return false;
        
    default:
        logError("Unknown error");
        return false;
}
```

### 5. 注释格式化

#### 行内注释

```cpp
// ✅ 注释在代码上方或右侧
// 计算视图矩阵
glm::mat4 viewMatrix = camera.getViewMatrix();

glm::mat4 projectionMatrix = camera.getProjectionMatrix();  // 投影矩阵

// ❌ 注释位置混乱
glm::mat4 viewMatrix = camera.getViewMatrix();  
// 计算视图矩阵

glm::mat4 projectionMatrix = camera.getProjectionMatrix();
```

#### 多行注释

```cpp
// ✅ 多行注释格式
/**
 * 创建 Vulkan 图像视图
 * 
 * @param image 源图像
 * @param format 图像格式
 * @return 图像视图，失败返回 VK_NULL_HANDLE
 */
VkImageView createImageView(VkImage image, VkFormat format) {
    VkImageViewCreateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    info.image = image;
    info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    info.format = format;
    // ... 其他配置
    
    VkImageView view;
    if (vkCreateImageView(device_, &info, nullptr, &view) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }
    
    return view;
}
```

#### TODO 注释

```cpp
// ✅ TODO 注释格式
// TODO(username): 实现性能优化
// FIXME: 修复内存泄漏问题
// NOTE: 这里的实现依赖于 Vulkan 1.2
// WARNING: 不要在多线程环境下调用此方法
```

## 自动格式化工具

### 1. clang-format（C++）

**配置文件**：

```yaml
# .clang-format
BasedOnStyle: LLVM
IndentWidth: 4
ColumnLimit: 100
PointerAlignment: Left
AccessModifierOffset: -4
NamespaceIndentation: None
BreakBeforeBraces: Attach

AlignConsecutiveAssignments: true
AlignConsecutiveDeclarations: true
AlignTrailingComments: true
AllowShortFunctionsOnASingleLine: Empty
AllowShortIfStatementsOnASingleLine: false
IndentCaseLabels: true
SpaceAfterCStyleCast: false
SpaceBeforeParens: ControlStatements
```

**使用**：

```bash
# 格式化单个文件
clang-format -i source.cpp

# 检查格式（CI 使用）
clang-format --dry-run -Werror source.cpp

# 格式化整个目录
find . -name '*.cpp' -o -name '*.h' | xargs clang-format -i
```

### 2. astyle（C/C++）

```bash
# 格式化所有源文件
astyle --style=linux \
       --indent=spaces=4 \
       --indent-classes \
       --indent-switches \
       --indent-cases \
       --minify-conditions \
       *.cpp *.h
```

### 3. EditorConfig

**.editorconfig**：

```ini
# EditorConfig
root = true

[*.{cpp,h,hpp}]
charset = utf-8
end_of_line = lf
insert_final_newline = true
trim_trailing_whitespace = true

indent_style = space
indent_size = 4

[*.md]
trim_trailing_whitespace = false
```

## 常见错误与避免

### ❌ 错误 1：不一致的缩进

```cpp
// ❌ 错误：Tab 和空格混用
void function() {
    if (condition) {
•   •   doSomething();  // • = Tab
    }
}

// ✅ 正确：只用空格
void function() {
    if (condition) {
        doSomething();  // 4 spaces
    }
}
```

### ❌ 错误 2：过度空行

```cpp
// ❌ 错误：过多空行
bool initialize() {


    VkInstanceCreateInfo info{};


    if (vkCreateInstance(&info, nullptr, &instance_) != VK_SUCCESS) {


        return false;


    }


    return true;
}

// ✅ 正确：适度空行
bool initialize() {
    VkInstanceCreateInfo info{};
    
    if (vkCreateInstance(&info, nullptr, &instance_) != VK_SUCCESS) {
        return false;
    }
    
    return true;
}
```

### ❌ 错误 3：参数对齐混乱

```cpp
// ❌ 错误：无规律的参数对齐
void createImage(VkImageCreateInfo* pInfo,
        VkDeviceMemory memory, VkImage *pImage,
    VkFormat format, uint32_t width, uint32_t height
    ) {

// ✅ 正确：统一对齐
void createImage(
    VkImageCreateInfo* pInfo,
    VkDeviceMemory memory,
    VkImage* pImage,
    VkFormat format,
    uint32_t width,
    uint32_t height
) {
```

### ❌ 错误 4：过长函数

```cpp
// ❌ 错误：过长的函数
bool initialize() {
    // 100+ 行代码
    
    // 设备创建
    // 内存分配
    // 资源创建
    // 配置初始化
    // 状态检查
    // ...
}

// ✅ 正确：拆分成小函数
bool initialize() {
    if (!createInstance()) return false;
    if (!pickPhysicalDevice()) return false;
    if (!createLogicalDevice()) return false;
    if (!allocateMemory()) return false;
    if (!createResources()) return false;
    
    initialized_ = true;
    return true;
}
```

### ❌ 错误 5：忽略行长度限制

```cpp
// ❌ 错误：超长行
VkSubmitInfo submitInfo{VK_STRUCTURE_TYPE_SUBMIT_INFO, nullptr, 0, nullptr, nullptr, 1, &commandBuffer, 0, nullptr};

// ✅ 正确：分行
VkSubmitInfo submitInfo{};
submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
submitInfo.commandBufferCount = 1;
submitInfo.pCommandBuffers = &commandBuffer;
```

## 验证清单

格式化代码后，检查：

- [ ] 缩进一致（4 空格或项目规定）？
- [ ] 行长度合理（≤120 字符）？
- [ ] 空格使用正确（操作符、逗号后）？
- [ ] 空行使用适度（逻辑段落分隔）？
- [ ] 大括号位置统一（BSD 或 Linux 风格）？
- [ ] 注释格式规范（位置、风格）？
- [ ] 参数对齐一致（如果使用）？
- [ ] 命名空间缩进正确？
- [ ] 头文件保护宏格式正确？
- [ ] 文件末尾有空行？

## 应用场景

### 场景 1：格式化 Vulkan 管线配置

```cpp
// ❌ 未格式化：难以阅读
VkGraphicsPipelineCreateInfo pipelineInfo{};
pipelineInfo.sType=VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;pipelineInfo.stageCount=2;pipelineInfo.pStages=shaderStages;pipelineInfo.pVertexInputState=&vertexInputInfo;pipelineInfo.pInputAssemblyState=&inputAssembly;pipelineInfo.pViewportState=&viewportState;pipelineInfo.pRasterizationState=&rasterizer;pipelineInfo.pMultisampleState=&multisampling;pipelineInfo.pColorBlendState=&colorBlending;pipelineInfo.layout=pipelineLayout;pipelineInfo.renderPass=renderPass;pipelineInfo.subpass=0;

// ✅ 已格式化：清晰易读
VkGraphicsPipelineCreateInfo pipelineInfo{};
pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
pipelineInfo.stageCount = 2;
pipelineInfo.pStages = shaderStages;
pipelineInfo.pVertexInputState = &vertexInputInfo;
pipelineInfo.pInputAssemblyState = &inputAssembly;
pipelineInfo.pViewportState = &viewportState;
pipelineInfo.pRasterizationState = &rasterizer;
pipelineInfo.pMultisampleState = &multisampling;
pipelineInfo.pColorBlendState = &colorBlending;
pipelineInfo.layout = pipelineLayout;
pipelineInfo.renderPass = renderPass;
pipelineInfo.subpass = 0;
```

### 场景 2：格式化复杂的初始化

```cpp
// ✅ Vulkan 扩展特性初始化
VkPhysicalDeviceFeatures2 deviceFeatures{};
deviceFeatures.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;

VkPhysicalDeviceVulkan11Features features11{};
features11.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_11_FEATURES;
deviceFeatures.pNext = &features11;

VkPhysicalDeviceVulkan12Features features12{};
features12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_12_FEATURES;
features12.pNext = &features11;
features12.bufferDeviceAddress = VK_TRUE;
features12.descriptorIndexing = VK_TRUE;

vkGetPhysicalDeviceFeatures2(physicalDevice_, &deviceFeatures);
```

## 进阶技巧

### 1. 条件表达式格式化

```cpp
// ✅ 简单三元表达式
auto result = (condition) ? value1 : value2;

// ✅ 复杂三元表达式（分行）
auto result = (longCondition) 
    ? computeValue1()
    : computeValue2();

// ✅ if-else 链（对齐）
if (type == Type::A) {
    handleA();
} else if (type == Type::B) {
    handleB();
} else if (type == Type::C) {
    handleC();
} else {
    handleDefault();
}
```

### 2. Lambda 表达式格式化

```cpp
// ✅ 标准 lambda
auto lambda = [](int x, int y) {
    return x + y;
};

// ✅ 捕获列表
auto lambda = [=](int value) {
    return value + captured_;
};

// ✅ 复杂 lambda（分行）
vkEnumerateInstanceExtensionProperties(
    nullptr,
    &count,
    nullptr
);

// 获取扩展列表
std::vector<VkExtensionProperties> extensions(count);
vkEnumerateInstanceExtensionProperties(
    nullptr,
    &count,
    extensions.data()
);
```

### 3. 模板格式化

```cpp
// ✅ 类模板
template<typename T>
class Container {
public:
    void add(const T& item);
    T get(size_t index) const;
    
private:
    std::vector<T> items_;
};

// ✅ 函数模板
template<typename T>
T maximum(const T& a, const T& b) {
    return (a > b) ? a : b;
}

// ✅ 特化模板
template<>
class Container<bool> {
public:
    void add(bool item);
    size_t countTrue() const;
};
```

## 总结

代码格式化的关键：

1. **统一性** - 全项目风格一致
2. **可读性** - 结构清晰、层次分明
3. **简洁性** - 避免过度空白
4. **习惯性** - 遵循语言惯例
5. **工具化** - 使用自动格式化工具
6. **团队化** - 统一团队的代码规范
7. **自动化** - CI/CD 集成格式检查
8. **渐进式** - 从新代码开始，逐步改造旧代码

这就是"量子技能"的原子能力之一：如何格式化代码。
