# 命令系统

## FSR3Commands

提供 `/fsr3` 命令行界面。

### 命令列表

| 命令 | 描述 |
|------|------|
| `/fsr3 info` | 显示当前 FSR 状态 |
| `/fsr3 enable` | 启用 FSR |
| `/fsr3 disable` | 禁用 FSR |
| `/fsr3 set <key> <value>` | 设置配置项 |
| `/fsr3 version <version>` | 切换 FSR 版本 |
| `/fsr3 quality <quality>` | 设置质量档位 |
| `/fsr3 scale <scale>` | 设置渲染缩放 |
| `/fsr3 sharpness <sharpness>` | 设置锐度 |
| `/fsr3 stats` | 显示性能统计 |
| `/fsr3 reset` | 重置为默认配置 |
| `/fsr3 reload` | 重新加载配置 |

---

### 使用示例

```
/fsr3 info
/fsr3 set renderScale 0.6
/fsr3 version FSR3
/fsr3 quality QUALITY
/fsr3 stats
```
