# 代码审查报告 — cleanup-backup-20260416213427 分支

> **审查范围**：`cleanup-backup-20260416213427` vs `master`（98 次提交 / 11594 文件 / +4.35M / -1.55M 行）
> **审查维度**：架构与模块化 + P0 规范合规性 + 代码正确性 / 回归风险
> **审查方法**：自动化扫描（grep / 计数）+ 5 路并行 subagent 抽样深读 + 关键证据人工复核
> **基准文档**：`AGENTS.md` (Round 1-8+ 重构笔记) + `PROJECT_SPEC.md` (1172 行) + `CLAUDE.md` (P0 规则 + 禁区 + 已知技术债)
> **日期**：2026-06-02

---

## 0. 分支意图与现状摘要

**这是一个 8+ 轮 JNI 模块化重构 + 全量清理的"备份前快照"分支**：
- ✅ **正面**：原始 9495 行 `fsr_jni_impl.cpp` 单体 → 拆为 35 个模块，167 个 JNI 函数分离；warning 134 → 83 (-38%)；152 .obj 编译通过；27/27 单测通过
- ⚠️ **风险**：本分支"清"了 11594 个文件，但**留下了多处新的 P0 违规**和**违反禁区**的改动，且 git status 显示仍有 327 个文件处于 M 状态（未提交或回退）

**问题严重程度分布**：3 P0 严重阻塞 / 12 P0 高优先级 / 19 P1 应修 / 14 P2 风格

---

## 1. 严重程度分级汇总

| 等级 | 数量 | 必须合并前修复 |
|---|---|---|
| **P0 严重** | 3 | ✅ 阻塞合并 |
| **P0 高优** | 12 | ✅ 阻塞合并 |
| **P1 应修** | 19 | 建议合并前 |
| **P2 风格** | 14 | 可延后 |

---

## 2. P0 严重 — 阻塞合并

### 🔴 P0-CRITICAL-1：archived_cpp/ 仍被大规模修改（违反禁区）

**位置**：`archived_cpp/` 共 **4809 个文件 / 2,688,388 行新增**

**证据**：
```
 archived_cpp/native_src/gl_vk_interop.cpp          |  1974 +
 archived_cpp/native_src/gpu_perf_api.cpp           |   565 +
 archived_cpp/native_src/vk_backend_init.cpp        |  1063 +
 archived_cpp/native_src/vk_pipeline_state_map.cpp  |   336 +
 archived_cpp/native_src/zero_frame_sync.cpp        |  2758 ++
 archived_cpp/vulkan_renderpass.h                   |   335 +
 archived_cpp/vulkan_shared_image.cpp               |  1197 +
 archived_cpp/zero_copy_import.cpp                  |   814 +
 ...4809 files changed, 2688388 insertions(+)
```

**影响**：
- **直接违反 CLAUDE.md 禁区**："不要修改 `archived_cpp/`（历史归档；新改动只发生在 `src/main/cpp/` + `amdsdk/`）"
- 仓库膨胀 1+ GB；`archived_cpp/fidelityfx-official/include/FidelityFX/gpu/cacao/...` 等成百个头文件被反复覆盖
- 拖累 git clone / fetch；与"清理"分支意图矛盾

**修复方向**：
```bash
git checkout master -- archived_cpp/    # 完全还原到 master 状态
# 或
git rm -r archived_cpp/                # 整目录删除（如果不再需要）
```

---

### 🔴 P0-CRITICAL-2：`fsr_jni_missing_impl.cpp` 1782 行占位/桩代码文件

**位置**：`src/main/cpp/fsr_jni_missing_impl.cpp`（1782 行，73 KB；磁盘存在但**未加入 CMake**）

**证据**：
- 包含 **171 个 `JNIEXPORT` 占位函数**（占 C++ 端 413 个 JNIEXPORT 的 **41%**）
- 函数体几乎都是 `return 0/true/false/VK_NULL_HANDLE/JNI_OK;` 或 `{}`（空体）
- 文件头注释自承："Each method logs a warning on first call and returns a safe default"
- 已在 `src/main/cpp/CMakeLists.txt` 和根 `CMakeLists.txt` 中 grep 确认**未被引用**（grep -c = 0）

