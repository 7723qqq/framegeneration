---
name: "file-structure"
description: "原子技能：如何组织文件结构。包含模块划分、层级设计、依赖管理、目录规范。适用于项目架构设计和代码组织优化。"
---

# 如何组织文件结构

这是量子技能中的"文件结构组织"原子能力，专注于项目目录架构设计。

## 核心原则

### 1. 模块化划分

**模块划分标准**：

| 模块类型 | 划分依据 | 示例 |
|---------|---------|------|
| **功能模块** | 业务功能 | `fsr3/`, `fsr4/`, `common/` |
| **层级模块** | 代码层级 | `src/`, `include/`, `test/` |
| **技术模块** | 技术栈 | `vulkan/`, `opengl/`, `onnx/` |
| **类型模块** | 代码类型 | `cpp/`, `h/`, `shaders/` |

**模块划分示例（FSR 项目）**：

```
framegeneration/
├── src/
│   ├── main/
│   │   ├── cpp/                    # C++ 源代码
│   │   │   ├── fsr3/              # FSR3 功能模块
│   │   │   │   ├── vulkan/        # Vulkan 后端
│   │   │   │   ├── opengl/        # OpenGL 后端
│   │   │   │   └── common/        # 公共代码
│   │   │   └── fsr4/              # FSR4 功能模块
│   │   │       ├── ml/            # ML 推理
│   │   │       └── vulkan/        # Vulkan 实现
│   │   └── native/                # Native 代码
│   │       └── docs/             # 开发文档
│   └── test/                      # 测试代码
├── docs/                           # 项目文档
└── resources/                      # 资源文件
```

### 2. 层级设计原则

**层级深度规则**：
- ✅ 标准深度：3-5 层
- ✅ 最大深度：6 层（绝对上限）
- ✅ 每一层都有明确的功能定位

**层级定义**：

```cpp
// 层级 1：项目根目录
framegeneration/

// 层级 2：主要分类
src/main/

// 层级 3：功能模块
src/main/cpp/

// 层级 4：具体子模块
src/main/cpp/fsr4/

// 层级 5：实现文件
src/main/cpp/fsr4/vulkan/

// 层级 6：具体类（不推荐）
src/main/cpp/fsr4/vulkan/backend/impl/
```

**深度优化**：

```cpp
// ❌ 错误：层级过深（6+ 层）
src/main/cpp/module/submodule/component/part/detail/implementation.cpp

// ✅ 正确：合理的层级（4-5 层）
src/main/cpp/module/submodule/component/implementation.cpp
```

### 3. 依赖管理原则

**依赖方向规则**：
- ✅ 依赖只能从上层指向下层
- ✅ 同层可以互相依赖
- ✅ 禁止逆向依赖

```
层级关系：
┌─────────────────────────┐
│   External Libraries    │  ← 外部依赖
├─────────────────────────┤
│   Common/Utilities      │  ← 公共工具
├─────────────────────────┤
│   Core Modules          │  ← 核心模块
├─────────────────────────┤
│   Feature Modules       │  ← 功能模块
├─────────────────────────┤
│   Application Entry     │  ← 入口点
└─────────────────────────┘
```

**文件依赖规则**：

```cpp
// 正确：依赖下层或同层
#include "fsr4/common/types.h"        // 同层
#include "fsr4/vulkan/backend.h"      // 下层

// 错误：依赖上层
#include "fsr4.h"                      // ❌ 禁止从下层包含上层
```

### 4. 目录命名规范

**命名规则**：
- ✅ 使用小写字母 + 下划线
- ✅ 反映目录功能
- ✅ 使用复数形式表示集合
- ✅ 避免缩写（除非是通用缩写）

**正确示例**：
```
src/main/cpp/modules/           # ✅ 模块集合
src/main/cpp/utilities/         # ✅ 工具集合
src/main/cpp/vulkan_backend/   # ✅ Vulkan 后端

docs/api_reference/             # ✅ API 参考文档
docs/performance/               # ✅ 性能相关文档
```

