# Technical Debt Status — Live Tracker

**Last Updated**: 2026-06-02 (Round 10)
**Sister Doc**: `TECHNICAL_DEBT_PLAN.md`

---

## 优先级矩阵（当前 Round）

| P0 (本周必做) | P1 (下周必做) | P2 (本月) | P3 (长期) |
|---|---|---|---|
| A1-12: FSR4 ML 9 处替换 | P1-2: FencePool hot path | D-1: ReflectionHelper 缓存 | P3-1: Linux/macOS |
| A1-13: 辅助模块 11 处 | P1-6: RAII 包装 fsr_jni_impl | D-2: safeInvokeMethod | P3-2: 删除 archived_dlss |
| A1-14: JNI 桥接 12 处 | P1-7: g_vkDevice 迁移 | P2-1: g_imageResources 加锁 | |
| A2-11: 3 处 glFinish 门控 | | P2-3: 反射脆弱性评估 | |
| | | P2-4: CommandBufferPool 测试 | |

---

## 本周进行中 (Active This Week)

- **2026-06-02**: Round 10 启动
  - ✅ A1-10: fsr3_zerocopy_impl 6 处替换
  - ✅ A1-11: 核心调度 3 处替换
  - ✅ A2-10: glFinish 门控 6 处
  - ✅ B1-10: Java 单元测试 (ReflectionHelperTest + FSR3ManagerTest)
  - ✅ B2-10: C++ 4 个新 header 测试 + CMakeLists.txt
  - ✅ C: TECHNICAL_DEBT_PLAN.md + STATUS.md 创建
  - 🔄 A1-12/13/14: A2-11: 待开始

## 阻塞项 (Blocked)

- 无

## 关闭项 (Closed — 最近 30 天)

### 2026-06-02: Round 9 修复关闭
- ✅ P0-1 DLSS 伪装残留
- ✅ P0-2 Vulkan 全局句柄加锁
- ✅ P0-3 (5/56) vkQueueWaitIdle 替换
- ✅ P0-4 (2/11) glFinish() 门控
- ✅ P1-1 Vulkan RAII 包装器
- ✅ P1-3 JNI 数组长度校验
- ✅ P1-4 double-check locking
- ✅ P1-5 硬编码路径清理

### 2026-06-02: Round 10 修复关闭
- ✅ A1-10 fsr3_zerocopy_impl 6 处 (90 min)
- ✅ A1-11 fsr3_core_manager + fsr3_command_buffer 3 处 (45 min)
- ✅ A2-10 gl_vulkan_interop.cpp 6 处门控 (30 min)
- ✅ B1-10 ReflectionHelperTest (4 case) + FSR3ManagerTest (5 case) (60 min)
- ✅ B2-10 vulkan_handle_guard_test (5 case) + gpu_sync_helpers_test (5 case) + gl_sync_gate_test (8 case) + vulkan_raii_wrappers_test (6 case) (90 min)
- ✅ C TECHNICAL_DEBT_PLAN + STATUS (20 min)

---

## 关键指标 (KPIs)

| 指标 | Round 9 基线 | Round 10 当前 | Round 10 目标 | Round 11 目标 |
|------|-------------|-------------|-------------|-------------|
| 编译错误 | 0 | 0 | 0 | 0 |
| 编译警告 | 83 | 待验证 | ≤90 | ≤85 |
| `vkQueueWaitIdle` 残留 | 51 | 42 | 0 | 0 |
| `glFinish()` 残留 | 9 | 3 | 0 | 0 |
| Java 单元测试 | 0 | 9 | ≥9 | ≥20 |
| C++ 单元测试 | 27 | 51 | ≥42 | ≥60 |
| TECHNICAL_DEBT 文档 | 缺失 | 已创建 | 创建 | 维护 |
| `dlss` DLL 残留 | 0 | 0 | 0 | 0 |
| `g_vkDevice` 无锁访问 | 6 文件 | 6 文件 | 全部迁移 | - |

---

## 风险监控

| 风险 | 当前状态 | 缓解 |
|------|----------|------|
| Round 10 A1-12/13/14 替换 hot path 引入新 bug | ⏸️ 未开始 | 保留旧代码注释 (注释 out 而非删除), CI 全过才删除 |
| 反射缓存引入 stale field bug | ⏸️ 未开始 | 缓存 key = Class+name, 提供 invalidateCache() |
| checkstyleMain 在 CI 失败 (已知) | ⚠️ 持续 | 不在 Round 10 范围; 在 build.yml 已跳过 |
| 51 处替换漏掉新提交 | ⏸️ 待实施 | Round 11+ 加 .clang-tidy 检查或 pre-commit grep 钩子 |

---

## 下次更新 (Next Update)

预计 2026-06-09 (Round 10 收尾)
- A1-12/13/14 状态
- A2-11 完成
- 编译警告验证
- 新测试运行结果
