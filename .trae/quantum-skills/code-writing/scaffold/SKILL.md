---
name: "scaffold"
description: "原子技能：如何搭建代码脚手架。包含项目初始化、模块搭建、构建配置、代码框架生成。适用于项目启动和新功能开发。"
---

# 如何搭建代码脚手架

这是量子技能中的"代码脚手架搭建"原子能力，专注于项目初始化和代码框架构建。

## 核心原则

### 1. 脚手架设计原则

**黄金法则**：
- ✅ 一次构建，多次复用
- ✅ 标准化、规范化
- ✅ 最小化初始结构
- ✅ 支持渐进式扩展

**脚手架要素**：

```cpp
项目结构：
┌─────────────────────────────────────────┐
│  Scaffold Template                      │
├─────────────────────────────────────────┤
│  ✓ 目录结构                             │
│  ✓ 构建配置（CMake/Gradle）             │
│  ✓ 基础类/接口框架                       │
│  ✓ 命名空间/包结构                       │
│  ✓ 基础工具类                           │
│  ✓ 测试框架                             │
│  ✓ 文档注释                             │
└─────────────────────────────────────────┘
```

### 2. 初始化流程

**标准初始化流程**：

```
1. 确定项目类型 → 2. 设计目录结构 → 3. 创建构建配置 → 4. 生成基础代码 → 5. 验证构建
```

**步骤详解**：

#### 步骤 1：确定项目类型

```cpp
// C++ 库项目
项目类型：静态库/动态库
特点：头文件+实现分离

// C++ 应用项目
项目类型：可执行文件
特点：入口函数+业务逻辑

// 混合项目（Java + Native）
项目类型：Android/Java + JNI
特点：Java 层 + Native 层
```

#### 步骤 2：设计目录结构

```cpp
// C++ 库项目结构
project/
├── include/
│   └── project_name/
│       ├── module_a.h
│       └── module_b.h
├── src/
│   ├── module_a.cpp
│   └── module_b.cpp
├── test/
│   ├── test_a.cpp
│   └── test_b.cpp
├── CMakeLists.txt
└── README.md

// Java + JNI 项目结构
project/
├── src/
│   └── main/
│       ├── java/
│       │   └── com/example/
│       │       └── NativeLib.java
│       └── native/
│           ├── include/
│           └── cpp/
│               ├── jni_bridge.cpp
│               └── native_impl.cpp
└── build.gradle
```

#### 步骤 3：创建构建配置

**CMake 配置示例**：

```cmake
cmake_minimum_required(VERSION 3.20)
project(fsr4_vulkan_backend)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 源文件
file(GLOB SOURCES "src/*.cpp")

# 头文件目录
include_directories(include)

# 创建库
add_library(${PROJECT_NAME} SHARED ${SOURCES})

# 链接库
target_link_libraries(${PROJECT_NAME} 
    vulkan
    ${CMAKE_DL_LIBS}
)

# 安装规则
install(TARGETS ${PROJECT_NAME} DESTINATION lib)
install(DIRECTORY include/ DESTINATION include)
```

**Gradle 配置示例（Android）**：

```gradle
plugins {
    id 'com.android.library'
}

android {
    namespace 'com.example.fsr4'
    
    defaultConfig {
        minSdkVersion 24
        ndk {
            abiFilters 'armeabi-v7a', 'arm64-v8a', 'x86', 'x86_64'
        }
        
        externalNativeBuild {
            cmake {
                cppFlags "-std=c++17"
                arguments "-DANDROID_STL=c++_shared"
            }
        }
    }
    
    externalNativeBuild {
        cmake {
            path "src/main/cpp/CMakeLists.txt"
        }
    }
}
```

#### 步骤 4：生成基础代码

**类框架模板**：

```cpp
// Vulkan 后端类框架
// 文件：vulkan_backend.h

#ifndef VULKAN_BACKEND_H
#define VULKAN_BACKEND_H

#include <vulkan/vulkan.h>
#include <memory>
#include <vector>
#include <string>

namespace fsr4 {

class VulkanBackend {
public:
    VulkanBackend();
    ~VulkanBackend();
    
    // 初始化和清理
    bool initialize();
    void shutdown();
    
    // 核心功能
    bool createDevice();
    bool createCommandPool();
    
    // 状态查询
    bool isInitialized() const { return initialized_; }
    VkDevice getDevice() const { return device_; }
    
protected:
    // 辅助方法
    bool checkPhysicalDeviceProperties(VkPhysicalDevice device);
    uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties);
    
private:
    // 成员变量
    VkInstance instance_ = VK_NULL_HANDLE;
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE;
    VkDevice device_ = VK_NULL_HANDLE;
    VkCommandPool commandPool_ = VK_NULL_HANDLE;
    
    bool initialized_ = false;
    
    // 禁用拷贝
    VulkanBackend(const VulkanBackend&) = delete;
    VulkanBackend& operator=(const VulkanBackend&) = delete;
};

} // namespace fsr4

#endif // VULKAN_BACKEND_H
```

