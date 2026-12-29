# FrameGeneration 开发历史

**最后更新**: 2026-12-29
**仓库**: <https://github.com/7723qqq/framegeneration>（`master` @ `abb291e`）

---

## 数据来源与方法

现有 `.git` 只有 2026-11-04 重建后的提交。丢失前的 **507 条历史提交**（2026-03-11 ~ 2026-09-16）来自重建时保留的
`.git.broken-orig/filter-repo/fast-export.original`（56 MB，filter-repo 导出的提交元数据 + 文件清单，blob 数据已剥离，无法回放代码）。
本页从该文件提取提交时间、作者、分支与消息，再与 `docs/` 下的审计/报告、项目根 `memory/*.md` 开发日志、`src/main/cpp/NATIVE_STATUS.md` 交叉印证。

## 总览

- 时间跨度: **2026-03-11 17:12 → 2026-12-29**（历史提交截止 2026-09-16，11-04 重建，12-29 推送 B 系列批次）
- 历史提交: 507 条（486 条非检查点 + 21 条 ZCode 检查点），活跃天数 37 天
- 历史作者名: OpenCode 400、FSR3Mod Developer 83、You 3（多为同一用户在不同工具/环境下的提交身份，非多人协作）
- 主要分支标签: `qoder/quest/asNpLi` 176、`opencode/witty-otter` 87、`master` 49、`qoder/quest/rUomDS` 44、`97d8666` 34、`fix/audit-p0` 29、`opencode/quick-lagoon` 14 等
- 月度分布: 2026-03 **325**、2026-04 **83**、2026-05 **25**、2026-06 **9**、2026-07 **38**、2026-09 **6**
- 单日高峰: 03-24（102）、03-30（60）、03-11（47）、03-23（39）、07-13（38）、04-03（33）、03-25（24）、04-02（14）、03-15（12）、03-12（11）、03-19（10）、04-16（10）

## 阶段时间线

