# 智能降级管理器

## 概述

`SmartFallbackManager.java` 实现了基于帧时间的智能性能降级和升级机制，确保在性能波动时自动调整渲染质量。

**源码位置**: `src/main/java/com/framegeneration/fsr3/fallback/SmartFallbackManager.java`

---

## 核心参数

```java
public class SmartFallbackManager {
    private static final double SLOW_FRAME_THRESHOLD_MS = 20.0;
    private static final int CONSECUTIVE_SLOW_FRAMES_FOR_DOWNGRADE = 5;
    private static final int CONSECUTIVE_FAST_FRAMES_FOR_UPGRADE = 10;
    private static final long DOWNGRADE_COOLDOWN_MS = 5000;
    private static final int MAX_PERFORMANCE_LEVEL = 3;
    private static final int MIN_PERFORMANCE_LEVEL = 0;

    private int consecutiveSlowFrames = 0;
    private int consecutiveFastFrames = 0;
    private int performanceLevel = 0;
    private String downgradeReason = "";
    private long lastDowngradeTime = 0;
}
```

---

## 性能更新

```java
public void updatePerformance(double frameTimeMs) {
    if (!enabled) return;

    if (frameTimeMs > SLOW_FRAME_THRESHOLD_MS) {
        consecutiveSlowFrames++;
        consecutiveFastFrames = 0;

        if (consecutiveSlowFrames >= CONSECUTIVE_SLOW_FRAMES_FOR_DOWNGRADE) {
            if (System.currentTimeMillis() - lastDowngradeTime > DOWNGRADE_COOLDOWN_MS) {
                downgradePerformance("Consecutive slow frames: " + consecutiveSlowFrames);
            }
        }
    } else {
        consecutiveFastFrames++;
        consecutiveSlowFrames = 0;

        if (consecutiveFastFrames >= CONSECUTIVE_FAST_FRAMES_FOR_UPGRADE) {
            upgradePerformance();
        }
    }
}
```

---

## 降级逻辑

```java
private void downgradePerformance(String reason) {
    if (performanceLevel < MAX_PERFORMANCE_LEVEL) {
        performanceLevel++;
        lastDowngradeTime = System.currentTimeMillis();
        downgradeReason = reason;
        FSR3Logger.warn("[{}] Downgrade to level {}: {}", TAG, performanceLevel, reason);
    }
}

private void upgradePerformance() {
    if (performanceLevel > MIN_PERFORMANCE_LEVEL) {
        performanceLevel--;
        consecutiveFastFrames = 0;
        FSR3Logger.info("[{}] Upgrade to level {}", TAG, performanceLevel);
    }
}
```

---

## 公共访问方法

```java
public int getPerformanceLevel() { return performanceLevel; }
public String getDowngradeReason() { return downgradeReason; }
public int getConsecutiveSlowFrames() { return consecutiveSlowFrames; }
public int getConsecutiveFastFrames() { return consecutiveFastFrames; }
public long getLastDowngradeTime() { return lastDowngradeTime; }
public boolean isEnabled() { return enabled; }
public int getMaxPerformanceLevel() { return MAX_PERFORMANCE_LEVEL; }
public int getMinPerformanceLevel() { return MIN_PERFORMANCE_LEVEL; }
```

---

## 重置与强制设置

```java
public void reset() {
    consecutiveSlowFrames = 0;
    consecutiveFastFrames = 0;
    performanceLevel = 0;
    downgradeReason = "";
    lastDowngradeTime = 0;
}

public void forceSetPerformanceLevel(int level) {
    if (level >= MIN_PERFORMANCE_LEVEL && level <= MAX_PERFORMANCE_LEVEL) {
        performanceLevel = level;
        FSR3Logger.info("[{}] Performance level forced to {}", TAG, level);
    } else {
        FSR3Logger.warn("[{}] Invalid performance level: {}", TAG, level);
    }
}
```

---

## 性能等级

| 等级 | 说明 | 典型操作 |
|------|------|----------|
| 0 | 最高质量 | 完整 FSR3/4 |
| 1 | 降低质量 | 减少后处理 |
| 2 | 进一步降低 | 简化光流 |
| 3 | 最低质量 | 基础 upscale |

---

## 降级阈值参数

| 参数 | 值 | 说明 |
|------|-----|------|
| `SLOW_FRAME_THRESHOLD_MS` | 20.0 | 慢帧判定阈值 (ms) |
| `CONSECUTIVE_SLOW_FRAMES_FOR_DOWNGRADE` | 5 | 连续慢帧触发降级数 |
| `CONSECUTIVE_FAST_FRAMES_FOR_UPGRADE` | 10 | 连续快帧触发升级数 |
| `DOWNGRADE_COOLDOWN_MS` | 5000 | 降级冷却时间 (ms) |

---

## 使用示例

```java
SmartFallbackManager manager = new SmartFallbackManager(true);

// 在每帧渲染后更新
public void onFrameRendered(double frameTimeMs) {
    manager.updatePerformance(frameTimeMs);

    if (manager.getPerformanceLevel() > 0) {
        adjustQuality(manager.getPerformanceLevel());
    }
}

// 查询状态
int level = manager.getPerformanceLevel();
String reason = manager.getDowngradeReason();

// 强制等级
manager.forceSetPerformanceLevel(2);

// 重置
manager.reset();
```

---

## 状态转换图

```
                    连续慢帧 >= 5
    +----------------------------------+
    |                                  v
[等级 0] -----------------------------> [等级 1]
    ^                                  |
    |                                  v
    |    连续快帧 >= 10           [等级 2]
    |                                  |
    +----------------------------------+
    |                                  v
    +-----------------------------> [等级 3]

    冷却期 5 秒内不会再次降级
```

---

## 相关文档

- [零拷贝 FSR 渲染器](zero-copy-fsr-renderer.md)
- [性能监控器](performance-monitor.md)
- [自动降级](../12_Error_Handling/degradation.md)