```cpp
// 实现文件：vulkan_backend.cpp

#include "vulkan_backend.h"
#include <iostream>
#include <stdexcept>

namespace fsr4 {

VulkanBackend::VulkanBackend() {
    // 构造函数：初始化成员变量
}

VulkanBackend::~VulkanBackend() {
    // 析构函数：确保资源释放
    shutdown();
}

bool VulkanBackend::initialize() {
    if (initialized_) {
        std::cerr << "Vulkan backend already initialized\n";
        return false;
    }
    
    // 初始化逻辑
    // ...
    
    initialized_ = true;
    return true;
}

void VulkanBackend::shutdown() {
    if (!initialized_) {
        return;
    }
    
    // 清理逻辑
    if (commandPool_ != VK_NULL_HANDLE) {
        vkDestroyCommandPool(device_, commandPool_, nullptr);
        commandPool_ = VK_NULL_HANDLE;
    }
    
    if (device_ != VK_NULL_HANDLE) {
        vkDestroyDevice(device_, nullptr);
        device_ = VK_NULL_HANDLE;
    }
    
    if (instance_ != VK_NULL_HANDLE) {
        vkDestroyInstance(instance_, nullptr);
        instance_ = VK_NULL_HANDLE;
    }
    
    initialized_ = false;
}

bool VulkanBackend::createDevice() {
    // 设备创建逻辑
    return true;
}

bool VulkanBackend::createCommandPool() {
    VkCommandPoolCreateInfo poolInfo{};
    poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    poolInfo.queueFamilyIndex = 0;  // TODO: 查找正确的队列族
    
    if (vkCreateCommandPool(device_, &poolInfo, nullptr, &commandPool_) != VK_SUCCESS) {
        std::cerr << "Failed to create command pool\n";
        return false;
    }
    
    return true;
}

bool VulkanBackend::checkPhysicalDeviceProperties(VkPhysicalDevice device) {
    VkPhysicalDeviceProperties properties;
    vkGetPhysicalDeviceProperties(device, &properties);
    
    std::cout << "Device: " << properties.deviceName << "\n";
    
    // 检查 Vulkan 1.1+ 支持
    VkPhysicalDeviceFeatures features;
    vkGetPhysicalDeviceFeatures(device, &features);
    
    return true;
}

uint32_t VulkanBackend::findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) {
    VkPhysicalDeviceMemoryProperties memProperties;
    vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProperties);
    
    for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++) {
        if ((typeFilter & (1 << i)) && 
            (memProperties.memoryTypes[i].propertyFlags & properties) == properties) {
            return i;
        }
    }
    
    throw std::runtime_error("Failed to find suitable memory type");
}

} // namespace fsr4
```

#### 步骤 5：验证构建

```bash
# 创建构建目录
mkdir build && cd build

# 配置 CMake
cmake .. -G "Visual Studio 17 2022" -A x64

# 编译
cmake --build . --config Release

# 运行测试（如果有）
ctest -C Release
```

## 脚手架模板类型

### 类型 1：单例管理器

适用于全局管理器（如配置管理器、日志管理器）：

```cpp
// Singleton.h
template<typename T>
class Singleton {
public:
    static T& getInstance() {
        static T instance;
        return instance;
    }
    
protected:
    Singleton() = default;
    ~Singleton() = default;
    
    Singleton(const Singleton&) = delete;
    Singleton& operator=(const Singleton&) = delete;
    Singleton(Singleton&&) = delete;
    Singleton& operator=(Singleton&&) = delete;
};

// 使用示例
class ConfigManager : public Singleton<ConfigManager> {
    friend class Singleton<ConfigManager>;
    
public:
    void load(const std::string& path);
    std::string get(const std::string& key);
    
private:
    ConfigManager() = default;
    std::unordered_map<std::string, std::string> config_;
};
```

### 类型 2：工厂模式

适用于需要创建相似对象的场景：

