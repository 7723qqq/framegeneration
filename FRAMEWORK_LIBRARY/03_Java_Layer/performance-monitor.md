# 性能监控器

## 概述

`PerformanceMonitor.java` 实现了 FSR3 帧渲染的性能监控，支持 GPU 和 CPU 两侧的时间统计。

**源码位置**: `src/main/java/com/framegeneration/fsr3/performance/PerformanceMonitor.java`

---

## 核心组件

```java
public class PerformanceMonitor {
    private final boolean enabled;
    private final int[] gpuTimeQueries = new int[2];
    private boolean gpuQueriesInitialized = false;

    private double lastFSRTime = 0.0;
    private double averageFSRTime = 0.0;
    private int fsrFrameCount = 0;

    private double lastBlitTime = 0.0;
    private double averageBlitTime = 0.0;
    private int blitFrameCount = 0;

    private double lastFrameTime = 0.0;
    private double averageFrameTime = 0.0;
    private int totalFrameCount = 0;

    private float currentFPS = 0.0f;
    private static final double SLOW_FRAME_THRESHOLD_MS = 20.0;
    private static final int FPS_UPDATE_INTERVAL_MS = 500;
}
```

---

## GPU 查询初始化

```java
private void initializeGPUQueries() {
    try {
        String extensions = GL11.glGetString(GL11.GL_EXTENSIONS);
        if (extensions != null && extensions.contains("GL_ARB_timer_query")) {
            gpuTimeQueries[0] = GL15.glGenQueries();
            gpuTimeQueries[1] = GL15.glGenQueries();
            gpuQueriesInitialized = true;
            FSR3Logger.info("[{}] GPU timing enabled", TAG);
        } else {
            FSR3Logger.debug("[{}] GL_ARB_timer_query not available, using CPU timing", TAG);
        }
    } catch (Exception e) {
        gpuQueriesInitialized = false;
    }
}
```

---

## 帧时间统计

```java
public void beginFrame() {
    if (!enabled) return;
    frameStartTime = System.nanoTime();
}

public double endFrame() {
    if (!enabled) return 0.0;

    long endTime = System.nanoTime();
    lastFrameTime = (endTime - frameStartTime) / 1_000_000.0;
    averageFrameTime = (averageFrameTime * totalFrameCount + lastFrameTime) / (totalFrameCount + 1);
    totalFrameCount++;
    updateFPS();
    return lastFrameTime;
}

private void updateFPS() {
    framesSinceLastFPSUpdate++;
    long currentTime = System.currentTimeMillis();
    if (currentTime - lastFPSUpdateTime >= FPS_UPDATE_INTERVAL_MS) {
        currentFPS = (float) (framesSinceLastFPSUpdate * 1000.0 / (currentTime - lastFPSUpdateTime));
        framesSinceLastFPSUpdate = 0;
        lastFPSUpdateTime = currentTime;
    }
}
```

---

## FSR 时间统计

```java
public void beginFSRTiming() {
    if (!enabled) return;
    if (gpuQueriesInitialized) {
        GL30.glBeginQuery(GL33.GL_TIME_ELAPSED, gpuTimeQueries[0]);
    }
    fsrStartTime = System.nanoTime();
}

public void endFSRTiming() {
    if (!enabled) return;
    if (gpuQueriesInitialized) {
        GL30.glEndQuery(GL33.GL_TIME_ELAPSED);
        lastFSRTime = getGPUQueryTime(gpuTimeQueries[0]) / 1_000_000.0;
    } else {
        fsrEndTime = System.nanoTime();
        lastFSRTime = (fsrEndTime - fsrStartTime) / 1_000_000.0;
    }
    averageFSRTime = (averageFSRTime * fsrFrameCount + lastFSRTime) / (fsrFrameCount + 1);
    fsrFrameCount++;
}
```

---

## Blit 时间统计

