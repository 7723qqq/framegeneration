# ZeroCopyFSRRenderer 重构规格说明书

## 1. 概述

### 1.1 背景
ZeroCopyFSRRenderer 类当前承担了过多职责，包含 50+ 个私有字段和约 200 行的内部类，违反了单一职责原则。这导致代码复杂度高、可维护性差、可测试性低。

### 1.2 目标
通过职责分离和提取类的重构策略，将 ZeroCopyFSRRenderer 拆分为多个职责单一的类，显著提升代码质量和可维护性。

### 1.3 范围
- 文件：`src/main/java/com/framegeneration/fsr3/ZeroCopyFSRRenderer.java`
- 新增文件：
  - `src/main/java/com/framegeneration/fsr3/performance/PerformanceMonitor.java`
  - `src/main/java/com/framegeneration/fsr3/glstate/GLStateManager.java`
  - `src/main/java/com/framegeneration/fsr3/glstate/GLStateSnapshot.java`
  - `src/main/java/com/framegeneration/fsr3/fallback/SmartFallbackManager.java`
  - `src/main/java/com/framegeneration/fsr3/resource/ResourceManager.java`

## 2. 架构设计

### 2.1 组件结构

```
ZeroCopyFSRRenderer (协调层)
├── ResourceManager (资源管理)
├── PerformanceMonitor (性能监控)
├── GLStateManager (GL 状态管理)
│   └── GLStateSnapshot (GL 状态快照)
├── SmartFallbackManager (智能降级)
└── FSR3OfficialBackend (官方 SDK 集成)
```

### 2.2 职责划分

#### ZeroCopyFSRRenderer
- 作为协调层，整合各组件
- 提供统一的初始化、渲染、关闭接口
- 维护核心配置参数（sharpness, deltaTime 等）
- 不包含具体实现逻辑

#### ResourceManager
- 管理 OpenGL 纹理和帧缓冲
- 管理 Vulkan 资源导入
- 负责资源的创建和销毁
- 提供资源访问接口

#### PerformanceMonitor
- 收集帧时间、FPS 等性能指标
- 支持 GPU 和 CPU 计时
- 提供性能数据查询接口

#### GLStateManager
- 保存和恢复 OpenGL 状态
- 支持状态验证
- 提供状态快照管理

#### GLStateSnapshot
- 保存单个 OpenGL 状态快照
- 实现状态的保存、恢复、验证逻辑

#### SmartFallbackManager
- 监控性能并自动调整质量级别
- 实现智能降级和升级逻辑
- 提供性能级别查询接口

## 3. 接口设计

### 3.1 ZeroCopyFSRRenderer 公共接口

```java
public class ZeroCopyFSRRenderer {
    // 单例获取
    public static ZeroCopyFSRRenderer getInstance();
    
    // 生命周期管理
    public boolean initialize(int renderWidth, int renderHeight, 
                             int screenWidth, int screenHeight);
    public void shutdown();
    
    // 渲染接口
    public void renderFrame(long colorTexture, long depthTexture, 
                           long motionVectorTexture, long outputTexture);
    
    // 配置接口
    public void setSharpness(float sharpness);
    public void setDeltaTime(float deltaTime);
    public void setValidationEnabled(boolean enabled);
    
    // 状态查询
    public boolean isInitialized();
    public float getCurrentFPS();
    public double getAverageFrameTime();
    public int getPerformanceLevel();
}
```

### 3.2 ResourceManager 接口

```java
public class ResourceManager {
    public ResourceManager(FSR3GLVulkanInterop interop);
    
    public boolean createResources(int renderWidth, int renderHeight);
    public void cleanup();
    
    public int getInputTextureId();
    public int getOutputTextureId();
    public int getDepthTextureId();
    public int getMotionVectorTextureId();
    
    public long getVkInputImage();
    public long getVkOutputImage();
}
```

### 3.3 PerformanceMonitor 接口

```java
public class PerformanceMonitor {
    public PerformanceMonitor(boolean enabled);
    
    public void beginFrame();
    public void endFrame();
    
    public void beginFSRTiming();
    public void endFSRTiming();
    
    public float getCurrentFPS();
    public double getAverageFrameTime();
    public double getLastFSRTime();
}
```

