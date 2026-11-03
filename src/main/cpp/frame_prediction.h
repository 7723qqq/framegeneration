#pragma once

#include <cstdint>
#include <vector>
#include <algorithm>
#include <chrono>
#include <deque>
#include <mutex>
#include <atomic>
#include <cmath>

/**
 * Frame prediction for frame generation
 * 
 * Features:
 * Features: Kalman filter + trend-based prediction
 * 
 * Algorithm:
 * 1. Kalman filter for smooth prediction
 * 2. Trend analysis
 * 3. Adaptive smoothing
 * 4. Latency compensation
 */

namespace framegen {
namespace sync {

/**
 * Frame time data structure
 */
struct FrameTimeData {
    uint64_t frameId = 0;
    double frameTimeMs = 0.0;       // Actual frame time
    double predictedTimeMs = 0.0;   // Predicted frame time
    double targetTimeMs = 16.67;    // Target frame time (60 FPS)
    uint64_t timestampNs = 0;       // Timestamp in nanoseconds
    bool isDropped = false;         // Frame dropped or not
};

/**
 * Frame prediction configuration
 */
struct FramePredictionConfig {

    double processNoise = 0.001;     // Kalman process noise
    double measurementNoise = 0.01;  // Kalman measurement noise

    uint32_t historySize = 30;       // History buffer size
    uint32_t predictionHorizon = 3;  // Prediction horizon in frames

    double smoothingFactor = 0.3;    // Smoothing factor (0-1)

    bool enableLatencyCompensation = true;
    double targetLatencyMs = 50.0;   // Target latency in ms

    bool enableAdaptiveSmoothing = true;
    double minSmoothingFactor = 0.1;
    double maxSmoothingFactor = 0.5;
};

/**
 * Frame prediction statistics
 */
struct FramePredictionStats {

    double currentFPS = 0.0;
    double averageFPS = 0.0;
    double smoothedFPS = 0.0;

    double predictionError = 0.0;     // Prediction error
    double predictionAccuracy = 0.0;  // Prediction accuracy (%)

    double averageFrameTime = 0.0;
    double minFrameTime = 0.0;
    double maxFrameTime = 0.0;
    double frameTimeJitter = 0.0;     // Frame time jitter

    double inputLatencyMs = 0.0;
    double renderLatencyMs = 0.0;
    double totalLatencyMs = 0.0;

    double targetTimeMs = 16.67;

    double smoothnessScore = 0.0;     // Smoothness score (0-100)
    uint32_t droppedFrames = 0;
    uint32_t totalFrames = 0;
};

/**
 * Simple Kalman filter implementation
 */
class KalmanFilter {
public:
    /**
     * Initialize with noise parameters
     */
    void Initialize(double processNoise, double measurementNoise);
    
    /**
     * Update with new measurement
     * @param measurement New frame time measurement
     * @return Updated prediction
     */
    double Update(double measurement);
    
    /**
     * Get current prediction
     */
    double GetPrediction() const { return x_; }
    
    /**
     * Get error covariance
     */
    double GetErrorCovariance() const { return P_; }
    
private:
    double x_ = 0.0;   // State estimate
    double P_ = 1.0;   // Error covariance
    double Q_ = 0.001; // Process noise
    double R_ = 0.01;  // Measurement noise
    double K_ = 0.0;   // Kalman gain
};

/**
 * Frame predictor for frame generation
 */
class FramePredictor {
public:
    /**
     * Get singleton instance
     */
    static FramePredictor& Instance() {
        static FramePredictor instance;
        return instance;
    }
    
    /**
     * Initialize with config
     * @param config Configuration parameters
     */
    void Initialize(const FramePredictionConfig& config = FramePredictionConfig());
    
    /**
     * Called when frame starts
     * @param frameId Frame ID
     */
    void OnFrameStart(uint64_t frameId);
    
    /**
     * Called when frame ends
     * @param frameId Frame ID
     * @param actualFrameTimeMs Actual frame time in ms
     */
    void OnFrameEnd(uint64_t frameId, double actualFrameTimeMs);
    
    /**
     * Predict next frame time
     * @return Predicted frame time in ms
     */
    double PredictNextFrameTime() const;
    
    /**
     * Predict frame time N frames ahead
     * @param framesAhead Number of frames ahead
     * @return Predicted frame time
     */
    double PredictFutureFrameTime(uint32_t framesAhead);
    
    /**
     * Get recommended render latency
     * @return Latency in ms
     */
    double GetRecommendedRenderLatency() const;
    
    /**
     * Get current frame ID
     */
    uint64_t GetCurrentFrameId() const { return currentFrameId_; }
    
    /**
     * Get prediction statistics
     */
    const FramePredictionStats& GetStats() const { return stats_; }
    
    /**
     * Get current configuration
     */
    const FramePredictionConfig& GetConfig() const { return config_; }
    
    /**
     * Set configuration
     */
    void SetConfig(const FramePredictionConfig& config);
    
    /**
     * Print statistics to console
     */
    void PrintStats() const;
    
    /**
     * Reset all state
     */
    bool IsInitialized() const { return initialized_; }
    
private:
    FramePredictor() = default;
    ~FramePredictor() = default;

    FramePredictor(const FramePredictor&) = delete;
    FramePredictor& operator=(const FramePredictor&) = delete;
    
    /**
     * 
     */
    void UpdateStats();
    
    /**
     * Calculate adaptive smoothing factor based on frame time variance
     */
    double CalculateAdaptiveSmoothingFactor() const;
    
    /**
     * 
     */
    bool DetectFrameRateSpike() const;
    
    /**
     * 
     */
    double CalculateSmoothnessScore() const;

    mutable std::mutex mutex_;
    FramePredictionConfig config_;
    FramePredictionStats stats_;
    KalmanFilter kalmanFilter_;
    
    std::deque<FrameTimeData> frameHistory_;
    uint64_t currentFrameId_ = 0;
    uint64_t lastFrameTimestamp_ = 0;
    
    bool initialized_ = false;
    bool firstFrame_ = true;

    double currentSmoothingFactor_ = 0.3;

    static constexpr size_t MAX_HISTORY_SIZE = 120;  //  120 
};

} // namespace sync
} // namespace framegen
