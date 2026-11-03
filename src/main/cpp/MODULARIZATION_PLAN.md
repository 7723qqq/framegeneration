# FSR JNI 模块化重构计划

## 概述

本文档描述了将 `fsr_jni_impl.cpp` (9495 行) 重构为模块化 C++ 文件的计划和当前进度。

## 目标

将 monolithic `fsr_jni_impl.cpp` 拆分为职责分明的模块：
- 提升代码可维护性
- 改善编译时间
- 便于团队协作

## 已创建的模块文件

### 1. fsr_jni_utils.cpp (567 行) ✅ 完成

**功能**: 工具函数和辅助结构体
- OpenGL 函数宏重定向
- FencePool 围栏池
- HistoryBufferPool 历史缓冲区池
- UICompositeResources UI 合成资源
- 虚拟设备检测
- OpenGL 扩展检查

**包含的 JNI 函数**: 无 (纯工具函数)

### 2. fsr_jni_core.cpp (351 行) ✅ 完成

**功能**: 核心初始化和生命周期管理
- JNI_OnLoad 库加载入口
- 库初始化/清理
- 版本信息查询
- 状态查询

**包含的 JNI 函数**:
- `isNativeLibraryLoaded`
- `isInitialized`
- `getBackendName`
- `getVersion`
- `getFSR3Version`
- `getNativeBuildInfo`
- `getWindowHandle` (2个重载)
- `initialize`
- `cleanup`
- `cleanupFSR3Native`
- `shutdown`
- `getSupportedFSRVersions`
- `getCurrentFSRVersion`

### 3. fsr_jni_fsr4.cpp (1072 行) ✅ 完成

**功能**: FSR4 AI 升级模块
- FSR4 初始化/清理
- Vulkan 计算管线调度
- 轻量级神经网络管线
- 性能统计

**包含的 JNI 函数**:
- `initializeFSR4`
- `cleanupFSR4`
- `dispatchFSR4Pipeline`
- `initializeFSR4System`
- `cleanupFSR4System`
- `isFSR4Available`
- `isFSR4Initialized`
- `setFSRSharpness`
- `getFSRSharpness`
- `setFSR4QualityMode`
- `setFSR4AsyncInfer`
- `setFSR4TensorCores`
- `setFSR4CacheEnabled`
- `setFSR4NetworkType`
- `getFSR4NetworkType`
- `setFSR4DebugEnabled`
- `getFSR4DebugInfo`
- `resetFSR4Stats`
- `getFSR4Stats`

## 待创建模块

### 4. fsr_jni_vulkan.cpp (待完成)

**功能**: Vulkan 后端管理
- Vulkan 设备初始化
- 命令缓冲区管理
- 管线状态管理

### 5. fsr_jni_upscaling.cpp (待完成)

**功能**: FSR1/2/3 升级功能
- FSR 升级调度
- 锐度控制
- 质量模式设置

### 6. fsr_jni_framegen.cpp (待完成)

**功能**: 帧生成功能
- 帧生成初始化
- 插帧调度
- 运动矢量处理

### 7. fsr_jni_blend.cpp (待完成)

**功能**: 混合操作
- FSR4 输出混合
- UI 合成
- 多重采样

### 8. fsr_jni_motion.cpp (待完成)

**功能**: 运动矢量处理
- 运动矢量生成
- 相机抖动
- 投影矩阵管理

### 9. fsr_jni_texture.cpp (待完成)

**功能**: 纹理管理
- GL/Vulkan 纹理互操作
- 纹理导入/导出
- 共享资源管理

### 10. fsr_jni_sync.cpp (待完成)

**功能**: 同步机制
- 信号量管理
- 围栏同步
- 帧同步

## 集成问题

### 问题 1: Java 命名约定

Java 端使用 `native*` 前缀方法名：
```java
public static native long nativeInitialize(...);
public static native void nativeCleanup();
```

对应的 C++ JNI 函数名：
```cpp
Java_com_framegeneration_fsr3_FSR3Native_nativeInitialize
Java_com_framegeneration_fsr3_FSR3Native_nativeCleanup
```

**现状**: `fsr_jni_impl.cpp` 中有非 `native` 前缀版本 (`initialize`, `cleanup`)，而 `fsr_jni_missing_impl.cpp` 中有 `native` 前缀版本。

