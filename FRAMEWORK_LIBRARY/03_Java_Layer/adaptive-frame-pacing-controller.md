# Adaptive Frame Pacing Controller

## 概述

`AdaptiveFramePacingController.java` 实现了基于 PID 控制器的自适应帧节奏控制器，用于动态调整帧等待时间以维持目标 FPS。

**源码位置**: `src/main/java/com/framegeneration/fsr3/AdaptiveFramePacingController.java`

---

## PID 控制器参数

```java
// P1-1 FIX: PID parameters are now configurable via System properties.
// Defaults: fsr3.pid.kp=0.3, fsr3.pid.ki=0.1, fsr3.pid.kd=0.2
private static final double DEFAULT_KP = 0.3;
private static final double DEFAULT_KI = 0.1;
private static final double DEFAULT_KD = 0.2;

private final double KP;
private final double KI;
private final double KD;
```

---

## 属性

```java
private double targetFrameTimeMs;
private double currentAdjustment = 0.0;
private final ArrayDeque<Double> errorHistory = new ArrayDeque<>(10);

private final FramePacingAnalyzer analyzer = new FramePacingAnalyzer();
private double predictedInferenceMs = 4.0;
private final ArrayDeque<Double> inferenceHistory = new ArrayDeque<>(30);
```

---

## 构造函数

```java
public AdaptiveFramePacingController() {
    this(60.0);
}

public AdaptiveFramePacingController(double targetFPS) {
    // P1-1 FIX: Read PID gains from System properties with fallbacks to defaults.
    this.KP = readPIDProperty("fsr3.pid.kp", DEFAULT_KP);
    this.KI = readPIDProperty("fsr3.pid.ki", DEFAULT_KI);
    this.KD = readPIDProperty("fsr3.pid.kd", DEFAULT_KD);
    if (FSR3Logger.isDebugEnabled()) {
        FSR3Logger.debug("[AdaptiveFramePacingController] PID gains: Kp={}, Ki={}, Kd={}", KP, KI, KD);
    }
    setTargetFPS(targetFPS);
}
```

---

## 属性读取

```java
private static double readPIDProperty(String key, double defaultValue) {
    String prop = System.getProperty(key);
    if (prop == null || prop.isEmpty()) {
        return defaultValue;
    }
    try {
        double value = Double.parseDouble(prop.trim());
        // Clamp to reasonable range [0.0, 5.0] to prevent runaway gains
        return Math.max(0.0, Math.min(5.0, value));
    } catch (NumberFormatException e) {
        FSR3Logger.warn("[AdaptiveFramePacingController] Invalid PID property '{}={}', using default {}",
            key, prop, defaultValue);
        return defaultValue;
    }
}
```

---

## 核心计算

```java
public synchronized double calculateWaitTime(double actualFrameTimeMs) {
    double error = targetFrameTimeMs - actualFrameTimeMs;

    if (errorHistory.size() >= 10) {
        errorHistory.pollFirst();
    }
    errorHistory.addLast(error);

    double pTerm = KP * error;

    double integral = 0;
    for (double e : errorHistory) {
        integral += e;
    }
    integral /= errorHistory.size();
    double iTerm = KI * integral;

    double derivative = 0;
    if (errorHistory.size() >= 2) {
        Double[] errors = errorHistory.toArray(new Double[0]);
        derivative = errors[errors.length - 1] - errors[errors.length - 2];
    }
    double dTerm = KD * derivative;

    currentAdjustment = pTerm + iTerm + dTerm;
    currentAdjustment = Math.max(-5.0, Math.min(5.0, currentAdjustment));

    return Math.max(0.0, targetFrameTimeMs - actualFrameTimeMs + currentAdjustment);
}
```

---

## 推理时间预测

```java
public synchronized void recordInferenceTime(double inferenceTimeMs) {
    if (inferenceHistory.size() >= 30) {
        inferenceHistory.pollFirst();
    }
    inferenceHistory.addLast(inferenceTimeMs);

    updatePrediction();
}

private void updatePrediction() {
    if (inferenceHistory.isEmpty()) {
        return;
    }

    Double[] sorted = inferenceHistory.toArray(new Double[0]);
    java.util.Arrays.sort(sorted);

    int p90Index = (int) (sorted.length * 0.9);
    predictedInferenceMs = sorted[p90Index];
}

public boolean isInferenceStable() {
    if (inferenceHistory.size() < 10) {
        return true;
    }

    double minVal = Double.MAX_VALUE;
    double maxVal = Double.MIN_VALUE;
    for (double v : inferenceHistory) {
        minVal = Math.min(minVal, v);
        maxVal = Math.max(maxVal, v);
    }

    return (maxVal - minVal) < 2.0;
}
```

---

## 安全边界计算

```java
public double calculateSafetyMargin() {
    double baseMargin = 0.5;
    double inferenceMargin = predictedInferenceMs * 0.2;
    double jitterMargin = analyzer.calculateJitter() * 0.5;

    return baseMargin + inferenceMargin + jitterMargin;
}
```

---

## Fallback 触发条件

```java
public boolean shouldTriggerFallback() {
    double avgInference = analyzer.calculateAverageFSRInferenceTime();
    double p95FrameTime = analyzer.calculateP95FrameTime();

    if (avgInference > 8.0) {
        FSR3Logger.warn("FSR fallback triggered: avg={}ms", String.format("%.2f", avgInference));
        return true;
    }

    if (p95FrameTime > targetFrameTimeMs * 2.0) {
        FSR3Logger.warn("P95 fallback triggered: p95={}ms", String.format("%.2f", p95FrameTime));
        return true;
    }

    double jitter = analyzer.calculateJitter();
    if (jitter > targetFrameTimeMs * 0.5) {
        FSR3Logger.warn("Jitter fallback triggered: jitter={}ms", String.format("%.2f", jitter));
        return true;
    }

    return false;
}
```

---

## 最佳 Present 时间计算

```java
public double calculateOptimalPresentTime(long frameStartTimeNs, long renderTimeNs, long inferenceTimeNs) {
    long totalWorkTimeNs = renderTimeNs + inferenceTimeNs;
    double totalWorkTimeMs = totalWorkTimeNs / 1_000_000.0;

    double targetPresentTime = targetFrameTimeMs - calculateSafetyMargin();
    double waitTime = targetPresentTime - totalWorkTimeMs;

    return Math.max(0.0, waitTime);
}
```

---

## 配置属性

| 属性 | 默认值 | 说明 |
|------|--------|------|
| `fsr3.pid.kp` | 0.3 | 比例增益 |
| `fsr3.pid.ki` | 0.1 | 积分增益 |
| `fsr3.pid.kd` | 0.2 | 微分增益 |

---

## Fallback 阈值

| 条件 | 阈值 | 说明 |
|------|------|------|
| 平均推理时间 | > 8.0ms | FSR 推理过慢 |
| P95 帧时间 | > 2x 目标帧时间 | 尾部延迟过高 |
| 抖动 | > 0.5x 目标帧时间 | 帧节奏不稳定 |

---

## 相关文档

- [帧节奏分析器](frame-pacing-analyzer.md)
- [性能监控器](performance-monitor.md)
- [智能降级管理器](smart-fallback-manager.md)
