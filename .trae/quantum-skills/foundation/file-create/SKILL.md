---
name: "file-create"
description: "原子技能：如何创建合适的文件。包含文件名规范、路径选择、内容模板、编码处理。适用于需要创建新文件的任何开发场景。"
---

# 如何创建合适的文件

这是量子技能中的"文件创建"原子能力，专注于创建文件时的最佳实践。

## 核心原则

### 1. 文件命名规范

**命名要素**：
- ✅ 使用有意义的英文名称
- ✅ 使用小写字母 + 下划线 (snake_case)
- ✅ 反映文件功能或内容
- ✅ 添加合适的文件扩展名

**正确示例**：
```
fsr4_vulkan_backend.cpp      # 反映功能
config_manager.h            # 反映用途
onx_inference_engine.cpp     # 反映技术
```

**错误示例**：
```
newfile1.cpp                # 无意义
My File.cpp                 # 包含空格
data123.h                   # 含义模糊
```

### 2. 路径选择策略

**路径类型**：
| 类型 | 用途 | 示例 |
|------|------|------|
| **源代码路径** | 业务逻辑 | `src/main/cpp/` |
| **头文件路径** | 接口定义 | `src/main/cpp/include/` |
| **测试路径** | 单元测试 | `src/test/cpp/` |
| **配置路径** | 应用配置 | `src/main/resources/` |

**路径管理原则**：
- ✅ 使用相对路径，避免硬编码绝对路径
- ✅ 遵循项目既有的目录结构
- ✅ 分类清晰，功能明确
- ✅ 深度不超过 5-6 层

### 3. 内容模板结构

**C++ 源文件模板**：

```cpp
// 1. 版权和文件说明（可选）
/*
 * Copyright (c) 2024 Your Name
 * SPDX-License-Identifier: MIT
 */

// 2. 头文件包含（按优先级排序）
#include <vulkan/vulkan.h>      // 系统库
#include "internal/header.h"    // 内部库
#include "header.h"             // 同级头文件

// 3. 命名空间开始
namespace fsr4 {

// 4. 类的实现或函数定义

} // namespace fsr4
```

**头文件模板**：

```cpp
// 1. 头文件保护宏
#ifndef FSR4_VULKAN_BACKEND_H
#define FSR4_VULKAN_BACKEND_H

// 2. 头文件包含
#include <vulkan/vulkan.h>
#include <memory>

// 3. 前向声明（减少编译依赖）

// 4. 类/接口定义
class VulkanBackend {
public:
    virtual ~VulkanBackend() = default;
    virtual bool initialize() = 0;
};

#endif // FSR4_VULKAN_BACKEND_H
```

### 4. 文件编码处理

**编码规范**：
- ✅ 使用 UTF-8 编码（无 BOM）
- ✅ 统一换行符：Linux 风格 (LF)
- ✅ 文件末尾添加空行

**编码检测命令**：
```bash
file -i filename.cpp  # 检测编码
dos2unix filename.cpp  # 转换换行符
```

## 创建流程

### 标准流程

1. **确定用途** → 2. **选择路径** → 3. **命名文件** → 4. **选择模板** → 5. **创建内容** → 6. **验证编码**

### 步骤详解

#### 步骤 1：确定用途
```cpp
// 问题：这个文件要实现什么？
// 答案：Vulkan 后端的资源管理

// → 文件类型：源文件 (.cpp)
// → 文件名：fsr4_vulkan_backend.cpp
```

#### 步骤 2：选择路径
```cpp
// 资源管理代码 → src/main/native/src/
// 接口定义代码 → src/main/native/include/

// → 路径：src/main/native/src/fsr4_vulkan_backend.cpp
```

#### 步骤 3：命名文件
```cpp
// 命名规则：功能模块 + 具体内容
// 资源管理 → resource_manager.cpp
// 命令缓冲 → command_buffer.cpp
// 管道缓存 → pipeline_cache.cpp
```

#### 步骤 4：创建内容
```cpp
// 根据模板和功能需求创建内容
// 确保：结构完整、命名规范、注释清晰
```

## 常见错误与避免

### ❌ 错误 1：使用中文命名
```cpp
// 错误
用户管理.cpp

// 正确
user_manager.cpp
```

### ❌ 错误 2：路径层级过深
```cpp
// 错误：src/main/cpp/module/submodule/detail/impl/impl_final.cpp

// 正确：最多 5-6 层
src/main/cpp/module/submodule/impl.cpp
```

### ❌ 错误 3：文件职责混杂
```cpp
// 错误：一个文件同时处理多个不相关功能
// utils.cpp 同时包含：字符串处理 + Vulkan 初始化 + 日志

// 正确：每个文件单一职责
// string_utils.cpp, vulkan_init.cpp, logger.cpp
```

### ❌ 错误 4：缺少头文件保护
```cpp
// 错误：头文件没有保护宏
#include <vulkan/vulkan.h>
class Example {};

// 正确：添加保护宏
#ifndef EXAMPLE_H
#define EXAMPLE_H
#include <vulkan/vulkan.h>
class Example {};
#endif // EXAMPLE_H
```

## 验证清单

创建文件后，检查：

- [ ] 文件名符合命名规范？
- [ ] 放置在正确的目录路径？
- [ ] 包含必要的头文件？
- [ ] 头文件有保护宏？
- [ ] 编码为 UTF-8 (无 BOM)？
- [ ] 换行符为 LF？
- [ ] 文件末尾有空行？
- [ ] 内容结构清晰完整？

## 应用场景

### 场景 1：创建 Vulkan 资源管理文件

```cpp
// 目标：创建资源管理源文件
// 决策过程：
// 1. 用途：Vulkan 资源生命周期管理
// 2. 路径：src/main/native/src/
// 3. 名称：vulkan_resource_manager.cpp
// 4. 内容：遵循 C++ 源文件模板
```

### 场景 2：创建接口头文件

```cpp
// 目标：定义 FSR4 后端接口
// 决策过程：
// 1. 用途：定义公共接口
// 2. 路径：src/main/native/include/
// 3. 名称：fsr4_backend.h
// 4. 内容：遵循头文件模板 + 保护宏
```

## 进阶技巧

### 1. 使用项目模板

创建标准模板文件（参考你的项目现有文件风格）：
```bash
cp template.cpp new_feature.cpp
cp template.h new_feature.h
```

### 2. IDE 模板支持

配置 IDE 的文件模板（如 CLion、VSCod）：
- 文件头注释模板
- 类定义模板
- 函数文档模板

### 3. 自动化检查

使用脚本检查文件质量：
```bash
# 检查命名规范
ls -1 src/*.cpp | grep -E '[A-Z]' && echo "命名不规范"

# 检查换行符
file -i src/*.cpp | grep -v "ASCII" | grep -v "UTF-8"
```

## 总结

创建合适的文件需要：

1. **规范命名** - 有意义、英文、小写、下划线
2. **合理路径** - 分类清晰、层级适当
3. **标准模板** - 结构完整、风格统一
4. **正确编码** - UTF-8、LF、末尾空行
5. **单一职责** - 一文件一功能

这就是"量子技能"的原子能力之一：如何创建合适的文件。
