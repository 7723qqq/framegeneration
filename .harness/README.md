# .harness - 项目 Agent 团队

本项目（Minecraft FSR3 帧生成 Mod）配置了 4 个专门的代码开发 agent。

## 团队成员

| Agent | 角色 | 负责领域 |
|---|---|---|
| **fsr3-developer** | C++/Vulkan 开发 | FSR3 核心、Vulkan 后端、GL-VK 互操作、JNI 桥接 |
| **java-minecraft-integration** | Java/Mixin 开发 | Mod 入口、配置、HUD、Mixin 注入、Minecraft 集成 |
| **build-test-engineer** | 构建与测试 | CMake/Gradle 构建、自动化测试、性能验证、CI/CD |
| **architecture-reviewer** | 架构审查 | 设计评审、代码审查、技术债务、P1 milestone 验收 |

## 工作流程

### 开发流程

```
需求 → fsr3-developer/java-minecraft-integration 实现
  ↓
build-test-engineer 构建 + 测试
  ↓
architecture-reviewer 审查
  ↓
合并 → CI 验证
```

### 团队协作

1. **简单任务**：单个 agent 直接处理
2. **复杂任务**：`mavis team plan` 多 agent 并行
3. **审查任务**：`architecture-reviewer` 验证

## 规范参考

- `PROJECT_SPEC.md` - 完整项目规范（1171行）
- `P1-*.md` - 已完成的 milestone 追踪
- `AGENTS.md` - Mavis workspace 配置

## 启动会话

```bash
# 直接与特定 agent 交流
mavis session new general --from <session-id> --prompt "找 fsr3-developer 帮忙..."

# 使用 team plan 处理复杂任务
mavis team plan run <plan.yaml>
```