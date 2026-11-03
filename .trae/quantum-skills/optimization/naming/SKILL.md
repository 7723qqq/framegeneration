---
name: "naming"
description: "原子技能：如何命名标识符。包含变量、函数、类、文件命名规范。适用于所有代码编写场景，提高代码可读性和可维护性。"
---

# 如何命名标识符

这是量子技能中的"命名规范"原子能力，专注于变量、函数、类、文件的命名最佳实践。

## 核心原则

### 1. 命名的黄金法则

**好的命名**：

```
命名四要素：
┌────────────────────────────────────┐
│ 清晰性  - 名称表达意图，无歧义      │
├────────────────────────────────────┤
│ 简洁性  - 足够短，但不牺牲清晰度    │
├────────────────────────────────────┤
│ 一致性  - 全项目统一的命名风格      │
├────────────────────────────────────┤
│ 习惯性  - 遵循语言和领域的惯例      │
└────────────────────────────────────┘
```

**命名示例对比**：

```cpp
// ❌ 差的命名
int d;              // 什么意思？
int temp;            // 太通用
int data;            // 什么数据？
int handle;          // 什么句柄？

// ✅ 好的命名
int duration;               // 持续时间
int temperature;            // 温度
int frameCount;             // 帧计数
int deviceHandle;           // 设备句柄
```

### 2. 命名风格

#### C++ 命名风格

```cpp
// 1. 变量：小写字母 + 下划线（snake_case）
int frame_count;
int device_index;
float pixel_width;

// 2. 常量：k + 大写开头（kebab-case 变体）
const int kMaxBufferSize = 1024;
const float kPi = 3.14159f;

// 3. 函数：动词 + 名词，小写字母 + 下划线
void initialize();
void createBuffer();
bool isValid() const;
int getWidth() const;
void setWidth(int width);

// 4. 类：名词，大写字母开头（PascalCase）
class VulkanBackend {};
class CommandBuffer {};
class ResourceManager {};

// 5. 成员变量：m_ 前缀 + 小写字母 + 下划线
class Pipeline {
private:
    VkDevice m_device;
    int m_width;
    
public:
    int getWidth() const { return m_width; }
};

// 6. 静态成员：s_ 前缀
class Config {
private:
    static int s_instanceCount;
};

// 7. 命名空间：小写字母 + 下划线
namespace fsr4 {}
namespace vulkan_backend {}
namespace onnx_inference {}
```

#### Vulkan 特定命名

```cpp
// Vulkan 句柄命名规范
VkInstance instance_;
VkPhysicalDevice physicalDevice_;
VkDevice device_;
VkCommandPool commandPool_;
VkQueue graphicsQueue_;
VkBuffer buffer_;
VkImage image_;
VkImageView imageView_;
VkShaderModule shaderModule_;
VkPipelineLayout pipelineLayout_;
VkPipeline pipeline_;
VkRenderPass renderPass_;
VkFramebuffer framebuffer_;
VkSemaphore semaphore_;
VkFence fence_;

// Vulkan 结构体命名
VkInstanceCreateInfo instanceCreateInfo_;
VkDeviceCreateInfo deviceCreateInfo_;
VkBufferCreateInfo bufferCreateInfo_;

// Vulkan 描述符命名
VkDescriptorSetLayout descriptorSetLayout_;
VkDescriptorPool descriptorPool_;
VkDescriptorSet descriptorSet_;
```

## 变量命名

### 1. 基本原则

**清晰表达意图**：

```cpp
// ❌ 模糊命名
int w;
int h;
int c;
bool flag;
bool status;

// ✅ 清晰命名
int width;
int height;
int channelCount;
bool isInitialized;
bool hasError;
```

**避免缩写**：

```cpp
// ❌ 过度缩写
int cnt;
int idx;
bool isInit;
int getImgW();

// ✅ 完整命名
int count;
int index;
bool isInitialized;
int getImageWidth();
```

**使用有意义的名称**：

```cpp
// ❌ 无意义命名
int temp1;
int temp2;
std::string tmp;
std::vector<int> data;

// ✅ 有意义命名
int retryCount;
int timeoutMs;
std::string configPath;
std::vector<int> vertexIndices;
```

### 2. 布尔变量命名

**布尔变量命名模式**：

