#include "frame_prediction.h"
#include "fsr3_logging.h"
#include <algorithm>
#include <numeric>
#include <cmath>

namespace framegen {
namespace sync {

// ========== KalmanFilter  ==========

void KalmanFilter::Initialize(double processNoise, double measurementNoise) {
    Q_ = processNoise;
    R_ = measurementNoise;
    x_ = 0.0;
    P_ = 1.0;
}

double KalmanFilter::Update(double measurement) {

    P_ = P_ + Q_;  // 

    K_ = P_ / (P_ + R_);  // 
    x_ = x_ + K_ * (measurement - x_);  // 
    P_ = (1.0 - K_) * P_;  // 
    
    return x_;
}

// ========== FramePredictor  ==========

void FramePredictor::Initialize(const FramePredictionConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (initialized_) {
        LOG_WARNING("Frame predictor already initialized, skipping");
        return;
    }
    
    config_ = config;

    kalmanFilter_.Initialize(config.processNoise, config.measurementNoise);

    frameHistory_.clear();

    stats_ = FramePredictionStats();
    stats_.targetTimeMs = 1000.0 / 60.0;  //  60 FPS
    
    currentFrameId_ = 0;
    lastFrameTimestamp_ = 0;
    firstFrame_ = true;
    
    initialized_ = true;
    
    LOG_INFO("Frame prediction system initialized");
    LOG_INFO("  History size: %u", config_.historySize);
    LOG_INFO("  Prediction horizon: %u frames", config_.predictionHorizon);
    LOG_INFO("  Smoothing factor: %.2f", config_.smoothingFactor);
    LOG_INFO("  Latency compensation: %s", config_.enableLatencyCompensation ? "enabled" : "disabled");
}

void FramePredictor::OnFrameStart(uint64_t frameId) {
    if (!initialized_) return;
    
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
        data.targetTimeMs = stats_.targetTimeMs;
        
        frameHistory_.push_back(data);

        if (frameHistory_.size() > MAX_HISTORY_SIZE) {
            frameHistory_.pop_front();
        }

        double predictedFrameTime = kalmanFilter_.Update(frameTimeMs);
        data.predictedTimeMs = predictedFrameTime;

        if (config_.enableAdaptiveSmoothing) {
            currentSmoothingFactor_ = CalculateAdaptiveSmoothingFactor();
        }
        
        double smoothedFrameTime = currentSmoothingFactor_ * frameTimeMs + 
                                  (1.0 - currentSmoothingFactor_) * stats_.averageFrameTime;
        
        stats_.averageFrameTime = smoothedFrameTime;
        
        if (frameTimeMs < stats_.minFrameTime || stats_.minFrameTime == 0.0) {
            stats_.minFrameTime = frameTimeMs;
        }
        if (frameTimeMs > stats_.maxFrameTime) {
            stats_.maxFrameTime = frameTimeMs;
        }
        
        if (frameTimeMs > stats_.targetTimeMs * 2.0) {
            data.isDropped = true;
            stats_.droppedFrames++;
            LOG_DEBUG("[WARN] Frame drop detected: %.2fms (> %.2fms)",
                     frameTimeMs, stats_.targetTimeMs * 2.0);
        }
    }
    
    firstFrame_ = false;
    lastFrameTimestamp_ = timestampNs;
}

void FramePredictor::OnFrameEnd(uint64_t frameId, double actualFrameTimeMs) {
    (void)frameId;  // reserved for future use
    if (!initialized_) return;
    
    std::lock_guard<std::mutex> lock(mutex_);

    UpdateStats();
    
    stats_.totalFrames++;
    
    //  FPS
    if (actualFrameTimeMs > 0.0) {
        stats_.currentFPS = 1000.0 / actualFrameTimeMs;
        stats_.averageFPS = 1000.0 / stats_.averageFrameTime;
    }

    if (!frameHistory_.empty()) {
        const auto& lastFrame = frameHistory_.back();
        double error = std::abs(lastFrame.frameTimeMs - lastFrame.predictedTimeMs);

        stats_.predictionError = 0.9 * stats_.predictionError + 0.1 * error;
        
        if (lastFrame.predictedTimeMs > 0.0) {
            stats_.predictionAccuracy = 100.0 * (1.0 - (error / lastFrame.predictedTimeMs));
            stats_.predictionAccuracy = std::max(0.0, std::min(100.0, stats_.predictionAccuracy));
        }
    }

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

double FramePredictor::PredictNextFrameTime() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!initialized_ || frameHistory_.empty()) {
        return stats_.targetTimeMs;  // 
    }

    return kalmanFilter_.GetPrediction();
}