**典型证据**（已人工复核）：
```cpp
// line 207-210
JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeGenerateInterpolatedFrame(...)
{ return 0; }

// line 270
JNIEXPORT jlong JNICALL Java_..._nativeGetWindowHandle(...) { return 0; }

// line 301
JNIEXPORT void JNICALL Java_..._DepthFacade_nativeSetDepthPlanes(...) {}
```

**影响**：
- **直接违反 P0 规则 3**（"零 TODO/占位符 — 禁 TODO/FIXME/XXX/HACK、空函数、stub、`unimplemented()`、模拟实现"）
- 风险敞口：任何开发者误改 `CMakeLists.txt` 加入这个文件 → 171 个符号与 `fsr_jni_*.cpp` 实际模块双重定义 → 链接失败 LNK2005
- 与 `fsr_jni_impl.cpp` 233 行的"精瘦协调文件"目标自相矛盾

**修复方向**：
```bash
git rm src/main/cpp/fsr_jni_missing_impl.cpp
# 同时在 .gitignore 加入 fsr_jni_missing_impl.cpp 防止再次入库
```

---

### 🔴 P0-CRITICAL-3：Java 端 20+ native 声明无 C++ 实现

**位置**：`src/main/java/com/framegeneration/fsr3/FSR3Native.java` 256 个 unique native 声明

**Java 声明但 C++ 端无实现**（已排除 `fsr_jni_missing_impl.cpp` 占位）：
```
getJitterOffset                              # 内部 facade 包装，仍缺底层
getStats
importGLTexture
nativeCleanupFSR3ZeroCopy
nativeCleanupVulkanBackend
nativeComputeJitterOffset
nativeCreateFSR3ContextFull
nativeDestroyFSR3Context
nativeDestroyFSR3ContextFull
nativeDispatchFSR3Full
nativeDispatchFSR3ZeroCopy
nativeDispatchFSR3ZeroCopyWithSemaphores
nativeGetBackendName
nativeGetFrameTimingStats
nativeGetSupportedFSRVersions
nativeImportGLTextureToVulkan
nativeInitializeFSR3ZeroCopy
nativeInitializeVulkanBackend
nativeIsFrameGenerationSupported
nativeSetDepthVisualization
```

**影响**：
- 运行时首次调用即抛 `UnsatisfiedLinkError`
- FSR3 零拷贝 / 帧生成 / GL↔Vulkan 互操作 三条核心路径首次调用即失败
- 已知 Java 端有 18 处 `catch (UnsatisfiedLinkError e) { return; }` 静默吞错 → 故障不可见
- **直接违反 P0 规则 4**（"完整错误处理 — 失败必须输出错误码+函数+文件+行号"）

**修复方向**：
1. 在 `git log --all -p` 中查找这些方法被拆分到哪个 `fsr_jni_*.cpp`（可能在 `_v2.cpp` 或 `_full` 后缀文件）
2. 若确实被误删：从 git reflog 找回或重新实现
3. Java 端删除静默 catch，强制 rethrow 或设置 `nativeAvailable=false` 哨兵

---

## 3. P0 高优（按模块分组）

### 3.1 SDK 集成层（FSR1/2/3/4 + AFMF）

#### 🔴 P0-SDK-1：FSR2 Vulkan 后端空 stub（降级链断点）

**位置**：`src/main/cpp/fsr2_vulkan.cpp:2075-2095`（已人工复核）

**证据**：
```cpp
FSR3Result FSR2_Vk_Upsample(FSR3Context context, const FSR3DispatchParams* params) {
    if (!context || !params) return FSR3_ERROR_INVALID_ARGUMENT;
    FSR2VkContextInternal* ctx = (FSR2VkContextInternal*)context;
    if (!ctx->initialized) return FSR3_ERROR_NOT_INITIALIZED;
    return FSR3_OK;   // ← 上采样什么都没做
}
// FSR2_Vk_RCAS(...) 同样空实现
```

**影响**：
- 当 Java 走 FSR2 Vulkan 降级路径（FSR4→FSR3→FSR2 降级链最后一环）时，**返回 FSR3_OK 但画面不变化**
- 抗锯齿（RCAS）和上采样（Upsample）永久丢失
- **直接违反 P0 规则 3**（空实现）+ **P0 规则 10**（降级链）