### 问题 2: 重复符号

模块文件 (`fsr_jni_core.cpp`, `fsr_jni_fsr4.cpp`) 与 `fsr_jni_impl.cpp` 包含相同名称的 JNI 函数。如果同时编译，会产生链接器重复定义错误。

**解决方案**: 
1. 从 `fsr_jni_impl.cpp` 中移除已提取的函数
2. 替换为 `#include "fsr_jni_*.cpp"` (不行，C++ 不支持)
3. 正确方案：直接移除重复函数，让模块文件提供实现

## 集成步骤

### 第一阶段: 修复模块 (已完成 ✅)

1. ✅ 创建 `fsr_jni_utils.cpp`
2. ✅ 创建 `fsr_jni_core.cpp`
3. ✅ 创建 `fsr_jni_fsr4.cpp`
4. ⏳ 验证模块与 Java 签名匹配

### 第二阶段: 清理 fsr_jni_impl.cpp (待完成)

1. ⏳ 移除 `fsr_jni_core.cpp` 中已有的函数 (fsr_jni_impl.cpp 第 2700+ 行)
2. ⏳ 移除 `fsr_jni_fsr4.cpp` 中已有的函数 (fsr_jni_impl.cpp 第 2412-2500, 4585-4592, 7861-7931 行)
3. ⏳ 移除 `fsr_jni_utils.cpp` 中已有的函数定义
4. ⏳ 保留仅在 fsr_jni_impl.cpp 中存在的唯一函数

### 第三阶段: 启用模块编译 (待完成)

1. ⏳ 取消 CMakeLists.txt 中的注释
2. ⏳ 验证编译通过
3. ⏳ 验证功能正常

### 第四阶段: 完成剩余模块 (待完成)

1. ⏳ 创建 `fsr_jni_vulkan.cpp`
2. ⏳ 创建 `fsr_jni_upscaling.cpp`
3. ⏳ 创建 `fsr_jni_framegen.cpp`
4. ⏳ 创建 `fsr_jni_blend.cpp`
5. ⏳ 创建 `fsr_jni_motion.cpp`
6. ⏳ 创建 `fsr_jni_texture.cpp`
7. ⏳ 创建 `fsr_jni_sync.cpp`

## 文件统计

| 文件 | 行数 | 状态 |
|------|------|------|
| fsr_jni_impl.cpp | 9495 | 原始文件 |
| fsr_jni_utils.cpp | 567 | ✅ 完成 |
| fsr_jni_core.cpp | 351 | ✅ 完成 |
| fsr_jni_fsr4.cpp | 1072 | ✅ 完成 |
| **模块总计** | **1990** | - |
| fsr_jni_vulkan.cpp | - | ⏳ 待创建 |
| fsr_jni_upscaling.cpp | - | ⏳ 待创建 |
| fsr_jni_framegen.cpp | - | ⏳ 待创建 |
| fsr_jni_blend.cpp | - | ⏳ 待创建 |
| fsr_jni_motion.cpp | - | ⏳ 待创建 |
| fsr_jni_texture.cpp | - | ⏳ 待创建 |
| fsr_jni_sync.cpp | - | ⏳ 待创建 |

## 注意事项

1. **保持向后兼容**: 提取函数时，确保行为与原文件完全一致
2. **处理依赖关系**: 模块间可能有依赖，确保正确包含头文件
3. **测试**: 每个模块完成后进行编译测试
4. **文档**: 更新 AGENTS.md 记录模块结构

## 相关文件

- `fsr_jni_impl.cpp`: 原始 monolithic 实现 (9495 行)
- `fsr_jni_impl.h`: JNI 接口头文件
- `fsr_jni_base.cpp`: JNI 基类
- `fsr_jni_base.h`: JNI 基类头文件
- `fsr_jni_globals.cpp`: 全局变量定义
- `fsr_jni_globals.h`: 全局变量声明
- `fsr_jni_missing_impl.cpp`: 缺失的 JNI 实现
- `fsr_jni_texture_utils.cpp`: 纹理工具函数

## 更新记录

- 2024-06-01: 创建模块化计划文档
- 2024-06-01: 完成 fsr_jni_utils.cpp, fsr_jni_core.cpp, fsr_jni_fsr4.cpp
