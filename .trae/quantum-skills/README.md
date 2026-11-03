# 量子技能库

**量子技能（Quantum Skills）** 是一种原子化的技能组织方法，每个技能都是一个最小化、可复用、单一职责的能力单元。

## 核心理念

```
传统技能 vs 量子技能：
┌─────────────────────┐          ┌─────────────────────┐
│ 传统技能（单一整体）  │          │ 量子技能（原子化）   │
├─────────────────────┤          ├─────────────────────┤
│ "如何开发后端"        │   →      │ 如何创建文件         │
│  - 步骤1             │          │ 如何组织结构         │
│  - 步骤2             │          │ 如何编写代码         │
│  - 步骤3             │          │ 如何避免错误         │
│  - 步骤4             │          │ 如何优化格式         │
└─────────────────────┘          └─────────────────────┘

优势：
✅ 按需组合 - 根据任务选择合适的量子技能
✅ 灵活复用 - 一个技能可用于多个场景
✅ 单一职责 - 每个技能只做一件事
✅ 易于维护 - 修改一个技能不影响其他
```

## 技能分类

### 1. 基础设施类（Foundation）

| 技能 | 描述 | 适用场景 |
|------|------|----------|
| **file-create** | 如何创建合适的文件 | 需要创建新文件时 |
| **file-structure** | 如何组织文件结构 | 项目架构设计 |
| **path-management** | 如何管理路径 | 路径配置和引用 |

### 2. 代码编写类（Code Writing）

| 技能 | 描述 | 适用场景 |
|------|------|----------|
| **scaffold** | 如何搭建代码脚手架 | 项目启动 |
| **class-design** | 如何设计类结构 | 面向对象设计 |
| **function-impl** | 如何实现函数 | 函数编写 |

### 3. 错误预防类（Error Prevention）

| 技能 | 描述 | 适用场景 |
|------|------|----------|
| **null-safety** | 如何避免空指针 | 所有 C++ 代码 |
| **bounds-check** | 如何进行边界检查 | 数组、容器操作 |
| **type-safety** | 如何保证类型安全 | 泛型、类型转换 |

### 4. 代码优化类（Optimization）

| 技能 | 描述 | 适用场景 |
|------|------|----------|
| **formatting** | 如何格式化代码 | 代码排版 |
| **naming** | 如何命名标识符 | 所有标识符命名 |

### 5. 领域特定类（Domain）

| 技能 | 描述 | 适用场景 |
|------|------|----------|
| **vulkan-basics** | Vulkan 开发要点 | Vulkan 相关开发 |
| **fsr-integration** | FSR 集成技巧 | FSR 功能开发 |

## 技能层级关系

```
量子技能层级：
┌─────────────────────────────────────────────┐
│ Level 5: 领域特定技能                        │
│ (Domain-specific)                           │
│ - vulkan-basics                            │
│ - fsr-integration                           │
├─────────────────────────────────────────────┤
│ Level 4: 代码优化技能                        │
│ (Optimization)                              │
│ - formatting                                │
│ - naming                                    │
├─────────────────────────────────────────────┤
│ Level 3: 错误预防技能                        │
│ (Error Prevention)                          │
│ - null-safety                               │
│ - bounds-check                              │
│ - type-safety                               │
├─────────────────────────────────────────────┤
│ Level 2: 代码编写技能                        │
│ (Code Writing)                              │
│ - scaffold                                  │
│ - class-design                              │
│ - function-impl                             │
├─────────────────────────────────────────────┤
│ Level 1: 基础设施技能                        │
│ (Foundation)                                 │
│ - file-create                               │
│ - file-structure                            │
│ - path-management                           │
└─────────────────────────────────────────────┘

使用顺序：
1. 先使用 Level 1 技能（基础设施）
2. 再使用 Level 2 技能（代码编写）
3. 然后使用 Level 3 技能（错误预防）
4. 接着使用 Level 4 技能（代码优化）
5. 最后使用 Level 5 技能（领域特定）
```

## 使用示例

### 场景 1：开发 Vulkan 后端

**任务**：为 FSR4 项目创建 Vulkan 后端模块

**使用的量子技能**：

```cpp
// 步骤 1：创建文件（Foundation - file-create）
// 文件：vulkan_backend.h / vulkan_backend.cpp

// 步骤 2：组织结构（Foundation - file-structure）
// 目录：src/main/cpp/fsr4/vulkan/

// 步骤 3：搭建脚手架（Code Writing - scaffold）
// 创建类框架、初始化方法

// 步骤 4：避免空指针（Error Prevention - null-safety）
// 检查所有 Vulkan 句柄、参数验证

// 步骤 5：格式化代码（Optimization - formatting）
// 统一缩进、空格、换行

// 步骤 6：规范命名（Optimization - naming）
// device_、commandPool_、pipeline_ 等

// 步骤 7：Vulkan 特定（Domain - vulkan-basics）
// 使用 VK_CHECKRESULT、检查 VK_NULL_HANDLE
```