**修复方向**：合并到 `fsr2_temporal_upscale.cpp`（1200+ 行独立实现在那里），或暴露 `bypassUpsample`/`bypassRCAS` 标志让 Java 跳过

---

#### 🔴 P0-SDK-2：FSR4 driver 接口含 "minimal stubs" 注释 + 硬编码错误常量

**位置**：`src/main/cpp/fsr4/driver/fsr4_driver_interface.cpp:22, 33-37`（已人工复核）

**证据**：
```cpp
// line 22
// For newer Windows SDK, define minimal stubs to avoid including the broken header
typedef long NTSTATUS;
#define D3DKMT_OPENFROMHND (0x00000001UL)   // 实际值是 0x2，错误！

// line 33-37
// spdlog stub implementations for Windows build
#define SPDLOG_ERROR(fmt, ...) do { fprintf(stderr, "[ERROR] " fmt "\n", ##__VA_ARGS__); } while(0)
// ... SPDLOG_DEBUG/INFO/TRACE 同样 stub
```

**影响**：
- `D3DKMT_OPENFROMHND = 0x1` 是硬编码错误（Windows 实际为 `0x2`），新 SDK 下走错分支
- `hkgetModelBlobSDK` / `hkcreateModelSDK` 拿到的是字符串指针 `modelBlobPattern` 强制转函数指针 → **直接 SIGSEGV**
- spdlog 用宏吞掉 → 日志级别丢失，线上问题不可调试
- **直接违反 P0 规则 3**（stub 实现）

**修复方向**：
- CMake 中按 `NTDDI_VERSION` 切换 include 策略（`#include <d3dkmthk.h>` 必须配 WDK 10.0.22621+）
- spdlog 静态库链入 `spdlog::spdlog`

---

#### 🔴 P0-SDK-3：FSR3 SDK re-init 路径漏 free scratch buffer

**位置**：`src/main/cpp/fsr3_sdk_impl.cpp:107-130`

**证据**：
```cpp
if (g_fsr3SDKContext.initialized) {
    ffxFsr3ContextDestroy(&g_fsr3SDKContext.context);
    g_fsr3SDKContext.initialized = false;
    // ← scratchBuffer 没 free
}
g_fsr3SDKContext.scratchBuffer = malloc(scratchSize);  // 覆盖指针，旧 buffer 泄漏
```

**影响**：分辨率变更每次泄漏 64-256MB / context；进程 RSS 永久增长

**修复方向**：在 destroy 分支同时 `free(scratchBuffer)` 并置 `nullptr`，或复用已分配指针

---

#### 🔴 P0-SDK-4：降级链在 `fsr3_core_functions.cpp` 中断裂

**位置**：`src/main/cpp/fsr3_core_functions.cpp`（仅 174 行）

**证据**：该文件只声明 FSR3 包装，**无 FSR4→FSR3→FSR2→FSR1 分发逻辑**

**影响**：
- 硬件不支持 FSR4 时直接返回 false，FSR2/FSR1 永不被调用
- **直接违反 P0 规则 10**（降级链 FSR4→FSR3→FSR2→FSR1→disabled）

**修复方向**：在 `FSR3Native_Initialize` 失败后自动调 `fsr2_temporal_upscale_init`，再失败才到 `fsr1_upscale`

---

### 3.2 Java 渲染管线

#### 🔴 P0-JAVA-1：Mixin 注入优先级冲突

**位置**：`src/main/java/com/framegeneration/mixin/MixinOfficialFSRIntegration.java`（493 行，3 个 `@Inject` 全为 HEAD/RETURN）

**证据**：优先级 950，与 `MixinGameRenderer` 1000 形成冲突；HEAD+RETURN 双注入在 `GameRenderer.render` 链路可能双重初始化 FSR 上下文

**影响**：渲染管线状态机不确定行为

**修复方向**：检查 `@Mixin(value = ..., priority = ...)` 顺序；保留单一权威入口

---

#### 🔴 P0-JAVA-2：Java 端吞 UnsatisfiedLinkError

**位置**：`FSR3Native.java:44, 821, 1603`

**证据**：
```java
catch (UnsatisfiedLinkError e) { return; }  // 静默吞错
```

**影响**：
- 调用方无感知 → 全局 native 状态错位而继续运行
- 引发后续 native 调用崩溃（无清晰根因）
- **直接违反 P0 规则 4**（完整错误处理）