**错误示例**：
```
src/Main/                       # ❌ 大写
src/module/                      # ❌ 单数
src/mod/                         # ❌ 缩写不明确
```

## 文件结构模式

### 模式 1：按功能组织

适用于中小型项目：

```
src/
├── core/                       # 核心功能
│   ├── core.h
│   └── core.cpp
├── modules/                    # 功能模块
│   ├── module_a/
│   └── module_b/
├── utils/                      # 工具函数
│   ├── string_utils.h
│   └── math_utils.h
└── main.cpp                    # 入口点
```

### 模式 2：按层级组织（推荐）

适用于大型项目（如你的 FSR 项目）：

```
src/
├── main/
│   ├── cpp/                   # 源代码
│   │   ├── include/          # 头文件
│   │   ├── src/              # 实现
│   │   └── shaders/          # 着色器
│   ├── java/                 # Java 代码
│   └── native/               # JNI/Native
└── test/
    ├── cpp/                   # C++ 测试
    └── java/                  # Java 测试
```

### 模式 3：混合组织

适用于复杂项目：

```
framegeneration/
├── src/
│   ├── main/
│   │   ├── cpp/              # 按技术栈组织
│   │   │   ├── vulkan/
│   │   │   ├── opengl/
│   │   │   └── onnx/
│   │   └── java/            # Java 代码
│   └── test/
│       └── cpp/
├── docs/                      # 文档
├── amdsdk/                    # 外部 SDK
└── releases/                  # 发布版本
```

## 目录职责分配

### 常见目录职责

| 目录 | 职责 | 内容示例 |
|------|------|----------|
| `src/` | 源代码 | 所有实现代码 |
| `include/` | 头文件 | 接口定义、声明 |
| `test/` | 测试代码 | 单元测试、集成测试 |
| `docs/` | 文档 | API 文档、设计文档 |
| `examples/` | 示例 | 使用示例代码 |
| `scripts/` | 脚本 | 构建脚本、工具脚本 |
| `config/` | 配置 | 配置文件 |
| `resources/` | 资源 | 图片、模型、数据 |
| `lib/` | 库文件 | 第三方库 |
| `build/` | 构建产物 | 编译输出 |

### 目录放置规则

**源代码目录结构**：

```cpp
// C++ 项目典型结构
src/
├── main/
│   ├── cpp/
│   │   ├── include/          # 公共头文件
│   │   │   ├── module_a.h
│   │   │   └── module_b.h
│   │   └── src/              # 实现文件
│   │       ├── module_a.cpp
│   │       └── module_b.cpp
│   └── java/                  # Java 代码
│       └── com/example/
└── test/
    └── cpp/
        └── test_module_a.cpp
```

## 依赖管理策略

### 1. 头文件依赖

**最小化依赖原则**：

```cpp
// ❌ 错误：包含不必要的头文件
#include <vulkan/vulkan.h>
#include <windows.h>
#include <GL/gl.h>
#include <string>
class UnusedClass {};

class MyClass {
    void useVulkan() {}
};

// ✅ 正确：按需包含
class VulkanDevice;  // 前向声明

class MyClass {
    void useVulkan(VulkanDevice* device);  // 使用指针避免包含
};
```

**依赖层级检查**：

```cpp
// layer_high.h（高层）
#include "layer_low.h"  // ❌ 错误：高层依赖低层

// 正确做法：低层不依赖高层，高层依赖低层
```

### 2. 模块边界

**强内聚、低耦合**：

```cpp
// module_a/internal/detail.h（模块内部）
// module_a/module_a.h（模块公共接口）
// module_a/CMakeLists.txt（构建配置）

// 其他模块使用 module_a
#include "module_a/module_a.h"  // ✅ 只包含公共接口
```

## 常见错误与避免

### ❌ 错误 1：平面化结构