| 阶段 | 时间 | 主题 | 关键节点 |
|---|---|---|---|
| 1. 奠基 | 2026-03-11 ~ 03-15 | 初始化与"真实现"攻坚 | 统一全局互斥锁 `g_fsr3GlobalMutex`；替换简易 SPIR-V 占位符；首次零拷贝内存导入（`zero_copy_import.cpp`）；UI 独立渲染通道；统一降级管理器；FSR4 模型加载器；JNI 参数校验；规则文件体系 0–18 |
| 2. 集中冲刺 | 2026-03-19 ~ 03-25 | 渲染链路打通 | 03-24 单日 102 次提交：FSR4 CPU 回退路径、Vulkan 后端/交换链、帧生成上下文、GL 纹理导入、`JNI_OnLoad/Unload`、PUA 审查修复 135 问题（15 个 P0）、日志迁移 SLF4J、硬件检测常量、版本 1.1.2 产物 |
| 3. SDK 集成 | 2026-03-30 ~ 04-10 | FidelityFX SDK 2.2.0 | 03-30 单日 60 次提交：引入 SDK 2.2.0 核心文件、命令缓冲池/描述符池动态管理、P1-01~12 任务（自动降级、管线缓存、渲染目标、矩阵捕获、帧预测）；04-03 统一日志到 `fsr_log.h`、FSR4 算法文件；04-07 分三批把 C++ 编译错误 2228 → ~2000 → 724 |
| 4. 审计清理 | 2026-04-16 ~ 05-24 | 删死代码、补空壳、模块化 | `audit-p0` 分支归档/删除未引用 C++ 文件与 `backup_*` 目录；补完 VSync/窗口句柄/AFMF GPU 插帧等空壳；启用 3 个被排除源文件；修复 250+ 截断日志；`fsr_jni_impl.cpp` 拆为 11 个模块（另 06-01 在 `cleanup-backup-*` 分支做 fsr_jni 二次拆分：`fsr_jni_fsr4/blend/motion` 等）；05-19 27 个核心文件 Linux 编译 0 错误；05-21 项目审计报告（8 P0 / 12 P1）+ 初始化 `.harness` Agent 团队；05-22~24 `fsr_jni_split` 分支安全/线程/资源修复 |
| 5. 重构 | 2026-06-01 ~ 06-04 | 全量重构 P0–P11 | `docs/reports/completion-reports/20260604-refactoring-complete.md`：P0 性能修复（去 500ms 锁、预分配矩阵）、P1 SLF4J 统一日志（70+ 文件）、P2 异常细化（41 处 catch Throwable）、P3 安全加固（安全 DLL 加载、JNI 句柄注册表）、P7 `FSR3State`、P8 12 个 Facade、P9 子包重组、P10 C++ 全局原子化；06-02 Round 10–13（技术债 P0/P1）；06-04 重构闭环 |
| 6. 大扫除 | 2026-07-13（+ 06-11 文档整理） | 减重、拆类、补测试 | 28 步审计修复，删约 703 MB 重复 SDK/根包 Java 重复类；`FSR3Native` 内部类拆分（三次提取→回退→重做，最终抽出 `SafeNative`、`FSR3NativeCompat` 等）；`OptimizedGLVulkanFSR` 抽 `DegradationManager`/`RenderTargetReflectionHelper`；补 Java/C++ 单测（`FSR3NativeFacadeTest`、`fsr_jni_utils_test` 等）；06-11 全量文档归位并建各目录 INDEX |
| 7. 收尾 | 2026-09-03 ~ 09-16 | 版本统一与仓库卫生 | 统一版本 1.2.0、行尾 LF 归一（1462 个跟踪文件）、修复 29 个失败 Java 测试（735 pass / 9 env-skip）、集成 FidelityFX SDK v1.1.4 classic 组件并对齐 JNI 绑定；把曾误跟踪的约 2.8 GB 第三方/构建产物移出索引（HEAD 曾携带约 3.1 GB，`.git` 达 2.6 GB） |
| 8. 重建与收束 | 2026-11-04 | git 灾难恢复 + 新一轮结构重构 | 对象库破坏（0 pack、30 loose objects、`fatal: bad object HEAD`）→ 原 `.git` 备份到 `.git.broken-orig`，重建基线 `52431f1`（6148 文件）；随后 7 个提交：镜像源（`2d476ef`）、删除死 FSR 运行时并合并 `LevelRenderer` 钩子（`c65e4f3`）、修正 UI 合成目标（`c3374af`）、折叠 Safe Facade 并删 8 个无引用类（`4a3e1a8`）、合并重复 GL/Vulkan Interop 并删 `FSR3Renderer`（`799ca54`）、CMake 排除两个未引用管理器并显式告警缺失依赖（`769d6ab`）、重写完整性报告并同步 AGENTS.md（`0677998`）、untrack `.git.broken-*`（`e132247`） |
| 9. B 系列批次 | 2026-11-04 06:04 ~ 19:35（工作区）→ 2026-12-29 提交 | Native/Java 加固与拆分 | 见下节 |

### B 系列批次（B1–B8b-2）

未提交地留在工作区近两个月，2026-12-29 作为提交 `abb291e` 推送到 GitHub（211 文件：148 修改、46 新增、16 删除、1 重命名，+6362 / −13221，并加入 10 个预编译 x64 DLL 约 83 MB）。内容见 `src/main/cpp/NATIVE_STATUS.md`:

- **B1** native 打包与完整性：唯一运行时暂存 `build/native-runtime/`、`FSR3NativeBuildInfo` / `sdk_manifest.txt` 生成、shader 清单校验
- **B2/B3** zero-copy 同步与生命周期：显式 timeline semaphore、每次提交独占 `FencePool` fence、有界等待清理、初始化 RAII 回滚、GL/Vulkan mask 同信号
- **B4–B6** dispatch/shader 资源校验、官方 OF/FI 单 command buffer 链路、FSR4 接入共享 zero-copy command buffer，不再逐帧 `vkQueueWaitIdle`
- **B7** legacy/JNI 闭合：FSR1 OpenGL cleanup/copy/upscale 真实现、legacy Vulkan 句柄与所有权登记、GL 纹理导入回滚、删除无语义的 `nativeExportGLSemaphore`/`nativeShutdown`
- **B8a** 死代码清理、编译警告 198 → 0、测试加固（`interop_lifecycle_test.cpp`、`FrameAbortTest`、`ShaderResourceExtractorTest`）
- **B8b-1** `fsr3_zerocopy_impl.cpp`（4244 行）拆为 7 个 TU + 热路径分配修复
- **B8b-2** `FSR3Native`（1641→1115）、`FSR3GLVulkanInterop`（1153→493）、`FSRRenderer`（1072→475）按职责拆分到包内辅助类，公开入口不变