**修复方向**：catch 后 rethrow 或设置 `nativeAvailable=false` 哨兵，强制上层走降级链

---

#### 🔴 P0-JAVA-3：核心管理器 0 处 try-with-resources

**位置**：`FSRInitializationManager.java:545`（1085 行大改后），`OptimizedGLVulkanFSR.java:2518` 行

**证据**：0 处 `try (` 表达式；`try {` 15/48 处均手写 try-catch

**影响**：Vulkan/GL 句柄在 init/cleanup 多路径上重复；C++ 侧已审计 50+ 资源泄漏热点，Java 侧未审计

**修复方向**：用 AutoCloseable 包装 OpenGL handle（`glDeleteTextures` via Cleaner），与 `try (var h = ...)` 配合

---

### 3.3 Vulkan 资源 / 线程安全

#### 🔴 P0-VK-1：零帧同步 `waitTimelineSemaphore(... UINT64_MAX)` 永久阻塞

**位置**：`src/main/cpp/zero_frame_sync.cpp:390`

**证据**：在 `beginFrame` 路径上以 `UINT64_MAX` 调用 timeline 等待，**未设超时**

**影响**：Vulkan 设备丢失时线程可被永久阻塞；同文件 :361/:378 用 100ms 级超时，此处破坏一致性

**修复方向**：改用 100ms 级别超时（与同文件 :361/:378 的 fence 超时保持一致）

---

#### 🔴 P0-VK-2：`destroyVulkanSharedSemaphore` 未检查返回码

**位置**：`src/main/cpp/fsr_jni_semaphore.cpp:114`

**影响**：设备处于不稳定状态时无错误反馈；与项目其他 541 处 `VK_CHECKRESULT` 模式不一致

---

#### 🔴 P0-VK-3：`vulkan_shared_image.cpp:303-312` 销毁顺序隐患

**位置**：`vulkan_shared_image.cpp:303-312`

**影响**：`vkCreateImageView` 失败时已分配的任何 descriptor 或 memory bindings 未释放；**CLAUDE.md 已知技术债 #1**

---

### 3.4 构建系统 / CI

#### 🔴 P0-CI-1：`static-analysis.yml` 调用未声明的 `checkstyleMain`

**位置**：`.github/workflows/static-analysis.yml:168`

**证据**：`.\gradlew.bat compileJava checkstyleMain --no-daemon`；`build.gradle` 中 grep `checkstyle` 计数 = 0（未声明）

**影响**：
- `java-errorprone` job 必失败 → `analysis-gate` 阻断 → 整个 strict 流水线红
- **直接对应 CLAUDE.md 已知问题**（line 47）

**修复方向**：删除 `checkstyleMain`，或先在 `build.gradle` 注册 checkstyle 任务

---

#### 🔴 P0-CI-2：`ONNXRUNTIME_DIR` 路径缺失被静默降级

**位置**：`src/main/cpp/CMakeLists.txt:194` `set(ONNXRUNTIME_DIR "${CMAKE_SOURCE_DIR}/../../../external/onnxruntime")`

**影响**：`external/onnxruntime/include/onnxruntime_cxx_api.h` 缺失时 `ONNXRUNTIME_FOUND=FALSE` → 走 fallback，**FSR4 ML 路径静默降级不报错**，掩盖真实构建状态

**修复方向**：在 `find_path` 后用 `message(WARNING ...)` 列出缺失的 FSR4 后端

---

### 3.5 删除文件 / 备份残留

#### 🔴 P0-FILE-1：Agent 配置污染（35+ 文件入库）

**位置**：`.harness/`(6), `.arts/`(2), `.claude/settings.local.json`, `.codebuddy/plans/`(2), `.mavis/plans/`(6), `.opencode/tmp/*.node`(6), `.qwen/`, `.trae/quantum-skills/`(8), `.index/index.sqlite`

**影响**：
- 跨 AI 工具污染；个人配置泄露
- `*.node` 二进制文件 + `index.sqlite` 数据库文件入库
- 不应跨环境共享的本地工具配置

**修复方向**：
```bash
# .gitignore 增加：
/.harness/
/.arts/
/.codebuddy/
/.mavis/
/.opencode/
/.qwen/
/.trae/
/.index/
/.claude/settings.local.json
git rm -r --cached .harness .arts .codebuddy .mavis .opencode .qwen .trae .index
```