### 3.4 GLStateManager 接口

```java
public class GLStateManager {
    public GLStateManager(boolean validationEnabled, int validationInterval);
    
    public void saveState();
    public void restoreState();
    public void validateState();
}
```

### 3.5 SmartFallbackManager 接口

```java
public class SmartFallbackManager {
    public SmartFallbackManager(boolean enabled);
    
    public void updatePerformance(double frameTimeMs);
    public int getPerformanceLevel();
    public String getDowngradeReason();
}
```

## 4. 实现细节

### 4.1 性能监控实现

PerformanceMonitor 需要支持：
- GPU 计时（通过 GL_ARB_timer_query）
- CPU 计时（通过 System.nanoTime()）
- 自动回退机制（GPU 不可用时使用 CPU）

### 4.2 GL 状态管理实现

GLStateSnapshot 需要保存：
- Framebuffer 绑定
- Viewport 设置
- 当前 Program
- 深度测试状态
- 混合状态
- 裁剪面状态
- 纹理绑定
- 缓冲区绑定
- Scissor 测试状态
- 清除颜色/深度/模板值

### 4.3 智能降级实现

SmartFallbackManager 需要实现：
- 连续慢帧检测（阈值 20ms，连续 5 帧）
- 连续快帧检测（连续 10 帧）
- 降级冷却时间（5 秒）
- 性能级别管理（0-3 级）

### 4.4 资源管理实现

ResourceManager 需要管理：
- OpenGL 纹理（输入、输出、深度、运动向量、反应性）
- OpenGL 帧缓冲（输入、输出）
- Vulkan 资源导入
- GL-Vulkan 信号量同步

## 5. 测试策略

### 5.1 单元测试
- 为每个组件编写独立的单元测试
- 使用 Mock 对象隔离依赖
- 覆盖正常流程和边界情况

### 5.2 集成测试
- 测试组件间的协作
- 测试完整的渲染流程
- 测试资源初始化和清理

### 5.3 性能测试
- 测量重构前后的性能差异
- 确保状态保存/恢复的性能开销 < 1ms
- 确保性能监控的开销可接受

### 5.4 回归测试
- 验证所有现有功能正常工作
- 验证不同分辨率下的渲染效果
- 验证不同 GPU 上的兼容性

## 6. 迁移计划

### 6.1 第一阶段：创建新组件
1. 创建 PerformanceMonitor 类
2. 创建 GLStateManager 和 GLStateSnapshot 类
3. 创建 SmartFallbackManager 类
4. 创建 ResourceManager 类

### 6.2 第二阶段：重构主类
1. 修改 ZeroCopyFSRRenderer 使用新组件
2. 移除旧的内联代码
3. 简化主类逻辑

### 6.3 第三阶段：验证和优化
1. 运行所有测试
2. 修复发现的问题
3. 性能分析和优化

## 7. 验收标准

### 7.1 功能完整性
- [ ] 所有现有功能正常工作
- [ ] 渲染效果与重构前一致
- [ ] 性能指标准确

### 7.2 代码质量
- [ ] 每个类的职责单一
- [ ] 代码行数控制在合理范围（< 300 行）
- [ ] 圈复杂度降低

### 7.3 可测试性
- [ ] 单元测试覆盖率 > 70%
- [ ] 各组件可独立测试
- [ ] 没有硬编码依赖

### 7.4 性能指标
- [ ] 重构后性能不下降
- [ ] 状态管理开销 < 1ms
- [ ] 内存使用合理

## 8. 风险缓解

### 8.1 技术风险
- **风险**：重构引入性能回归
- **缓解**：详细的性能测试和对比

### 8.2 功能风险
- **风险**：重构破坏现有功能
- **缓解**：全面的回归测试

### 8.3 进度风险
- **风险**：重构时间超出预期
- **缓解**：分阶段实施，优先核心功能

## 9. 文档更新

### 9.1 代码文档
- 为所有公共方法添加 JavaDoc
- 为复杂逻辑添加注释
- 更新类关系图

### 9.2 用户文档
- 更新 API 使用示例
- 更新配置说明
- 更新故障排查指南
