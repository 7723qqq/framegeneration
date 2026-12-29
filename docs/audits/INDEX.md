# FrameGeneration Mod — 审计与代码审查文档索引

**整理日期**: 2026-06-11
**目的**: 将原根目录散落的审计/审查/修复报告归位
**来源**: 项目根目录 `*.md` 中的 `audit_*.md`、`CODE_REVIEW_*.md`、`AUDIT_*.md`、`AUDIT_FIX_*.md`、`FIX_REPORT_*.md`、`full_audit_report_*.md`、`PROJECT_AUDIT_REPORT.md` (共 15 份)

---

## 目录结构与文件清单

### 📂 `code-audit/` (4 份) — 专项代码审计

| 文件 | 范围 | 日期 |
|------|------|------|
| `audit_cpp_report.md` | C++ 原生层代码审计 | 2026-05 |
| `audit_java_report.md` | Java 业务层代码审计 | 2026-05 |
| `audit_build_report.md` | 构建系统 (Gradle/CMake) 审计 | 2026-05 |
| `FIX_REPORT_20260602.md` | 2026-06-02 P0/P1 缺陷修复报告 | 2026-06-02 |

### 📂 `code-review/` (4 份) — 完整代码审查

| 文件 | 范围 | 日期 |
|------|------|------|
| `CODE_REVIEW_REPORT_20260530.md` | 首次全量代码审查 | 2026-05-30 |
| `CODE_REVIEW_REPORT_20260530_DEEP.md` | 深度代码审查 (LLM-augmented) | 2026-05-30 |
| `CODE_REVIEW_REPORT_20260604.md` | 重构后代码审查 | 2026-06-04 |
| `CODE_REVIEW_FULL_20260604.md` | 全量 + 多维 (质量/性能/安全/可维护性) | 2026-06-04 |

### 📂 `comprehensive/` (5 份) — 综合审计报告

| 文件 | 范围 | 日期 |
|------|------|------|
| `audit_architecture_report.md` | 整体架构审计 | 2026-05 |
| `audit_report.md` | 综合审计 | 2026-05 |
| `full_audit_report_20260521.md` | 首次完整审计 | 2026-05-21 |
| `PROJECT_AUDIT_REPORT.md` | 项目级审计 | 2026-05 |
| `AUDIT_REPORT_cleanup-backup.md` | 备份与清理审计 | 2026-05 |

### 📂 `completeness/` (2 份) — 修复完成度报告

| 文件 | 范围 | 日期 |
|------|------|------|
| `AUDIT_FIX_REPORT_20260603.md` | 2026-06-03 审计修复执行报告 | 2026-06-03 |
| `AUDIT_FIX_COMPLETION_20260603.md` | 2026-06-03 审计修复完成报告 | 2026-06-03 |

### 📂 `duplicate-code/` (0 份) — 重复代码审计 (空)

预留给未来的重复代码审计报告。

---

## 整理摘要

- **移动文件总数**: 15 份
- **覆盖范围**: Java + C++ + 构建系统 + 架构 + 修复报告
- **时间跨度**: 2026-05-21 至 2026-06-04
- **Git 状态**:
  - 已 git mv (10 份): 保留完整文件历史
  - 重新 mv (5 份): 原文件未纳入 git，新位置将随下次 commit 一起加入跟踪
- **未移动的相关文件** (保留在根目录):
  - `TECHNICAL_DEBT_PLAN.md` (仍属规划类)
  - `TECHNICAL_DEBT_STATUS.md` (仍属规划类)
  - `REFACTORING_PLAN_20260604.md` (仍属规划类)
  - `P1-*_COMPLETE.md` (P1 任务完成报告, 待归位至 `docs/reports/completion-reports/`)
  - `REFACTORING_COMPLETE_20260604.md` (待归位至 `docs/reports/completion-reports/`)
  - `MEMORY.md`, `AGENTS.md`, `CLAUDE.md`, `CODE_WIKI.md` (项目元文档)
  - `PROJECT_SPEC.md`, `USER.md`, `TOOLS.md` (规格/工具)
  - `BUILD_LEVELS.md`, `ZEROCOPY_SYNC_REQUIREMENTS.md` (技术规格)
  - `DEPLOY_TO_MINECRAFT.ps1`, `INSTALL_CMAKE.md` (运维文档)
  - `THIRD_PARTY_LICENSES.txt`, `LICENSE` (法务)

---

## 命名规范

- `audit_*.md`: 专项审计 (小写 + 下划线)
- `AUDIT_*.md`: 综合/官方审计 (大写)
- `CODE_REVIEW_*.md`: 代码审查 (大写)
- `FIX_REPORT_*.md`, `AUDIT_FIX_*.md`: 修复报告 (大写)
- 文件名中的日期采用 `YYYYMMDD` 格式

---

**维护者**: FrameGeneration Team
**下次审查**: 随项目演进更新