```cpp
// is + 形容词
bool isValid;
bool isEnabled;
bool isVisible;
bool isComplete;

// has + 名词
bool hasError;
bool hasChildren;
bool hasMemory;

// can + 动词
bool canRender;
bool canResize;
bool canExecute;

// should + 动词
bool shouldUpdate;
bool shouldRecompile;
bool shouldTerminate;

// 动词现在分词
bool rendering;
bool loading;
bool processing;
```

### 3. 集合变量命名

```cpp
// 复数形式表示集合
std::vector<VkImage> images_;
std::vector<VkBuffer> buffers_;
std::vector<VkQueue> queues_;
std::vector<VkFramebuffer> framebuffers_;

// 带集合类型后缀
std::vector<int> vertexIndices_;
std::vector<int> textureIds_;
std::vector<std::string> shaderPaths_;

// map 和 set
std::map<std::string, VkPipeline> pipelineCache_;
std::set<int> enabledFeatures_;
std::unordered_map<uint32_t, VkQueue> queueFamilyMap_;
```

### 4. 指针和引用命名

```cpp
// 指针命名
VkBuffer* pBuffer = nullptr;          // p 前缀表示指针
VkImage* pImages = nullptr;
const VkDevice* pDevice = device_;     // const 指针

// 智能指针
using UniqueBuffer = std::unique_ptr<VkBuffer>;
using SharedDevice = std::shared_ptr<VkDevice>;

// 引用命名（通常与变量名相同）
void process(VkBuffer& buffer) {
    // buffer 是引用
}

void process(VkBuffer* pBuffer) {
    if (pBuffer) {
        VkBuffer& buffer = *pBuffer;  // 解引用后得到引用
    }
}
```

## 函数命名

### 1. 函数命名模式

**动词开头**：

```cpp
// 创建/销毁
bool createBuffer();
void destroyBuffer();
bool initialize();
void shutdown();

// 获取/设置
int getWidth() const;
void setWidth(int width);
VkDevice getDevice() const;
void setDevice(VkDevice device);

// 检查/判断
bool isValid() const;
bool isEmpty() const;
bool hasError() const;
bool canRender() const;

// 执行/处理
void render();
void process();
void execute();
void compute();

// 转换
VkFormat convertToVulkanFormat(int format);

// 查找/获取
VkQueue findQueue(VkQueueFlags flags);
VkImage findByName(const std::string& name);
```

### 2. 访问器命名

```cpp
class Buffer {
public:
    // getter: get + 属性名 或直接属性名
    VkBuffer getHandle() const { return handle_; }
    VkBuffer handle() const { return handle_; }           // 简短形式
    int width() const { return width_; }
    
    // setter: set + 属性名
    void setWidth(int width) { width_ = width; }
    
    // boolean getter
    bool isValid() const { return handle_ != VK_NULL_HANDLE; }
    bool isMapped() const { return mapped_; }
    
    // 容量查询
    size_t size() const { return size_; }
    bool empty() const { return size_ == 0; }
    
private:
    VkBuffer handle_ = VK_NULL_HANDLE;
    int width_;
    size_t size_;
    bool mapped_ = false;
};
```

### 3. Vulkan 函数命名

```cpp
class VulkanBackend {
public:
    // 实例相关
    bool createInstance();
    void destroyInstance();
    
    // 设备相关
    bool pickPhysicalDevice();
    bool createLogicalDevice();
    void destroyDevice();
    
    // 资源相关
    bool createBuffer(VkBuffer* pBuffer, VkDeviceSize size, VkBufferUsageFlags usage);
    bool createImage(VkImage* pImage, uint32_t width, uint32_t height, VkFormat format);
    bool createImageView(VkImageView* pView, VkImage image, VkFormat format);
    
    // 命令相关
    bool createCommandPool();
    bool allocateCommandBuffers();
    bool beginCommandBuffer();
    bool endCommandBuffer();
    bool submitCommandBuffer();
    
    // 同步相关
    bool createSemaphore();
    bool createFence();
    bool waitForFence();
    bool resetFence();
};
```

## 类命名

### 1. 类名模式

**名词表示实体**：

```cpp
// 实体类
class Device {};
class Buffer {};
class Image {};
class Shader {};
class Pipeline {};

// 管理器类
class ResourceManager {};
class MemoryManager {};
class CommandBufferManager {};

// 工厂类
class BufferFactory {};
class ImageFactory {};
class PipelineFactory {};

// 适配器类
class VulkanAdapter {};
class OpenGLAdapter {};

// 包装器类
class DeviceWrapper {};
class BufferWrapper {};
```

