# docs/technical/ — 技术规格文档索引

**整理日期**: 2026-06-11

---

## 📁 文件清单 (3 份)

| 文件 | 来源 | 说明 |
|------|------|------|
| `zerocopy-sync-requirements.md` | 原根 `ZEROCOPY_SYNC_REQUIREMENTS.md` | 零拷贝帧同步需求 (GL/Vulkan 信号量) |
| `sdk-organization.md` | 原根 `SDK_ORGANIZATION.md` | FSR Mod SDK 整理 (2026-04-10) |
| `sdk22-migration-progress.md` | 原根 `SDK22_MIGRATION_PROGRESS.md` | SDK 2.2.0 迁移进度 (2026-06-05) |

---

## 📋 内容概览

### 零拷贝同步
- GL → Vulkan 信号量跨 API 同步机制
- `GL_semaphore.signal(value)` → `VK_semaphore.wait(value)`
- 零拷贝纹理共享需求

### SDK 组织
- SDK 存放位置 (4 份 FidelityFX SDK 副本)
- 整合与精简策略

### SDK 2.2.0 迁移
- 构建验证: `build_sdk22_test` — 0 errors, all targets link
- 目录结构变化
- 迁移日期: 2026-06-05

---

## 🔗 快速链接

- **上级**: [docs/INDEX.md](../INDEX.md)
- **相关集成指南**: [guides/integration/](../guides/INDEX.md)
- **构建指南**: [guides/build/](../guides/INDEX.md)