## 当前仓库状态

- 分支/提交: `master` @ `abb291e`（`refactor: complete B1-B8b-2 native and Java hardening series`），已推送 `origin/master`（<https://github.com/7723qqq/framegeneration>，公开仓库）
- 远端: `origin` = GitHub；仓库由 `gh repo create` 于 2026-12-29 创建
- 历史提交链（当前 git 可见）:

```
abb291e refactor: complete B1-B8b-2 native and Java hardening series   (2026-12-29)
e132247 chore: untrack the broken git database backups                  (2026-11-04)
0677998 docs: replace the inaccurate completeness report and sync AGENTS.md
769d6ab build(native): exclude two unreferenced managers and surface missing deps
799ca54 refactor(interop): merge duplicate GL/Vulkan interop classes, drop FPS alias
4a3e1a8 refactor(jni): collapse the Safe facade chain and drop unreferenced classes
c3374af fix(ui): composite the separated UI layer onto the presented target
c65e4f3 refactor(mixin): remove dead official-FSR runtime and merge LevelRenderer hooks
2d476ef build: add mirror-backed plugin repositories to settings.gradle
52431f1 chore: rebuild repository baseline after git object database loss
```

- 工作区: 干净；本地临时产物（`.probe/`、`build_verify_*/`、`.native_build.ps1`、`src/test/java/NativeVulkanProbe.java`）已写入 `.gitignore`
- 大文件提示: 历史提交（`52431f1` 等）仍包含 `.git.broken-backup/filter-repo/fast-export.original`（53.4 MB，超过 GitHub 50 MB 建议值但低于 100 MB 硬限制），不在 HEAD；如需彻底减小仓库体积只能改写历史

## 开发模式观察

- **AI-Agent 驱动的爆发式开发**: 提交集中在 37 个活跃日，单日可达 102 次；提交消息常见"继续"、"6"等低信息量短消息，大量真实意图记录在 `docs/` 报告与 `memory/*.md` 日志中
- **两段式质量演进**: 2026-03 ~ 04 偏"能跑、补全真实实现、清占位符"；2026-05-21 首次项目审计后转向系统性审计、模块化拆分、警告门禁与测试套件
- **分支策略松散**: 多为 quest/opencode 临时分支 + master，存在 revert 后重做（如 `FSR3Native` 拆分）与分支间重复劳动
- **文档漂移**: 代码演进快于索引/说明；`docs/overview/`、`NATIVE_STATUS.md`、`AGENTS.md` 反映最新状态，`README.md`、`docs/plans/INDEX.md`（旧）等曾有滞后（本次已刷新部分索引）

## 相关文档

- 项目总览: [`project-overview.md`](project-overview.md)
- 原生层实际状态: [`../../src/main/cpp/NATIVE_STATUS.md`](../../src/main/cpp/NATIVE_STATUS.md)
- 重构完成报告: [`../reports/completion-reports/20260604-refactoring-complete.md`](../reports/completion-reports/20260604-refactoring-complete.md)
- 技术债: [`../plans/technical-debt/technical-debt-plan.md`](../plans/technical-debt/technical-debt-plan.md)
- 审计报告: [`../audits/INDEX.md`](../audits/INDEX.md)
- 开发日志: `memory/2026-04-16.md`、`memory/2026-04-19.md`、`memory/2026-04-20.md`、`memory/2026-05-02.md`、`memory/2026-05-19.md`、`memory/fsr-review-summary-2026-05-21.md`