```cpp
// Factory.h
template<typename BaseType, typename... Args>
class Factory {
public:
    template<typename DerivedType>
    void registerType(const std::string& name) {
        creators_[name] = []() -> std::unique_ptr<BaseType> {
            return std::make_unique<DerivedType>();
        };
    }
    
    std::unique_ptr<BaseType> create(const std::string& name) const {
        auto it = creators_.find(name);
        if (it == creators_.end()) {
            return nullptr;
        }
        return it->second();
    }
    
private:
    std::unordered_map<std::string, std::function<std::unique_ptr<BaseType>()>> creators_;
};

// 使用示例
Factory<Backend> backendFactory;
backendFactory.registerType<VulkanBackend>("vulkan");
backendFactory.registerType<OpenGLBackend>("opengl");

auto backend = backendFactory.create("vulkan");
```

### 类型 3：资源RAII包装

适用于管理原生资源：

```cpp
// ResourceWrapper.h
template<typename T, typename Deleter>
class ResourceWrapper {
public:
    explicit ResourceWrapper(T resource, Deleter deleter)
        : resource_(resource), deleter_(deleter) {}
    
    ~ResourceWrapper() {
        if (resource_) {
            deleter_(resource_);
        }
    }
    
    ResourceWrapper(const ResourceWrapper&) = delete;
    ResourceWrapper& operator=(const ResourceWrapper&) = delete;
    
    ResourceWrapper(ResourceWrapper&& other) noexcept
        : resource_(other.resource_), deleter_(std::move(other.deleter_)) {
        other.resource_ = nullptr;
    }
    
    T get() const { return resource_; }
    explicit operator bool() const { return resource_ != nullptr; }
    
private:
    T resource_;
    Deleter deleter_;
};

// Vulkan 特定包装器
using VkImageViewWrapper = ResourceWrapper<VkImageView, decltype([](VkImageView v) {
    // vkDestroyImageView(...);
})>;
```

## 常见错误与避免

### ❌ 错误 1：过度工程

```cpp
// 错误：为简单功能创建复杂框架
class SimpleFeature {
    // 使用了大量设计模式、抽象层
    Interface* interface_;
    AbstractFactory* factory_;
    Proxy* proxy_;
};

void simpleFunction() {
    // 一个函数能搞定的事
}

// 正确：根据实际需求选择复杂度
void simpleFunction() {
    // 简单实现
}
```

### ❌ 错误 2：缺少错误处理

```cpp
// 错误：假设所有操作都成功
VulkanBackend::initialize() {
    createInstance();        // ❌ 无检查
    createDevice();          // ❌ 无检查
    allocateMemory();        // ❌ 无检查
}

// 正确：每步都检查并处理错误
VulkanBackend::initialize() {
    if (!createInstance()) {
        return false;
    }
    if (!createDevice()) {
        destroyInstance();
        return false;
    }
    if (!allocateMemory()) {
        destroyDevice();
        destroyInstance();
        return false;
    }
    return true;
}
```

### ❌ 错误 3：资源泄漏

```cpp
// 错误：资源获取和释放不对称
bool createResources() {
    VkImage image;
    vkCreateImage(..., &image);  // ✓ 获取
    
    // 忘记处理错误情况
    if (failed) {
        return false;             // ❌ image 未释放
    }
    
    return true;
}

// 正确：使用 RAII 或确保所有路径都释放
class ImageWrapper {
public:
    bool create() {
        vkCreateImage(..., &image_);
        return image_ != VK_NULL_HANDLE;
    }
    
    ~ImageWrapper() {
        if (image_ != VK_NULL_HANDLE) {
            vkDestroyImage(device_, image_, nullptr);
        }
    }
};
```

### ❌ 错误 4：硬编码路径

```cpp
// 错误：使用绝对路径
const char* SHADER_PATH = "C:/Users/Admin/project/shaders/";
const char* CONFIG_PATH = "C:/Users/Admin/project/config/";

// 正确：使用相对路径或环境变量
const char* getShaderPath() {
    const char* envPath = std::getenv("FSR4_SHADER_PATH");
    if (envPath) {
        return envPath;
    }
    return "./shaders/";  // 默认相对路径
}
```

## 验证清单

搭建脚手架后，检查：

- [ ] 目录结构清晰合理？
- [ ] 构建配置完整正确？
- [ ] 基础类框架完整？
- [ ] 命名空间/包结构规范？
- [ ] 错误处理机制存在？
- [ ] 资源管理遵循 RAII？
- [ ] 代码可编译通过？
- [ ] 有基本的测试框架？
- [ ] 文档注释完整？
- [ ] 支持扩展和演进？

