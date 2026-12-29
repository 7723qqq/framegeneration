# Memory Index

**项目**: FrameGeneration — Windows-only Minecraft 1.20.1 Forge 客户端模组，接入 AMD FidelityFX Super Resolution（FSR 1/2/3/4）上采样与帧生成（v1.2.1，MIT）。
**当前状态**: 项目总览 [../docs/overview/project-overview.md](../docs/overview/project-overview.md)；开发历史 [../docs/overview/development-history.md](../docs/overview/development-history.md)。
本目录日志记录的是 2026-04 ~ 05 的开发过程，部分类名/文件名（如 `ZeroCopyFSRRenderer`、`fsr3_jni_bridge.cpp`）已随后续重构删除或改名，引用前请对照当前代码。

## 开发日志

- [2026-04-16](2026-04-16.md) — 冗余注释清理、Java 编译修复、C++ 魔法数字消除、FSR3GLVulkanInterop/FSR3Manager 审查修复
- [2026-04-19](2026-04-19.md) — CMake 缓存清理、Java 编译修复、重构组件确认、审计报告 P0/P1 待办
- [2026-04-20](2026-04-20.md) — 启用 3 个被排除的 C++ 文件、修复 Java 编译错误、构建验证
- [2026-05-02](2026-05-02.md) — FSR3Manager 线程安全修复、构建验证
- [2026-05-19](2026-05-19.md) — 审计剩余问题 W1–W6（250+ 条截断日志修复）、framegen_interceptor DllMain

## 审查

- [fsr-review-summary-2026-05-21.md](fsr-review-summary-2026-05-21.md) — FSR1–4 全版本实现完整性审查汇总（6 个并行 Agent，含评分与关键问题）
- [fsr-review-2026-05-21.md](fsr-review-2026-05-21.md) — FSR 全版本审查结果明细
