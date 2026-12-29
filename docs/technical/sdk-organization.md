# FSR Mod SDK 整理文档

更新时间: 2026-04-10

> **历史记录（2026-11-04 标注）**：下文目录与整合脚本仅用于追溯，不是当前构建输入。当前 SDK 版本唯一来源是根目录 `gradle.properties` 的 `fidelityfx_sdk_version`；native 输入、暂存和哈希生成规则以 `AGENTS.md` 与 `src/main/cpp/NATIVE_STATUS.md` 为准。不要按本文旧路径恢复 SDK 副本。

---

## 一、SDK 存放位置

| 路径 | 内容 |
|------|------|
| `{AMD_SDK_PATH}\` | 主 SDK 仓库（干净） |
| `{PROJECT_ROOT}\amdsdk\amdsdk\` | 项目用 SDK（含历史副本） |

---

## 二、AMD 官方 FFX SDK 版本清单

### 2.2.0 — 最新版（含 FSR1/2/3/4）

**路径**: `{AMD_SDK_PATH}\FidelityFX-SDK-2.2.0\`

| 目录 | 内容 |
|------|------|
| `Kits/FidelityFX/api/` | FFX 通用 API 头文件 |
| `Kits/FidelityFX/backend/dx12/` | DX12 后端实现 |
| `Kits/FidelityFX/framegeneration/fsr3/` | FSR3 Frame Generation（**仅 DX12**，无 Vulkan） |
| `Kits/FidelityFX/framegeneration/fsr3/include/gpu/` | FSR3 GPU 资源类型定义 |
| `Kits/FidelityFX/upscalers/fsr3/` | FSR3 Upscaler（**仅 DX12**，无 Vulkan） |
| `Kits/FidelityFX/upscalers/fsr3/include/gpu/fsr1/` | FSR1 头文件 |
| `Kits/FidelityFX/upscalers/fsr3/include/gpu/fsr2/` | FSR2 头文件 |
| `Kits/FidelityFX/upscalers/fsr3/include/gpu/fsr3/` | FSR3 头文件 |
| `Kits/FidelityFX/upscalers/fsr3/include/gpu/fsr3upscaler/` | FSR3 Upscaler 头文件 |
| `include/` | **我补充的整合目录**（见第三章） |
| `src/backends/` | **我补充的 Vulkan 后端源码**（见第三章） |

**关键限制**:
- ❌ **无 Vulkan 后端源码**（`ffx_vk.cpp` 不存在）
- ❌ **无 FSR1/2/3/4 Vulkan 实现**
- ✅ 有完整的 FSR3 DX12 源码 + 头文件
- ⚠️ **Known Issue**: `readme.md` 明文写道 "Vulkan is currently not supported in FSR SDK 2.2"

---

### FSR3-3.0.4 — 最后一个有 Vulkan 后端的版本

**路径**: `{AMD_SDK_PATH}\FidelityFX-SDK-release-FSR3-3.0.4\`

| 目录 | 内容 |
|------|------|
| `sdk/include/FidelityFX/host/` | FFX 所有主版本头文件（fsr1/2/3/upscaler/opticalflow/frameinterpolation） |
| `sdk/include/FidelityFX/host/backends/vk/` | **Vulkan 后端头文件** `ffx_vk.h` |
| `sdk/include/FidelityFX/gpu/` | GPU 层头文件（fsr1/2/3/fsr3upscaler/opticalflow/spd...） |
| `sdk/src/backends/vk/` | **✅ 完整的 Vulkan 后端实现** |
| `sdk/src/backends/vk/ffx_vk.cpp` | **Vulkan 主文件（FSR1/2/3 Vulkan 全在此）** |
| `sdk/src/backends/vk/shaders/` | Vulkan shader 注册文件（FSR1/2/3/EASU/RCAS/Spd...） |
| `sdk/src/backends/shared/` | 后端共享代码 |
| `sdk/src/backends/components/` | 后端组件代码 |

**重要**: 这是唯一一个包含 `ffx_vk.cpp` 的 SDK 包。

---

### FSR4-SOURCE-CODE — FSR4 源码

**路径**: `{AMD_SDK_PATH}\FidelityFX-SDK-FSR4-SOURCE-CODE-main\`

| 目录 | 内容 |
|------|------|
| `Kits/FidelityFX/upscalers/fsr4/` | FSR4 Upscaler 源码 |
| `Kits/FidelityFX/upscalers/fsr4/dx12/` | FSR4 DX12 后端（`ffx_provider_fsr4_dx12.cpp`） |
| `Kits/FidelityFX/upscalers/fsr4/include/gpu/fsr4/` | FSR4 资源类型定义 |
| `Kits/FidelityFX/framegeneration/fsr3/` | FSR3 Frame Generation 源码 |

**关键限制**:
- ❌ **无 Vulkan 后端**（`ffx_provider_fsr4_vk.cpp` 不存在）
- ❌ **无 Vulkan shader 后端**
- ✅ 有完整的 FSR4 DX12 源码

---

### OptiScaler-0.9

**路径**: `{AMD_SDK_PATH}\OptiScaler-0.9\`

第三方 AMD 驱动级 FSR 集成方案（非官方 SDK）：
- `OptiScaler/` — 主要源码
- `OptiScaler/include/` — 头文件（fsr2/fsr3 变体）
- `external/` — 第三方依赖

---

## 三、整合后的 SDK 结构（项目使用）

**目标路径**: `{AMD_SDK_PATH}\FidelityFX-SDK-2.2.0\`

在 2.2.0 基础上整合了 3.0.4 的 Vulkan 后端：

```
FidelityFX-SDK-2.2.0/
├── include/FidelityFX/
│   ├── host/                    ← 整合自 3.0.4（所有主版本头文件）
│   │   ├── ffx_fsr1.h
│   │   ├── ffx_fsr2.h
│   │   ├── ffx_fsr3.h
│   │   ├── ffx_fsr3upscaler.h
│   │   ├── ffx_frameinterpolation.h
│   │   ├── ffx_opticalflow.h
│   │   ├── ffx_interface.h
│   │   ├── backends/
│   │   │   └── vk/
│   │   │       └── ffx_vk.h    ← 来自 3.0.4
│   ├── gpu/                    ← 来自 2.2.0 Kits
│   │   ├── fsr1/
│   │   ├── fsr2/
│   │   ├── fsr3/
│   │   ├── fsr3upscaler/
│   │   ├── opticalflow/
│   │   └── spd/
├── src/backends/
│   ├── vk/
│   │   ├── ffx_vk.cpp          ← 来自 3.0.4（FSR1/2/3 Vulkan 实现）
│   │   ├── CMakeLists.txt
│   │   └── shaders/            ← shader 注册定义
│   ├── shared/                 ← 来自 3.0.4
│   └── components/            ← 来自 3.0.4
└── Kits/                      ← 来自 2.2.0 原始结构
```

---

## 四、Vulkan 支持状态总结

| FSR 版本 | Vulkan 头文件 | Vulkan 源码 | 备注 |
|---------|-------------|-----------|------|
| FSR1 | ✅ 3.0.4 | ✅ `ffx_vk.cpp` | 完整 |
| FSR2 | ✅ 3.0.4 | ✅ `ffx_vk.cpp` | 完整 |
| FSR3 | ✅ 3.0.4 | ✅ `ffx_vk.cpp` | 完整 |
| FSR4 | ❌ 无 | ❌ 无 | AMD 未放出，需自写 Vulkan 后端 |

**FSR4 Vulkan 后端工作量估算**：
- ML 算子着色器 HLSL→SPIR-V 转换（几十种算子）
- `ffxProvider_FSR4` Vulkan 版本实现
- 资源绑定和调度逻辑适配
- 权重格式转换（DXIL→SPIR-V）

---

## 五、其他依赖库

### Vulkan SDK

**版本**: 1.4.341.1
**路径**: `C:\VulkanSDK\1.4.341.1\`

已包含所有必要的 Vulkan 扩展定义。

### 缺失的库（链接错误来源）

| 库 | 用途 | 状态 |
|----|------|------|
| glslang | GLSL→SPIR-V 编译 | ❌ 未找到预编译库 |
| spirv_cross | SPIR-V 反射/转换 | ❌ 未找到预编译库 |
| GPUPerfAPI | 性能分析 | ⚠️ 可选，已排除 |

**解决方案**：项目已有预编译 SPIR-V 文件（`src/main/resources/shaders/spirv/`），GLSL 编译功能为可选项，无需强制链接。

---

## 六、CMakeLists.txt 当前配置

```cmake
# SDK 根目录
set(FIDELITYFX_SDK_ROOT "{AMD_SDK_PATH}/FidelityFX-SDK-2.2.0")

