# 帧预测系统

## 概述

`frame_prediction.cpp` 实现了基于 Kalman 滤波器的帧时间预测系统，用于帧率平滑和延迟补偿。

**源码位置**: `src/main/cpp/frame_prediction.cpp`

---

## 命名空间

```cpp
namespace framegen {
namespace sync {
```

---

## KalmanFilter

### 初始化

```cpp
void KalmanFilter::Initialize(double processNoise, double measurementNoise) {
    Q_ = processNoise;    // 过程噪声
    R_ = measurementNoise; // 测量噪声
    x_ = 0.0;              // 估计值
    P_ = 1.0;              // 估计误差协方差
}
```

### 更新

```cpp
double KalmanFilter::Update(double measurement) {
    P_ = P_ + Q_;                                    // 预测
    K_ = P_ / (P_ + R_);                             // Kalman 增益
    x_ = x_ + K_ * (measurement - x_);               // 修正
    P_ = (1.0 - K_) * P_;                            // 更新误差协方差

    return x_;
}
```

---

## FramePredictor

### 配置结构

```cpp
struct FramePredictionConfig {
    uint32_t historySize = 60;
    uint32_t predictionHorizon = 3;
    double smoothingFactor = 0.1;
    double processNoise = 0.001;
    double measurementNoise = 0.1;
    bool enableAdaptiveSmoothing = true;
    bool enableLatencyCompensation = false;
    double targetLatencyMs = 16.67;
};
```

### 统计结构

```cpp
struct FramePredictionStats {
    double targetTimeMs = 16.67;     // 目标帧时间 (60 FPS)
    double averageFrameTime = 0.0;
    double minFrameTime = 0.0;
    double maxFrameTime = 0.0;
    double frameTimeJitter = 0.0;
    double currentFPS = 0.0;
    double averageFPS = 0.0;
    double smoothedFPS = 0.0;
    double predictionAccuracy = 0.0;
    double predictionError = 0.0;
    double smoothnessScore = 0.0;
    uint32_t droppedFrames = 0;
    uint32_t totalFrames = 0;
};
```

---

## 初始化

```cpp
void FramePredictor::Initialize(const FramePredictionConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    config_ = config;
    kalmanFilter_.Initialize(config.processNoise, config.measurementNoise);
    frameHistory_.clear();
    stats_ = FramePredictionStats();
    stats_.targetTimeMs = 1000.0 / 60.0;

    currentFrameId_ = 0;
    lastFrameTimestamp_ = 0;
    firstFrame_ = true;

    initialized_ = true;
}
```

---

## 帧开始回调

```cpp
void FramePredictor::OnFrameStart(uint64_t frameId) {
    std::lock_guard<std::mutex> lock(mutex_);

    currentFrameId_ = frameId;
    auto now = std::chrono::high_resolution_clock::now();
    uint64_t timestampNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
        now.time_since_epoch()).count();

    if (!firstFrame_ && lastFrameTimestamp_ > 0) {
        uint64_t deltaNs = timestampNs - lastFrameTimestamp_;
        double frameTimeMs = static_cast<double>(deltaNs) / 1000000.0;

        FrameTimeData data;
        data.frameId = frameId;
        data.frameTimeMs = frameTimeMs;
        data.timestampNs = timestampNs;

        frameHistory_.push_back(data);
        if (frameHistory_.size() > MAX_HISTORY_SIZE) {
            frameHistory_.pop_front();
        }

        // Kalman 预测更新
        double predictedFrameTime = kalmanFilter_.Update(frameTimeMs);
        data.predictedTimeMs = predictedFrameTime;

        // 自适应平滑因子
        if (config_.enableAdaptiveSmoothing) {
            currentSmoothingFactor_ = CalculateAdaptiveSmoothingFactor();
        }

        // 检测丢帧
        if (frameTimeMs > stats_.targetTimeMs * 2.0) {
            data.isDropped = true;
            stats_.droppedFrames++;
        }
    }

    firstFrame_ = false;
    lastFrameTimestamp_ = timestampNs;
}
```

---

## 帧结束回调

```cpp
void FramePredictor::OnFrameEnd(uint64_t frameId, double actualFrameTimeMs) {
    stats_.totalFrames++;

    // 计算 FPS
    if (actualFrameTimeMs > 0.0) {
        stats_.currentFPS = 1000.0 / actualFrameTimeMs;
        stats_.averageFPS = 1000.0 / stats_.averageFrameTime;
    }

    // 预测误差
    if (!frameHistory_.empty()) {
        const auto& lastFrame = frameHistory_.back();
        double error = std::abs(lastFrame.frameTimeMs - lastFrame.predictedTimeMs);
        stats_.predictionError = 0.9 * stats_.predictionError + 0.1 * error;
        stats_.predictionAccuracy = 100.0 * (1.0 - (error / lastFrame.predictedTimeMs));
    }

    // 帧时间抖动
    if (frameHistory_.size() >= 2) {
        std::vector<double> frameTimes;
        for (const auto& frame : frameHistory_) {
            frameTimes.push_back(frame.frameTimeMs);
        }
        double mean = std::accumulate(frameTimes.begin(), frameTimes.end(), 0.0) / frameTimes.size();
        double variance = 0.0;
        for (double ft : frameTimes) {
            variance += (ft - mean) * (ft - mean);
        }
        variance /= frameTimes.size();
        stats_.frameTimeJitter = std::sqrt(variance);
    }

    stats_.smoothnessScore = CalculateSmoothnessScore();
}
```

