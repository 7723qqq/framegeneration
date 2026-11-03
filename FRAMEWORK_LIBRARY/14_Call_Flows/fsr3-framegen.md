# FSR3 帧生成流程

## 完整时序

```
┌─────────────────────────────────────────────────────────────────────────┐
│                        FSR3 帧生成流程                                   │
└─────────────────────────────────────────────────────────────────────────┘

输入:
  - currentFrame: 当前渲染帧
  - history[0-2]: 历史帧
  - motionVector: 运动向量
  - depthBuffer: 深度缓冲

步骤:

1. 决策阶段
   │
   └─▶ FrameGenerator.shouldGenerateFrame()
           │
           ├─▶ mvManager.getAverageMotion()
           │
           ├─▶ 检查 frameDelta
           │
           └─▶ 返回 bool

2. 抖动计算
   │
   └─▶ FSR3JitterSystem.getJitter()
           │
           ├─▶ 计算 LANCZOS 抖动相位
           │
           └─▶ 返回 {jitterX, jitterY}

3. 运动向量锁定
   │
   └─▶ FSR3MotionVectorManager.lock()
           │
           ├─▶ 基于抖动调整 MV
           │
           └─▶ 返回锁定 MV

4. 深度缓冲锁定
   │
   └─▶ FSR3DepthBufferManager.lock()
           │
           ├─▶ 搜索最接近的锁定深度
           │
           └─▶ 返回锁定深度和权重

5. 帧生成
   │
   └─▶ nativeGenerateFrame()
           │
           ├─▶ 设置 Shader 常量
           │       ├─▶ EASU 参数
           │       └─▶ RCAS 参数
           │
           ├─▶ 绑定纹理
           │       ├─▶ currentColor
           │       ├─▶ history[0]
           │       ├─▶ lockedMotionVector
           │       ├─▶ lockedReactive
           │       └─▶ lockedDepth
           │
           └─▶ 调度 Compute Shader
                   ├─▶ EASU (16x16 工作组)
                   └─▶ RCAS (可选)

6. 输出
   │
   └─▶ generatedFrame
           │
           └─▶ 锁定到显示缓冲
```

---

## 决策逻辑

```
shouldGenerateFrame():
├── frameDelta > 阈值 → return false (帧间隔太大)
├── motion < 阈值 → return false (运动太慢)
└── 其他 → return true
```