```cpp
// 错误：所有文件堆在一起
src/
├── file1.cpp
├── file2.cpp
├── file3.cpp
├── file4.cpp
├── file5.cpp
└── ...（50+ 文件）

// 正确：按功能模块划分
src/
├── vulkan/
├── opengl/
├── onnx/
├── common/
└── jni/
```

### ❌ 错误 2：层级混乱

```cpp
// 错误：功能模块放在不同层级
src/
├── cpp/
│   ├── fsr3.cpp              # ❌ 根层级
│   └── sub/
│       └── fsr4.cpp          # ❌ 子层级
│
└── java/
    └── com/
        └── fsr/              # ❌ 命名冲突

// 正确：统一的层级结构
src/
├── cpp/
│   ├── fsr3/
│   └── fsr4/
└── java/
    └── com/
        └── fsr/
```

### ❌ 错误 3：职责不清

```cpp
// 错误：混放不同类型的文件
src/
├── vulkan_backend.cpp        # ✅ 应该在 vulkan/ 目录
├── test_vulkan.cpp           # ❌ 测试应该在 test/
├── doc_api.md                # ❌ 文档应该在 docs/
├── config.json               # ❌ 配置应该在 config/
└── build_script.sh          # ❌ 脚本应该在 scripts/
```

### ❌ 错误 4：循环依赖

```cpp
// module_a/module_a.h
#include "module_b/module_b.h"  // ❌ 循环依赖

// module_b/module_b.h
#include "module_a/module_a.h"  // ❌ 循环依赖

// 正确：使用前向声明打破循环
// module_a/module_a.h
class ModuleB;  // 前向声明
```

## 验证清单

组织文件结构后，检查：

- [ ] 模块划分清晰？
- [ ] 层级深度合理（≤6层）？
- [ ] 依赖方向正确（上层→下层）？
- [ ] 命名规范统一？
- [ ] 职责分配明确？
- [ ] 无循环依赖？
- [ ] 无重复文件？
- [ ] 构建配置匹配结构？

## 应用场景

### 场景：重构 FSR 项目结构

**问题**：当前结构混乱，文件分布不均

**优化步骤**：

1. **识别核心模块**：
   - Vulkan 后端
   - OpenGL 后端
   - ML 推理
   - JNI 桥接
   - 公共代码

2. **设计层级结构**：
   ```
   src/main/
   ├── cpp/
   │   ├── common/           # 公共代码
   │   ├── vulkan/           # Vulkan 实现
   │   ├── opengl/           # OpenGL 实现
   │   ├── ml/               # ML 推理
   │   └── jni/              # JNI 桥接
   └── java/
       └── com/amd/fsr/
   ```

3. **迁移文件**：
   - 按功能迁移到对应模块
   - 更新所有引用路径
   - 验证构建通过

4. **验证结构**：
   - 检查依赖关系
   - 验证构建系统
   - 测试功能正常

## 进阶技巧

### 1. 使用 CMake 管理结构

```cmake
# 按模块组织 CMake
add_subdirectory(src/common)
add_subdirectory(src/vulkan)
add_subdirectory(src/opengl)
```

### 2. 自动生成目录树

```bash
# 查看项目结构
tree /F src/ > structure.txt

# 检查文件数量
find src/ -type f | wc -l
```

### 3. 依赖分析工具

```bash
# 分析头文件依赖
include-what-you-use source.cpp

# 检查循环依赖
cmake --trace-dependencies
```

## 总结

组织文件结构的关键：

1. **模块化** - 按功能/技术划分清晰
2. **层级化** - 3-5 层深度，职责分明
3. **规范化** - 命名统一，风格一致
4. **单向依赖** - 上层依赖下层，禁止逆向
5. **单一职责** - 目录功能明确，不混杂
6. **可演进** - 支持后续扩展和重构

这就是"量子技能"的原子能力之一：如何组织文件结构。