## 应用场景

### 场景 1：创建 FSR4 ML 模块脚手架

**需求**：搭建 FSR4 机器学习推理模块

**步骤**：

1. **目录结构**：
   ```
   src/main/cpp/fsr4/ml/
   ├── onnx_inference.h
   ├── onnx_inference.cpp
   ├── tensor_utils.h
   ├── tensor_utils.cpp
   └── CMakeLists.txt
   ```

2. **构建配置**：
   ```cmake
   add_library(onnx_inference STATIC
       onnx_inference.cpp
       tensor_utils.cpp
   )
   
   target_link_libraries(onnx_inference
       onnxruntime
       vulkan
   )
   ```

3. **基础框架**：
   - ONNX Inference Engine 类
   - Tensor 包装器
   - 错误处理机制

4. **验证**：
   - 编译通过
   - 基础接口可用

### 场景 2：扩展现有项目

**需求**：为现有项目添加新的后端支持

**步骤**：

1. **分析现有结构**：
   ```
   src/
   ├── vulkan/      # 已有的 Vulkan 后端
   └── opengl/      # 已有的 OpenGL 后端
   ```

2. **创建新模块**：
   ```
   src/
   ├── vulkan/
   ├── opengl/
   └── metal/       # 新增：Metal 后端
       ├── metal_backend.h
       ├── metal_backend.cpp
       └── CMakeLists.txt
   ```

3. **遵循既有模式**：
   - 复用 Backend 基类
   - 保持接口一致
   - 适配 Metal 特性

## 进阶技巧

### 1. 使用模板生成器

创建脚手架模板脚本：

```bash
#!/bin/bash
# generate_module.sh

MODULE_NAME=$1
mkdir -p src/${MODULE_NAME}
cat > src/${MODULE_NAME}/${MODULE_NAME}.h << EOF
#ifndef ${MODULE_NAME^^}_H
#define ${MODULE_NAME^^}_H

class ${MODULE_NAME} {
public:
    ${MODULE_NAME}();
    ~${MODULE_NAME}();
    
private:
    // TODO: 添加成员变量
};

#endif // ${MODULE_NAME^^}_H
EOF

cat > src/${MODULE_NAME}/${MODULE_NAME}.cpp << EOF
#include "${MODULE_NAME}.h"

${MODULE_NAME}::${MODULE_NAME}() {
    // 构造函数
}

${MODULE_NAME}::~${MODULE_NAME}() {
    // 析构函数
}
EOF
```

使用：
```bash
./generate_module.sh vulkan_backend
```

### 2. 代码生成工具

使用模板引擎（如 Jinja2）生成代码：

```jinja2
// {{ class_name }}.h
#ifndef {{ class_name | upper }}_H
#define {{ class_name | upper }}_H

#include <vulkan/vulkan.h>

class {{ class_name }} {
public:
    {{ class_name }}();
    ~{{ class_name }}();
    
    bool initialize();
    void shutdown();
    
private:
    // TODO: 实现
};

#endif // {{ class_name | upper }}_H
```

### 3. 验证脚本

创建自动验证脚手架的脚本：

```bash
#!/bin/bash
# verify_scaffold.sh

echo "检查目录结构..."
test -d src/main/cpp || { echo "缺少 src/main/cpp"; exit 1; }
test -d src/main/java || { echo "缺少 src/main/java"; exit 1; }

echo "检查构建文件..."
test -f CMakeLists.txt || { echo "缺少 CMakeLists.txt"; exit 1; }
test -f build.gradle || { echo "缺少 build.gradle"; exit 1; }

echo "编译测试..."
mkdir -p build
cd build
cmake .. > /dev/null 2>&1 || { echo "CMake 配置失败"; exit 1; }
cmake --build . > /dev/null 2>&1 || { echo "编译失败"; exit 1; }

echo "✓ 脚手架验证通过"
```

## 总结

搭建代码脚手架的关键：

1. **标准化** - 统一的结构和命名
2. **最小化** - 只包含必要的基础结构
3. **模块化** - 清晰的职责划分
4. **可扩展** - 支持后续功能添加
5. **可验证** - 确保能正常编译运行
6. **有文档** - 注释清晰，说明完备
7. **规范化** - 符合项目编码规范

这就是"量子技能"的原子能力之一：如何搭建代码脚手架。