---

## 4. P1 应修（按模块分组）

### 4.1 SDK 集成层（5 条）

| ID | 位置 | 描述 |
|---|---|---|
| P1-SDK-1 | `fsr3_sdk_impl.cpp:239` | `dispatchDesc.commandList = VK_NULL_HANDLE` 致 FFX 内部断言失败 |
| P1-SDK-2 | `fsr3_sdk_integration.cpp:207-212` | 默认 B8G8R8A8 颜色通道映射缺失，画面蓝色变橙 |
| P1-SDK-3 | `fsr4_context.cpp:153, 188` | jitter phase count 硬编码 16，应读 `m_jitterPhaseCount` |
| P1-SDK-4 | `fsr3_sdk_integration.cpp:162, 265, 349, 408` | 状态自检 `data[0] != 0` 脆弱 |
| P1-SDK-5 | `fsr3_core_functions.cpp:174` | 降级链分发逻辑缺失（已在 P0-SDK-4 详述） |

### 4.2 Java 渲染管线（4 条）

| ID | 位置 | 描述 |
|---|---|---|
| P1-JAVA-1 | `OptimizedGLVulkanFSR.java:2518` | 仍承担 5 职责，违反 SRP（虽已 -50%） |
| P1-JAVA-2 | `SelfContainedNativeLoader.java:142-158` 等 7 文件 | `System.loadLibrary` 路径不一致：`fsr_adapter`/`fsr_native`/`ffx_fsr3_api`/`fsr3`/`fsr3_native`/绝对路径 `System.load()` |
| P1-JAVA-3 | `com.framegeneration.utils/` vs `com.framegeneration/util/` | 两包并存；6 个文件仍写全限定名 `com.framegeneration.util.RenderTargetHelper` |
| P1-JAVA-4 | `GLStateSnapshot.java:337` | 6 个 public 方法 + 30+ 字段，公共 API 极薄 |

### 4.3 Vulkan 资源（4 条）

| ID | 位置 | 描述 |
|---|---|---|
| P1-VK-1 | `fsr3_state_manager.h` | 130 atomic / 82 mutex，锁粒度过细；建议合并为子系统粒度 |
| P1-VK-2 | `gl_hijack_layer.cpp` | 67 mutex，热点调用每帧加锁拖性能 |
| P1-VK-3 | `gl_vulkan_interop.cpp:496/1073` | `vkGetSemaphoreWin32HandleKHR` + `glImportSemaphoreWin32HandleEXT` 未在共享 mutex 包裹 |
| P1-VK-4 | 全局 | `VK_ERROR_OUT_OF_HOST_MEMORY` / `VK_ERROR_OUT_OF_DEVICE_MEMORY` 统一兜底缺失 |

### 4.4 构建 / CI（4 条）

| ID | 位置 | 描述 |
|---|---|---|
| P1-CI-1 | `CMakeLists.txt:266-269` | "Unit test infrastructure lives in src/main/cpp/CMakeLists.txt" 注释指向自身，误导 |
| P1-CI-2 | `CMakeLists.txt` 多处 | 4 处 "DISABLED" 注释残留（line 306/311/314/317 + 412 "RESTORED"） |
| P1-CI-3 | `CMakeLists.txt` | 模块计数 33 active 缺显式注释（缺 missing_impl 与 impl header-only 解释） |
| P1-CI-4 | `CMakeLists.txt` line 611 | "fsr_jni_impl.cpp (8788 lines)" 行数过期（实际 233 行） |

### 4.5 删除文件 / 备份（2 条）

| ID | 位置 | 描述 |
|---|---|---|
| P1-FILE-1 | `archived_cpp/native_src/fsr3_jni_bridge.cpp.backup` | 备份文件入库（违反 P0-08 规则） |
| P1-FILE-2 | `.pvsconfig` | PVS-Studio 配置，可能含许可证路径/账号 |

### 4.6 JNI 模块化残留（1 条）

| ID | 位置 | 描述 |
|---|---|---|
| P1-JNI-1 | `fsr_jni_impl.cpp:11, 161, 208, 212, 216, 230` | 6 处 "moved to..." breadcrumb 注释残留；虽然 AGENTS.md Round 8 移除了 235 条，coordination 文件仍遗留 |