### 2. 接口类命名

```cpp
// I + 名词
class IBackend {
public:
    virtual ~IBackend() = default;
    virtual bool initialize() = 0;
    virtual void shutdown() = 0;
};

class IRenderer {
public:
    virtual ~IRenderer() = default;
    virtual void render() = 0;
    virtual bool isRendering() const = 0;
};
```

### 3. FSR 特定类命名

```cpp
// FSR 核心类
class FSRUpscaler {};
class FSRQualityMode {};
class FSRSharpener {};

// FSR 组件
class FSR4Context {};
class FSR4ResourceManager {};
class FSR4CommandProcessor {};

// ML 推理
class ONNXInferenceEngine {};
class TensorProcessor {};
class ModelLoader {};
```

## 文件命名

### 1. 源文件命名

```cpp
// 文件名使用小写字母 + 下划线

// 类名对应文件
class VulkanBackend;
// vulkan_backend.h
// vulkan_backend.cpp

class CommandBuffer;
// command_buffer.h
// command_buffer.cpp

class ResourceManager;
// resource_manager.h
// resource_manager.cpp

// 多词组合
class FrameRateController;
// frame_rate_controller.h
// frame_rate_controller.cpp

class ImageQualitySettings;
// image_quality_settings.h
// image_quality_settings.cpp
```

### 2. 头文件命名

```cpp
// 公共头文件（项目内）
include/
├── vulkan_backend.h
├── command_buffer.h
└── resource_manager.h

// 内部头文件
src/internal/
├── private_impl.h
└── detail/
    ├── detail_implementation.h
    └── platform_specific.h
```

### 3. 特殊文件命名

```cpp
// 常量/配置
constants.h
config.h
settings.h
types.h
enums.h

// 工具类
utils.h
helpers.h
common.h

// 前向声明
forward_decl.h
interfaces.h
```

## 命名空间命名

### 1. 命名空间规则

```cpp
// 小写字母 + 下划线
namespace vulkan {}
namespace fsr4 {}
namespace onnx_inference {}

// 项目命名空间
namespace amd {
  namespace fsr {
    namespace vulkan {}
    namespace onnx {}
  }
}
```

### 2. 命名空间使用

```cpp
// 完整名称
namespace fsr4 {
namespace vulkan {

class Backend {
public:
    void initialize();
    
private:
    VkDevice device_ = VK_NULL_HANDLE;
};

} // namespace vulkan
} // namespace fsr4

// 使用
fsr4::vulkan::Backend backend;
backend.initialize();
```

## 常量和枚举命名

### 1. 常量命名

```cpp
// k + PascalCase（C++ 惯例）
const int kMaxQueueCount = 16;
const size_t kDefaultBufferSize = 4096;
const float kPi = 3.14159265359f;

// 全大写 + 下划线（C 惯例，用于宏定义）
#define MAX_BUFFER_SIZE 4096
#define DEFAULT_TIMEOUT 1000

// 避免使用宏常量
// ❌ #define kPi 3.14
// ✅ const double kPi = 3.14;
```

### 2. 枚举命名

```cpp
// 枚举类（C++11，推荐）
enum class ErrorCode {
    Success,
    InvalidParameter,
    OutOfMemory,
    DeviceLost,
    Timeout
};

// 使用
ErrorCode result = ErrorCode::Success;
if (result == ErrorCode::Success) {
}

// 枚举值命名
enum class QueueFlag {
    None = 0,
    Graphics = 1 << 0,
    Compute = 1 << 1,
    Transfer = 1 << 2
};

// 位标志使用
QueueFlag flags = QueueFlag::Graphics | QueueFlag::Compute;
if (flags & QueueFlag::Graphics) {
}
```

## 常见错误与避免

### ❌ 错误 1：使用拼音命名

```cpp
// ❌ 错误：拼音命名
int kuan_du;        // 宽度
int gao_du;         // 高度
char* wen_jian;     // 文件

// ✅ 正确：英文命名
int width;
int height;
char* file;
```

### ❌ 错误 2：匈牙利命名法

