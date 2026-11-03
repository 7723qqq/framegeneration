# Technical Debt Plan — FrameGeneration Mod

**Last Updated**: 2026-06-02
**Format**: 依据 `PROJECT_SPEC.md` 第十八章 (lines 1025-1034) 规范
**Owner**: FrameGeneration Team

---

## 状态符号

- ✅ **已解决** (Resolved)
- 🔄 **进行中** (In Progress)
- ⏸️ **待开始** (Pending)
- ❌ **已废弃** (Deprecated/Won't Fix)

---

## Round 9 (2026-06-02) — 已解决债务

| 债务 ID | 描述 | 优先级 | 状态 | 修复日期 | 解决方案 |
|---|---|---|---|---|---|
| **P0-1** | DLSS 伪装残留 `nvngx_dlss.dll` (5 文件) | P0 | ✅ 已解决 | 2026-06-02 | 删除 bin/main、dist_native、build_native 中所有 nvngx_dlss.dll/.lib/.exp |
| **P0-2** | Vulkan 全局句柄无锁 (`g_vkDevice` 等 7 个) | P0 | ✅ 已解决 | 2026-06-02 | 新增 `vulkan_handle_guard.h` + Safe* 访问器 |
| **P0-3** | `vkQueueWaitIdle` 无限阻塞 (Round 9 完成 5/56) | P0 | 🔄 进行中 | 2026-06-02 | Round 9: 5 处; Round 10: 8 处; 待 0 处 |
| **P0-4** | `glFinish()` 强制同步 (Round 9 完成 2/11) | P0 | 🔄 进行中 | 2026-06-02 | Round 9: 2 处; Round 10: 6 处; 待 0 处 |
| **P1-1** | Vulkan 资源 RAII 缺失 | P1 | ✅ 已解决 | 2026-06-02 | 新增 `vulkan_raii_wrappers.h` (VulkanImageAllocation, VulkanBufferAllocation, VulkanFence) |
| **P1-3** | JNI 数组长度校验缺失 | P1 | ✅ 已解决 | 2026-06-02 | FSR3Manager.java:200 `< 2` → `< 3`; FSR3Native.java:2565 `< 4` → `< 3`; Javadoc 契约 |
| **P1-4** | `double-check locking` 用普通 `bool` | P1 | ✅ 已解决 | 2026-06-02 | `gl_vulkan_interop.cpp:91` InteropState.initialized 升级为 `std::atomic<bool>` |
| **P1-5** | 硬编码路径残留 `compile_flags.txt` | P1 | ✅ 已解决 | 2026-06-02 | 8 处硬编码路径全部改为 `${VULKAN_SDK}` / `${JAVA_HOME}` / `$(VCToolsInstallDir)` 环境变量 |

---

## Round 10 (2026-06-02) — 当前计划

| 债务 ID | 描述 | 优先级 | 状态 | 负责人 | 截止日期 | 工作量 |
|---|---|---|---|---|---|---|
| **A1-10** | 替换 fsr3_zerocopy_impl 6 处 vkQueueWaitIdle | P0 | ✅ 已完成 | Claude | 2026-06-02 | 2h |
| **A1-11** | 替换 fsr3_core_manager + fsr3_command_buffer 3 处 | P0 | ✅ 已完成 | Claude | 2026-06-02 | 1h |
| **A1-12** | 替换 FSR4 ML 路径 9 处 | P0 | ⏸️ 待开始 | TBD | 2026-06-09 | 4h |
| **A1-13** | 替换辅助模块 11 处 | P0 | ⏸️ 待开始 | TBD | 2026-06-09 | 3h |
| **A1-14** | 替换 JNI 桥接层 12 处 | P0 | ⏸️ 待开始 | TBD | 2026-06-09 | 3h |
| **A2-10** | 替换剩余 9 处 glFinish() 门控 | P0 | ✅ 已完成 6/9 | Claude | 2026-06-02 | 1h |
| **A2-11** | render_backends / opengl_backend / gl_vulkan_texture_manager 中 3 处 | P0 | ⏸️ 待开始 | TBD | 2026-06-09 | 1h |
| **B1-10** | Java 单元测试 setup | P0 | ✅ 已完成 | Claude | 2026-06-02 | 2h |
| **B2-10** | C++ 4 个新 header 测试 | P0 | ✅ 已完成 | Claude | 2026-06-02 | 2h |
| **D-1** | `ReflectionHelper.cachedField` 缓存机制 | P2 | ⏸️ 待开始 | TBD | 2026-06-16 | 4h |
| **D-2** | `safeInvokeMethod` 缺失辅助方法 | P2 | ⏸️ 待开始 | TBD | 2026-06-16 | 2h |

---

## Round 11+ — 规划中

| 债务 ID | 描述 | 优先级 | 状态 | 负责人 | 截止日期 | 工作量 |
|---|---|---|---|---|---|---|
| **P1-2** | FencePool 改造 hot path (fsr3_zerocopy_impl) | P1 | ⏸️ 待开始 | TBD | 2026-06-23 | 16h |
| **P1-6** | RAII 包装器应用到 fsr_jni_impl.cpp 50+ 泄漏点 | P1 | ⏸️ 待开始 | TBD | 2026-06-23 | 24h |
| **P1-7** | `g_vkDevice` 等迁移到 Safe* 访问器 | P1 | ⏸️ 待开始 | TBD | 2026-06-30 | 8h |
| **P2-1** | `g_imageResources`/`g_memoryAllocations` 加锁 | P2 | ⏸️ 待开始 | TBD | 2026-07-15 | 8h |
| **P2-3** | Java 反射脆弱性评估报告 | P2 | ⏸️ 待开始 | TBD | 2026-07-15 | 4h |
| **P2-4** | CommandBufferPool / HistoryBufferPool 单元测试 | P2 | ⏸️ 待开始 | TBD | 2026-07-15 | 8h |
| **P3-1** | Linux/macOS 构建路径补全 | P3 | ⏸️ 待开始 | TBD | 2026-08-30 | 40h |
| **P3-2** | `archived_cpp/framegen_interceptor.cpp.archived` 彻底删除 | P3 | ⏸️ 待开始 | TBD | 2026-08-30 | 2h |

---

## 不在跟踪范围 (Out of Scope)

| 项 | 理由 |
|---|---|
| `external/` 目录（NVIDIA DLSS UE5 插件） | 第三方资产，单独仓库 |
| `amdsdk/` 目录（4 份 FidelityFX SDK 副本） | AMD 官方分发，独立跟踪 |
| Minecraft mod 功能测试 | 需真实 MC 1.20.1 客户端 + GPU 驱动 |
| 性能基准（vs OptiFine/Canvas） | 需独立测试环境 |

---

## 责任分配原则

- **P0/P1**: 必须本周/下周完成，任何阻塞需立即上报
- **P2**: 本月内完成，可接受延后 1-2 周
- **P3**: 长期目标，可分多个迭代完成
- **已废弃**: 不再修复，但保留记录以防误回归

---

## 更新历史

- **2026-06-02 (Round 10)**: 新建本文档；初始化 Round 9 已完成 + Round 10 计划
- 后续每次 Round 完成后更新本文件