---

## 5. P2 风格 / 微优化（14 条抽样）

| ID | 位置 | 描述 |
|---|---|---|
| P2-1 | `fsr3_sdk_integration.cpp:79` | `std::cout << "[FSR3] FSR3 SDK "` 后无内容，编辑残留 |
| P2-2 | `afmf_jni.cpp:256-268` | `new uint8_t[]` + `delete[]` 裸指针，无 RAII |
| P2-3 | `hybrid_fsr4_impl.cpp:54-67` | `LightweightNNPipeline` extern 弱链接风险 |
| P2-4 | `fsr3_sdk_integration.cpp:21-24` | `FsrResourceName` 在两个 namespace 各定义一次，ODR 风险 |
| P2-5 | `CMakeLists.txt:227` | `/FI"windows_lean.h"` 嵌套位置不当 |
| P2-6 | `fsr_jni_impl.cpp:92, 110` | `#include "fsr_jni_globals.h"` 重复 include |
| P2-7 | 282 处 `volatile` 字段 | 未带 `@GuardedBy` 注解 |
| P2-8 | `FSRInitializationManager.java:545` | 单方法 545 行，超 `.clang-tidy` 200 行限 |
| P2-9 | `OptimizedGLVulkanFSR.java:32` | `import com.framegeneration.util.ReflectionHelper` 反例（应为 utils） |
| P2-10 | `compute_hashes.ps1` 256 行 | 与 `build_full.ps1` step 11 哈希逻辑重叠 |
| P2-11 | `.clangd` 38 行 | 未确认是否覆盖 `src/main/cpp/fsr4/**` |
| P2-12 | `fsr_jni_impl.cpp` 行 17-72 | 35 个模块的"模块索引"长注释块（与"无多余注释"的项目规范冲突） |
| P2-13 | `archived_cpp/` 删除安全性 | 验证 OK：`async_frame_sync.cpp/h`（Round 8 死代码）、`code_completeness_verifier.cpp/h`（已不在 CMake） |
| P2-14 | `fidelityfx-official/` 整 SDK 删除 | 合理：与 amdsdk 重复 |

---

## 6. 正面发现（已确认做对的事）

| 类别 | 详情 |
|---|---|
| **模块化重构** | `fsr_jni_impl.cpp` 9495 → 233 行（-98%），35 个 JNI 模块，167 个 JNI 函数分离 |
| **警告清理** | Round 8+：134 → 83 warnings（-38%）；C4005/C4211/C4456/C4551 全部归零 |
| **资源管理改进** | `zero_frame_sync.cpp:1447` `PresentTimingHelper::adjustFrameQueueDepth()` 已从超长 → 11 行 |
| **常量名修复** | `VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT` 24+ 处使用正确（无 `_WIN32_BIT` 别名误用） |
| **全局状态 accessor 化** | CLAUDE.md 已知技术债 #5（`g_imageResources` 迭代器失效）已加锁修复 |
| **构建产物 .gitignore** | `build_verify/`、`*.obj`、`*.dll`、`*.pdb` 已正确配置（但个别被 force-add 绕过） |
| **单测基础设施** | 27/27 测试通过，`fsr3_globals_test` 覆盖全局状态 + 线程安全 |
| **SDK API 修复** | Round-5/6：fsr2_vulkan.cpp 14+ errors、fsr3_resource_manager.cpp、afmf_jni.cpp namespace 闭合等全部修复 |

---

## 7. 合并前必须执行的清单

### 必做（合并阻塞）

- [ ] **P0-CRITICAL-1**：`git checkout master -- archived_cpp/` 或 `git rm -r archived_cpp/`
- [ ] **P0-CRITICAL-2**：`git rm src/main/cpp/fsr_jni_missing_impl.cpp` + 加入 .gitignore
- [ ] **P0-CRITICAL-3**：补全 20+ Java native 方法的 C++ 实现
- [ ] **P0-CI-1**：删除 `checkstyleMain` 引用
- [ ] **P0-SDK-1**：修复 `fsr2_vulkan.cpp:2075-2095` 空 stub
- [ ] **P0-SDK-2**：修复 `fsr4_driver_interface.cpp:22, 33-37` 硬编码 + spdlog stub
- [ ] **P0-SDK-3**：修复 `fsr3_sdk_impl.cpp:107-130` scratch buffer 泄漏
- [ ] **P0-SDK-4**：补全 `fsr3_core_functions.cpp` 降级链分发
- [ ] **P0-VK-1**：修复 `zero_frame_sync.cpp:390` `UINT64_MAX` 阻塞
- [ ] **P0-FILE-1**：清理 Agent 配置污染（`.harness/`、`.arts/`、`.mavis/`、`.trae/quantum-skills/` 等）