---

## 预测方法

### 预测下一帧时间

```cpp
double FramePredictor::PredictNextFrameTime() const {
    if (!initialized_ || frameHistory_.empty()) {
        return stats_.targetTimeMs;
    }
    return kalmanFilter_.GetPrediction();
}
```

### 预测未来帧时间

```cpp
double FramePredictor::PredictFutureFrameTime(uint32_t framesAhead) {
    double currentPrediction = kalmanFilter_.GetPrediction();

    if (framesAhead == 0) {
        return currentPrediction;
    }

    // 计算最近 3 帧平均
    size_t recentCount = std::min(static_cast<size_t>(3), frameHistory_.size());
    double recentAvg = ...;

    // 计算之前 3 帧平均
    double olderAvg = ...;

    // 趋势外推
    double trend = recentAvg - olderAvg;
    double extrapolation = currentPrediction + trend * (framesAhead * 0.3);

    return std::max(stats_.targetTimeMs * 0.5,
                   std::min(stats_.targetTimeMs * 2.0, extrapolation));
}
```

---

## 自适应平滑因子

```cpp
double FramePredictor::CalculateAdaptiveSmoothingFactor() const {
    if (frameHistory_.size() < 10) {
        return config_.smoothingFactor;
    }

    // 计算最近 10 帧的标准差
    double stddev = ...;

    // 高方差 -> 更多平滑
    // 低方差 -> 更少平滑
    double adaptiveFactor = config_.smoothingFactor;

    if (stddev > 5.0) {
        adaptiveFactor = config_.maxSmoothingFactor;
    } else if (stddev < 2.0) {
        adaptiveFactor = config_.minSmoothingFactor;
    } else {
        double ratio = (stddev - 2.0) / 3.0;
        adaptiveFactor = config_.minSmoothingFactor +
                        ratio * (config_.maxSmoothingFactor - config_.minSmoothingFactor);
    }

    return adaptiveFactor;
}
```

---

## 平滑度评分

```cpp
double FramePredictor::CalculateSmoothnessScore() const {
    // 返回 0-100 的分数
    if (stats_.frameTimeJitter < 1.0) {
        return 100.0;  // 优秀
    } else if (stats_.frameTimeJitter < 5.0) {
        return 100.0 - (stats_.frameTimeJitter - 1.0) * 15.0;
    } else {
        return std::max(0.0, 40.0 - (stats_.frameTimeJitter - 5.0) * 8.0);
    }
}
```

---

## 延迟补偿

```cpp
double FramePredictor::GetRecommendedRenderLatency() const {
    if (!initialized_ || !config_.enableLatencyCompensation) {
        return config_.targetLatencyMs;
    }

    double baseLatency = config_.targetLatencyMs;

    // 高抖动检测，增加延迟
    if (stats_.frameTimeJitter > 5.0) {
        return baseLatency * 1.5;
    }

    // 高预测精度，可减少延迟
    if (stats_.predictionAccuracy > 90.0) {
        return baseLatency * 0.8;
    }

    return baseLatency;
}
```

---

## 丢帧检测

```cpp
bool FramePredictor::DetectFrameRateSpike() const {
    if (frameHistory_.size() < 5) return false;

    const auto& latest = frameHistory_.back();

    // 计算之前 4 帧平均
    double prevAvg = ...;

    // 检测超过 50% 变化
    if (prevAvg <= 0.0) return false;
    double changeRatio = std::abs(latest.frameTimeMs - prevAvg) / prevAvg;
    return changeRatio > 0.5;
}
```

---

## 统计输出

```cpp
void FramePredictor::PrintStats() const {
    LOG_INFO("=== Frame Prediction Stats ===");
    LOG_INFO("   Current FPS: %.1f", stats_.currentFPS);
    LOG_INFO("   Average FPS: %.1f", stats_.averageFPS);
    LOG_INFO("   Prediction accuracy: %.1f%%", stats_.predictionAccuracy);
    LOG_INFO("   Prediction error: %.2fms", stats_.predictionError);
    LOG_INFO("   Frame time jitter: %.2fms", stats_.frameTimeJitter);
    LOG_INFO("   Smoothness score: %.1f/100", stats_.smoothnessScore);
    LOG_INFO("   Dropped frames: %u / %u", stats_.droppedFrames, stats_.totalFrames);
}
```

---

## 常量定义

| 常量 | 值 | 说明 |
|------|-----|------|
| `MAX_HISTORY_SIZE` | 120 | 最大历史帧数 |
| 默认目标帧时间 | 16.67ms | 60 FPS |
| 丢帧阈值 | 2x 目标时间 | 超过则视为丢帧 |
| 抖动 "低" 阈值 | < 2.0ms | 最小平滑 |
| 抖动 "高" 阈值 | > 5.0ms | 最大平滑 |

---

## 相关文档

- [异步帧同步器](async-frame-sync.md)
- [自旋锁](spinlock.md)
- [帧同步机制](frame-sync.md)
