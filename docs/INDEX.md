# FrameGeneration Mod — 文档总索引

**整理日期**: 2026-06-11
**最后更新**: 2026-12-29（新增 overview/ 项目总览与开发历史；刷新各目录文件数与过期状态）
**项目**: Minecraft 1.20.1 Forge Mod (FSR3 帧生成/上采样/DLSS 拦截)

---

## 📂 目录结构

| 目录 | 用途 | 文件数 | INDEX |
|------|------|:---:|------|
| `overview/` | 项目总览、架构、零拷贝与开发历史 | 2+1 | [INDEX](overview/INDEX.md) |
| `audits/` | 审计与代码审查报告 | 15+1 | [INDEX](audits/INDEX.md) |
| `guides/` | 使用/集成/架构/构建指南 | 13+1 | [INDEX](guides/INDEX.md) |
| `plans/` | 规划与重构方案 | 3+1 | [INDEX](plans/INDEX.md) |
| `reports/` | 完成报告与工作总结 | 11+1 | [INDEX](reports/INDEX.md) |
| `technical/` | 技术规格与 SDK 文档 | 3+1 | [INDEX](technical/INDEX.md) |
| `archive/` | 归档脚本与历史材料 | 48+1 | [INDEX](archive/INDEX.md) |

---

## 📄 项目根目录文档 (10 份, 不移动)

| 文件 | 用途 |
|------|------|
| `AGENTS.md` | Agent 协作入口 (36 KB) |
| `CLAUDE.md` | Claude 风格规范 |
| `CODE_WIKI.md` | 代码 Wiki (50 KB) |
| `MEMORY.md` | 项目记忆 |
| `PROJECT_SPEC.md` | 项目规格 |
| `README.md` | 项目说明 |
| `RULES_AND_SKILLS.md` | 规则与技能 |
| `SOUL.md` | 项目灵魂 |
| `TOOLS.md` | 工具定义 |
| `USER.md` | 用户定义 |

---

## 🔗 快速链接

- **想了解项目**: [overview/project-overview.md](overview/project-overview.md)（最新）；[README.md](../README.md) + [PROJECT_SPEC.md](../PROJECT_SPEC.md)（注意 README 部分数字已过期）
- **想了解开发历史**: [overview/development-history.md](overview/development-history.md)
- **想了解代码**: [CODE_WIKI.md](../CODE_WIKI.md)
- **想了解 Agent 工作流**: [AGENTS.md](../AGENTS.md)
- **原生层真实状态**: [src/main/cpp/NATIVE_STATUS.md](../src/main/cpp/NATIVE_STATUS.md)
- **重构记录**: [plans/refactoring/refactoring-plan-20260604.md](plans/refactoring/refactoring-plan-20260604.md) + [reports/completion-reports/20260604-refactoring-complete.md](reports/completion-reports/20260604-refactoring-complete.md)
- **技术债务**: [plans/technical-debt/technical-debt-plan.md](plans/technical-debt/technical-debt-plan.md)
- **最近完成报告**: [reports/completion-reports/](reports/completion-reports/)
- **构建指南**: [guides/build/build-mod-guide.md](guides/build/build-mod-guide.md)

---

## 📋 整理记录

- **2026-12-29**: 新增 `overview/`（`project-overview.md`、`development-history.md`、`INDEX.md`）；刷新 `docs/INDEX.md`、`plans/INDEX.md`、`archive/INDEX.md` 的过期状态与计数；修正 `audits/INDEX.md` 文件名笔误
- **2026-06-11**: 全量文档整理, 22 个文件归位, 删除 1 个重复, 6 个 INDEX 新建
- **2026-06-11 (前)**: 15 份审计 MD 从根目录归位到 `docs/audits/`
- **命名规范**: lowercase + kebab-case + 时间戳前缀 (YYYYMMDD-)