double FramePredictor::PredictFutureFrameTime(uint32_t framesAhead) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!initialized_ || frameHistory_.empty()) {
        return stats_.targetTimeMs;
    }
    
    // Get current prediction from Kalman filter
    double currentPrediction = kalmanFilter_.GetPrediction();
    
    if (framesAhead == 0) {
        return currentPrediction;
    }

    if (frameHistory_.size() < 5) {
        return currentPrediction;
    }

    //  3 
    size_t recentCount = std::min(static_cast<size_t>(3), frameHistory_.size());
    size_t recentStart = frameHistory_.size() - recentCount;
    double recentAvg = 0.0;
    for (size_t i = recentStart; i < frameHistory_.size(); ++i) {
        recentAvg += frameHistory_[i].frameTimeMs;
    }
    recentAvg /= recentCount;

    //  3 
    size_t olderCount = std::min(static_cast<size_t>(3), recentStart);
    double olderAvg = 0.0;
    for (size_t i = 0; i < olderCount; ++i) {
        olderAvg += frameHistory_[i].frameTimeMs;
    }
    olderAvg /= olderCount;

    double trend = recentAvg - olderAvg;

    // Calculate extrapolation with trend
    double extrapolation = currentPrediction + trend * (framesAhead * 0.3);

    return std::max(stats_.targetTimeMs * 0.5,
                   std::min(stats_.targetTimeMs * 2.0, extrapolation));
}

double FramePredictor::GetRecommendedRenderLatency() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!initialized_ || !config_.enableLatencyCompensation) {
        return config_.targetLatencyMs;
    }

    double baseLatency = config_.targetLatencyMs;
    
    // High jitter detected, increase latency
    if (stats_.frameTimeJitter > 5.0) {
        return baseLatency * 1.5;  // Increase by 50%
    }
    
    // High prediction accuracy, can reduce latency
    if (stats_.predictionAccuracy > 90.0) {
        return baseLatency * 0.8;  // Reduce by 20%
    }
    
    return baseLatency;
}

void FramePredictor::SetConfig(const FramePredictionConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    bool wasEnabled = initialized_;
    config_ = config;
    
    if (wasEnabled) {
        // Re-initialize Kalman filter
        kalmanFilter_.Initialize(config.processNoise, config.measurementNoise);
        LOG_INFO("Frame prediction config updated");
    }
}

void FramePredictor::UpdateStats() {

    //  FPS
    if (!frameHistory_.empty()) {
        double totalFrameTime = 0.0;
        for (const auto& frame : frameHistory_) {
            totalFrameTime += frame.frameTimeMs;
        }
        stats_.averageFrameTime = totalFrameTime / frameHistory_.size();
    }
}

double FramePredictor::CalculateAdaptiveSmoothingFactor() const {

    if (frameHistory_.size() < 10) {
        return config_.smoothingFactor;
    }

    std::vector<double> recentTimes;
    for (auto it = frameHistory_.rbegin(); it != frameHistory_.rend() && recentTimes.size() < 10; ++it) {
        recentTimes.push_back(it->frameTimeMs);
    }
    
    double mean = std::accumulate(recentTimes.begin(), recentTimes.end(), 0.0) / recentTimes.size();
    double variance = 0.0;
    for (double ft : recentTimes) {
        variance += (ft - mean) * (ft - mean);
    }
    variance /= recentTimes.size();
    
    double stddev = std::sqrt(variance);
    
    // Adaptive smoothing based on variance
    // High variance -> use more smoothing
    // Low variance -> use less smoothing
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

bool FramePredictor::DetectFrameRateSpike() const {
    if (frameHistory_.size() < 5) return false;

    const auto& latest = frameHistory_.back();

    //  4 
    double prevAvg = 0.0;
    size_t prevCount = std::min(static_cast<size_t>(4), frameHistory_.size() - 1);
    size_t startIdx = frameHistory_.size() - 1 - prevCount;
    for (size_t i = startIdx; i < frameHistory_.size() - 1; ++i) {
        prevAvg += frameHistory_[i].frameTimeMs;
    }
    if (prevCount == 0) return false;
    prevAvg /= prevCount;

    //  50%
    if (prevAvg <= 0.0) return false;
    double changeRatio = std::abs(latest.frameTimeMs - prevAvg) / prevAvg;
    return changeRatio > 0.5;
}

double FramePredictor::CalculateSmoothnessScore() const {
    //  (0-100)
    
    if (stats_.frameTimeJitter == 0.0) {
        return 100.0;  // 
    }
    
    //  < 1ms: 100 
    //  1-5ms: 
    //  > 5ms: 
    
    if (stats_.frameTimeJitter < 1.0) {
        return 100.0;
    } else if (stats_.frameTimeJitter < 5.0) {
        return 100.0 - (stats_.frameTimeJitter - 1.0) * 15.0;
    } else {
        return std::max(0.0, 40.0 - (stats_.frameTimeJitter - 5.0) * 8.0);
    }
}

void FramePredictor::PrintStats() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    LOG_INFO("=== Frame Prediction Stats ===");
    LOG_INFO("   Current FPS: %.1f", stats_.currentFPS);
    LOG_INFO("   Average FPS: %.1f", stats_.averageFPS);
    LOG_INFO("   Smoothed FPS: %.1f", stats_.smoothedFPS);
    LOG_INFO("   Prediction accuracy: %.1f%%", stats_.predictionAccuracy);
    LOG_INFO("   Prediction error: %.2fms", stats_.predictionError);
    LOG_INFO("   Frame time jitter: %.2fms", stats_.frameTimeJitter);
    LOG_INFO("   Smoothness score: %.1f/100", stats_.smoothnessScore);
    LOG_INFO("   Dropped frames: %u / %u", stats_.droppedFrames, stats_.totalFrames);
    LOG_INFO("   Recommended render latency: %.1fms", GetRecommendedRenderLatency());
}

} // namespace sync
} // namespace framegen
