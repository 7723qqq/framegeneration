# Minecraft 渲染帧流程

## 完整时序

```
┌─────────────────────────────────────────────────────────────────────────┐
│                        Minecraft 渲染管线                               │
└─────────────────────────────────────────────────────────────────────────┘

1. RenderTickEvent.START
   │
   ├─▶ FSRUnifiedManager.onFrameStart()
   │       │
   │       ├─▶ processConfigChange()
   │       │
   │       ├─▶ performanceStats.beginFrame()
   │       │
   │       └─▶ framePacing.beginFrame()
   │
2. Minecraft 渲染到 Framebuffer
   │
   ├─▶ Mixin: BakedTerrainRenderer.draw()
   │
   ├─▶ Mixin: EntityRenderer.render()
   │
   └─▶ Mixin: LayeredBackgroundRenderer.draw()
   │
3. GL Hijack Layer 拦截
   │
   └─▶ gl_hook_manager.cpp
           │
           ├─▶ 捕获当前 Framebuffer
           │
           └─▶ FSRUnifiedManager.submitFrame()
                   │
                   ├─▶ FSRAdapter.processFrame()
                   │       │
                   │       └─▶ 版本处理 (FSR1/2/3/4)
                   │
                   └─▶ FSR3GLVulkanInterop.exportToGL()
   │
4. Display 更新
   │
   └─▶ RenderTickEvent.END
           │
           └─▶ FSRUnifiedManager.onFrameEnd()
                   │
                   ├─▶ framePacing.signalFrameComplete()
                   │
                   └─▶ state = READY
```

---

## 关键调用点

| 阶段 | 调用 | 说明 |
|------|------|------|
| 帧开始 | `onFrameStart()` | 处理配置变更，开始帧计时 |
| 渲染拦截 | `gl_hook_manager` | 捕获 GL 帧缓冲 |
| 导入 | `importGLFramebuffer()` | GL → VK 传输 |
| 处理 | `processFrame()` | FSR 核心处理 |
| 导出 | `exportToGL()` | VK → GL 传输 |
| 帧结束 | `onFrameEnd()` | 信号完成，更新状态 |