### 建议（合并前）

- [ ] P0-JAVA-1, 2, 3 — Mixin 优先级、UnsatisfiedLinkError 静默、try-with-resources
- [ ] P0-VK-2, 3 — Vulkan 错误码检查、销毁顺序 RAII
- [ ] P0-CI-2 — ONNXRUNTIME 缺失的 message(WARNING)
- [ ] P1 全部 19 条

### 可延后

- [ ] P2 全部 14 条

---

## 8. 风险评估

| 维度 | 评级 | 说明 |
|---|---|---|
| **架构与模块化** | 🟡 中 | 主线正确（8 轮重构有详细 commit 记录），但 1782 行 missing_impl 与 4809 文件 archived_cpp 改动是反向操作 |
| **P0 规范合规性** | 🔴 差 | 3 处 P0-CRITICAL + 12 处 P0 违反 |
| **代码正确性 / 回归** | 🟡 中 | 正面：27/27 测试 + 0 错误 0 新警告；负面：空 stub、scratch 泄漏、降级链断、native 不匹配 20+ |
| **构建 / CI** | 🔴 差 | `checkstyleMain` 必失败 + ONNXRUNTIME 静默降级 + DISABLED 注释污染 |
| **仓库健康** | 🔴 差 | archived 改动 2.7M 行 + Agent 工具配置入库 + amdsdk 4 SDK 副本 |

**总评**：本分支在 JNI 模块化这一"主线任务"上达成目标，但在"清理"和"规范合规"上引入了新的违规，且遗留了 1782 行占位代码文件、违规修改 archived_cpp 等明显问题。**不建议直接合并到 master**，应先完成"合并前必须执行的清单"中的 10 项。

---

## 附录 A：审查方法

1. **基线建立**：读 `AGENTS.md`（305 行 8 轮重构笔记）+ `CLAUDE.md`（P0 规则 + 禁区 + 已知技术债）
2. **自动化扫描**（grep / 计数）：
   - P0 违规点：TODO/FIXME/XXX/HACK/unimplemented()/空函数/硬编码路径
   - 统计：JNIEXPORT / mutex / atomic / VK_CHECKRESULT 出现次数
   - 资源池、shared_globals.h 引用
3. **并行 subagent 抽样**（5 路，~13 分钟）：
   - SDK 集成（25 个文件）
   - Java 渲染管线（35+ 文件）
   - Vulkan 资源管理（30+ 文件）
   - 构建系统 + CI（10+ 文件）
   - 删除文件 + 备份残留
4. **关键证据人工复核**：fsr_jni_impl.cpp、fsr2_vulkan.cpp:2075-2095、fsr4_driver_interface.cpp:22-37
5. **不修改任何代码**（遵守 system reminder）

## 附录 B：数据基线

| 指标 | 数值 |
|---|---|
| Java 端 unique `native` 声明 | 256 (FSR3Native) + 9 (其他) = 265 |
| C++ 端 unique `Java_com_framegeneration_*` 符号 | 641（含 171 占位） |
| C++ 端 `JNIEXPORT` 总数 | 413（含 171 占位） |
| `fsr_jni_impl.cpp` 行数 | 233（master 9495 → -98%） |
| JNI 模块数 | 35（含 missing_impl 1 个） |
| `archived_cpp/` 改动 | 4809 文件 / 2,688,388 行 |
| std::mutex / std::atomic 出现 | 1672 / 174 文件 |
| VK_CHECKRESULT / VK_ERROR | 541 / 63 文件 |
| 单测 | 27/27 通过 |
| 编译警告 | 83（-38% from 134） |

---

*报告生成于 2026-06-02 | 审查工具：Claude Opus 4.7 + 5 subagent | 报告位置：`AUDIT_REPORT_cleanup-backup.md`*