# 头文件搜索路径
${FIDELITYFX_SDK_ROOT}/include
${FIDELITYFX_SDK_ROOT}/include/FidelityFX/gpu
${FIDELITYFX_SDK_ROOT}/include/FidelityFX/host
${FIDELITYFX_SDK_ROOT}/include/FidelityFX/host/backends/vk

# 链接的预编译库
ffx_backend_vk_x64.lib   # Vulkan 后端（预编译）
ffx_fsr1_x64.lib        # FSR1（预编译）
ffx_fsr2_x64.lib        # FSR2（预编译）
ffx_fsr3_x64.lib        # FSR3（预编译）
ffx_fsr3upscaler_x64.lib
ffx_frameinterpolation_x64.lib
ffx_opticalflow_x64.lib
ffx_spd_x64.lib
```

---

## 七、构建验证结果

| 阶段 | 结果 |
|------|------|
| 编译错误 | ✅ 0个 |
| 链接错误 | ⚠️ glslang/spirv_cross 未链接（可选功能） |
| 预编译 SPIR-V | ✅ FSR1/2/3 shader 已就绪 |

---

## 八、建议的优化方向

1. **排除 GLSL 编译相关代码** — 项目已有预编译 SPIR-V，移除 glslang 依赖
2. **实现 FSR4 Vulkan 后端** — 参考 `ffx_provider_fsr4_dx12.cpp` 结构，为 FSR4 写 Vulkan Provider
3. **清理重复 SDK** — 删除 `framegeneration/amdsdk/amdsdk/` 下的历史副本