```cpp
// ❌ 错误：类型前缀（匈牙利命名）
int nWidth;
int nHeight;
char* szName;
bool bEnabled;
VkBuffer* ppBuffer;

// ✅ 正确：现代命名风格
int width;
int height;
std::string name;
bool enabled;
VkBuffer* pBuffer;  // 仅指针 p 前缀
```

### ❌ 错误 3：单字母命名

```cpp
// ❌ 错误：单字母（除循环变量）
int n;      // 什么？
int x, y;  // 坐标？

// ✅ 正确：描述性命名
int width;
int height;
int xPosition;
int yPosition;

// 例外：简短循环变量可以接受
for (int i = 0; i < n; ++i) {
    for (int j = 0; j < m; ++j) {
        matrix[i][j] = 0;
    }
}
```

### ❌ 错误 4：魔法数字

```cpp
// ❌ 错误：魔法数字
if (width > 1920) {
    bufferSize = 4096;
}

// ✅ 正确：使用命名常量
static const int kFullHdWidth = 1920;
static const size_t kLargeBufferSize = 4096;

if (width > kFullHdWidth) {
    bufferSize = kLargeBufferSize;
}
```

### ❌ 错误 5：不一致的命名风格

```cpp
// ❌ 错误：混用命名风格
int frameCount;
int frame_count;       // 前后不一致
int FrameCount;        // 又不一致

// ✅ 正确：统一风格
int frame_count;       // snake_case
int FrameCount;        // PascalCase
```

## 验证清单

命名后，检查：

- [ ] 变量名清晰表达意图？
- [ ] 避免了拼音命名？
- [ ] 避免了单字母命名（除循环变量）？
- [ ] 避免了匈牙利命名法？
- [ ] 命名风格统一（snake_case/PascalCase）？
- [ ] 使用了有意义的名称？
- [ ] 没有魔法数字（使用常量）？
- [ ] 布尔变量使用 is/has/can 前缀？
- [ ] 函数使用动词开头？
- [ ] 类名是名词？
- [ ] 文件名与类名对应？

## 应用场景

### 场景 1：Vulkan 资源变量

```cpp
// ❌ 不清晰的命名
VkDevice d;
VkBuffer b;
VkMemory m;

// ✅ 清晰的命名
VkDevice device;
VkBuffer vertexBuffer;
VkBuffer indexBuffer;
VkDeviceMemory bufferMemory;
```

### 场景 2：配置结构体

```cpp
struct PipelineConfig {
    // ❌ 模糊命名
    VkDevice d;
    bool e;
    int w;
    
    // ✅ 清晰命名
    VkDevice device;
    bool enableDepthTest;
    int renderPassId;
};

struct FSR4Config {
    // ✅ 清晰的 FSR 配置
    bool enableSharpening = true;
    float sharpness = 0.8f;
    int qualityMode = 2;
    bool enableAutoNoiseReduction = true;
};
```

### 场景 3：回调函数

```cpp
// ❌ 不清晰的回调
using Callback = std::function<void(int, void*)>;
void (*handler)(int, void*);

// ✅ 清晰的回调
using ErrorCallback = std::function<void(ErrorCode, const std::string&)>;
using ProgressCallback = std::function<void(int current, int total)>;
using CompletionCallback = std::function<void(bool success)>;
```

## 命名规范速查表

| 元素 | 风格 | 示例 |
|------|------|------|
| 变量 | snake_case | `frame_count` |
| 常量 | kPascalCase | `kMaxBufferSize` |
| 函数 | snake_case | `create_buffer()` |
| 类 | PascalCase | `VulkanBackend` |
| 枚举值 | PascalCase | `ErrorCode::Success` |
| 命名空间 | snake_case | `fsr4::vulkan` |
| 文件 | snake_case | `vulkan_backend.h` |
| 成员变量 | m_snake_case | `m_device` |
| 布尔变量 | is/has/can + 描述 | `is_valid` |

## 总结

命名的关键原则：

1. **清晰性** - 名称表达意图，不需注释解释
2. **简洁性** - 足够短，不牺牲可读性
3. **一致性** - 全项目统一风格
4. **习惯性** - 遵循语言和领域惯例
5. **英文优先** - 使用英文，不使用拼音
6. **描述性** - 避免模糊名称
7. **语义化** - 反映实际含义
8. **标准化** - 使用规范的后缀和前缀

这就是"量子技能"的原子能力之一：如何命名标识符。