```java
public void beginBlitTiming() {
    if (!enabled) return;
    if (gpuQueriesInitialized) {
        GL30.glBeginQuery(GL33.GL_TIME_ELAPSED, gpuTimeQueries[1]);
    }
}

public void endBlitTiming() {
    if (!enabled) return;
    if (gpuQueriesInitialized) {
        GL30.glEndQuery(GL33.GL_TIME_ELAPSED);
        lastBlitTime = getGPUQueryTime(gpuTimeQueries[1]) / 1_000_000.0;
    } else {
        lastBlitTime = (System.nanoTime() - fsrEndTime) / 1_000_000.0;
    }
    averageBlitTime = (averageBlitTime * blitFrameCount + lastBlitTime) / (blitFrameCount + 1);
    blitFrameCount++;
}
```

---

## GPU 查询结果获取

```java
private long getGPUQueryTime(int queryIndex) {
    if (!gpuQueriesInitialized) {
        return -1;
    }

    LongBuffer result = org.lwjgl.system.MemoryUtil.memAllocLong(1);
    try {
        GL33.glGetQueryObjectui64v(queryIndex, GL33.GL_QUERY_RESULT, result);
        return result.get(0);
    } catch (Exception e) {
        return -1;
    } finally {
        org.lwjgl.system.MemoryUtil.memFree(result);
    }
}
```

---

## 公共访问方法

```java
public float getCurrentFPS() { return currentFPS; }
public double getAverageFrameTime() { return averageFrameTime; }
public double getLastFSRTime() { return lastFSRTime; }
public double getAverageFSRTime() { return averageFSRTime; }
public double getLastBlitTime() { return lastBlitTime; }
public double getAverageBlitTime() { return averageBlitTime; }
public int getTotalFrameCount() { return totalFrameCount; }
public boolean isSlowFrame(double frameTime) { return frameTime > SLOW_FRAME_THRESHOLD_MS; }
```

---

## 清理与重置

```java
public void reset() {
    lastFSRTime = 0.0;
    averageFSRTime = 0.0;
    fsrFrameCount = 0;
    lastBlitTime = 0.0;
    averageBlitTime = 0.0;
    blitFrameCount = 0;
    lastFrameTime = 0.0;
    averageFrameTime = 0.0;
    totalFrameCount = 0;
    currentFPS = 0.0f;
    framesSinceLastFPSUpdate = 0;
    lastFPSUpdateTime = System.currentTimeMillis();
}

public void cleanup() {
    if (gpuQueriesInitialized) {
        GL15.glDeleteQueries(gpuTimeQueries[0]);
        GL15.glDeleteQueries(gpuTimeQueries[1]);
        gpuQueriesInitialized = false;
    }
    reset();
}
```

---

## 性能阈值

| 阈值 | 值 | 说明 |
|------|-----|------|
| `SLOW_FRAME_THRESHOLD_MS` | 20.0 | 慢帧判定阈值 |
| `FPS_UPDATE_INTERVAL_MS` | 500 | FPS 更新间隔 |

---

## 使用示例

```java
PerformanceMonitor monitor = new PerformanceMonitor(true);

// 帧开始
monitor.beginFrame();

// FSR 开始计时
monitor.beginFSRTiming();
// ... FSR 操作 ...
monitor.endFSRTiming();

// Blit 开始计时
monitor.beginBlitTiming();
// ... Blit 操作 ...
monitor.endBlitTiming();

// 帧结束
double frameTime = monitor.endFrame();

// 查询性能
float fps = monitor.getCurrentFPS();
double avgFrameTime = monitor.getAverageFrameTime();
double fsrTime = monitor.getLastFSRTime();

// 检查慢帧
if (monitor.isSlowFrame(frameTime)) {
    // 处理慢帧
}

// 重置
monitor.reset();

// 清理
monitor.cleanup();
```

---

## 相关文档

- [零拷贝 FSR 渲染器](zero-copy-fsr-renderer.md)
- [智能降级管理器](smart-fallback-manager.md)
- [性能分析器](../13_Performance/profiler.md)