### 场景 2：编写 ML 推理模块

**任务**：实现 ONNX 模型推理功能

**使用的量子技能**：

```cpp
// 步骤 1：创建文件（Foundation - file-create）
// onnx_inference.h / onnx_inference.cpp

// 步骤 2：搭建脚手架（Code Writing - scaffold）
// 定义接口、错误处理框架

// 步骤 3：避免空指针（Error Prevention - null-safety）
// 检查模型指针、输入数据指针

// 步骤 4：边界检查（Error Prevention - bounds-check）
// 检查输入维度、输出缓冲区大小

// 步骤 5：类型安全（Error Prevention - type-safety）
// 使用模板、类型转换验证

// 步骤 6：格式化代码（Optimization - formatting）
// 代码排版

// 步骤 7：规范命名（Optimization - naming）
// runInference()、inputTensor_ 等
```

### 场景 3：重构代码结构

**任务**：优化现有项目文件结构

**使用的量子技能**：

```cpp
// 步骤 1：分析当前结构（Foundation - file-structure）
// 检查模块划分、依赖关系

// 步骤 2：设计新结构（Foundation - file-structure）
// 定义新的目录层级

// 步骤 3：重新组织文件（Foundation - file-create）
// 移动文件到新位置

// 步骤 4：更新引用（Code Writing - scaffold）
// 更新 include 路径

// 步骤 5：代码审查（Error Prevention - null-safety）
// 检查是否有空指针引用

// 步骤 6：格式化（Optimization - formatting）
// 统一代码风格

// 步骤 7：验证（所有技能）
// 编译、测试、确认功能
```

## 技能组合策略

### 按任务类型组合

| 任务类型 | 必需技能 | 可选技能 |
|----------|----------|----------|
| **新项目启动** | file-structure, scaffold | file-create, formatting |
| **功能开发** | scaffold, null-safety | naming, formatting |
| **代码审查** | null-safety, bounds-check | naming, formatting |
| **性能优化** | bounds-check, type-safety | formatting |
| **错误修复** | null-safety, bounds-check | naming |
| **重构** | file-structure, naming | formatting, null-safety |

### 按复杂度组合

**简单任务**（1-2 个技能）：

```cpp
// 任务：添加一个辅助函数
scaffold + naming
```

**中等任务**（3-4 个技能）：

```cpp
// 任务：实现一个新的类
file-create + scaffold + null-safety + formatting
```

**复杂任务**（5+ 个技能）：

```cpp
// 任务：开发一个完整的模块
file-structure + file-create + scaffold + null-safety + 
bounds-check + formatting + naming + vulkan-basics
```

## 技能维护

### 添加新技能

1. **确定分类**：选择合适的类别（Foundation/Code Writing/Error Prevention/Optimization/Domain）
2. **创建目录**：`.trae/quantum-skills/<category>/<skill-name>/`
3. **编写 SKILL.md**：遵循标准模板
4. **更新索引**：在 README.md 中添加技能描述

### 更新技能

1. **修改 SKILL.md**：更新内容
2. **保持兼容性**：尽量不改变接口
3. **版本标记**：添加更新日期

### 删除技能

1. **检查依赖**：确保没有其他技能依赖
2. **删除目录**：移除技能文件夹
3. **更新索引**：从 README.md 中移除

## 最佳实践

### ✅ 正确使用

```cpp
// 按层级使用技能
Level 1: 先创建文件结构
Level 2: 再编写代码
Level 3: 然后添加错误检查
Level 4: 最后优化格式
Level 5: 应用领域知识
```

### ❌ 避免错误

```cpp
// ❌ 跳过层级
// 直接编写代码而不创建文件结构

// ❌ 过度使用
// 为简单任务使用所有技能

// ❌ 忽视依赖
// 使用高级技能而不先掌握基础技能
```

## 验证清单

使用量子技能后，检查：

- [ ] 选择了合适的技能？
- [ ] 按层级顺序使用？
- [ ] 技能组合合理？
- [ ] 遵循了技能指导？
- [ ] 达到了预期效果？
- [ ] 代码质量提升？
- [ ] 可维护性改善？

## 进阶主题

### 技能组合引擎

未来可以实现：

- **技能推荐系统**：根据任务推荐技能
- **技能冲突检测**：检测技能间的冲突
- **技能依赖分析**：分析技能依赖关系
- **自动化应用**：自动应用技能到代码

### 技能学习路径

**初学者**：
1. file-create
2. naming
3. formatting

**中级**：
4. scaffold
5. null-safety
6. bounds-check

**高级**：
7. file-structure
8. class-design
9. type-safety

**专家**：
10. vulkan-basics
11. fsr-integration
12. function-impl

## 总结

量子技能是一种创新的技能组织方法：

- **原子化** - 每个技能单一职责
- **组合化** - 按需灵活组合
- **层级化** - 清晰的依赖关系
- **可复用** - 适用于多个场景
- **可维护** - 易于更新和扩展

通过掌握这些量子技能，可以更高效、更专业地完成开发任务！
