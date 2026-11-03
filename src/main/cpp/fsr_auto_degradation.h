#pragma once

#include "fsr_version_manager.h"
#include "fsr_all_versions.h"
#include <atomic>
#include <mutex>

/**
 * Auto-degradation manager for FSR versions
 * 
 * Purpose: Automatically switch between FSR versions based on performance
 * Purpose: Maintain stable framerate while maximizing visual quality
 */

namespace fsr {

/**
 * Auto-degradation configuration
 */
struct AutoDegradationConfig {
    // Minimum FPS threshold
    float minFpsThreshold = 30.0f;

    // Number of frames below threshold before degradation
    uint32_t framesBeforeDegradation = 60;

    // FPS threshold for upgrade consideration
    float upgradeFpsThreshold = 50.0f;

    uint32_t framesBeforeUpgrade = 120;

    bool enabled = true;

    // Minimum FSR version to use
    FSRVersion minimumVersion = FSRVersion::FSR1;

    // Maximum FSR version to use (FSR4.1 is highest, will try to use it first then downgrade)
    FSRVersion maximumVersion = FSRVersion::FSR4_1;
};

/**
 * Degradation states
 */
enum class DegradationState {
    Normal,      // Normal operation
    Warning,     // Approaching threshold
    Degrading,   // Actively degrading
    Upgrading,   // Actively upgrading
    Degraded,    // Already degraded
    Locked       // User has locked the state
};

/**
 * Performance statistics
 */
struct PerformanceStats {
    float currentFPS = 0.0f;
    float averageFPS = 0.0f;
    float minFPS = 999.0f;
    float maxFPS = 0.0f;
    
    uint32_t lowFPSFrames = 0;  // Frames below threshold
    uint32_t totalFrames = 0;
    
    double averageFrameTime = 0.0;
    double minFrameTime = 0.0;
    double maxFrameTime = 0.0;
};

/**
 * Auto-degradation manager class
 */
class AutoDegradationManager {
public:
    /**
     * Get singleton instance
     */
    static AutoDegradationManager& Instance() {
        static AutoDegradationManager instance;
        return instance;
    }
    
    /**
     * Initialize with config
     * @param config Configuration parameters
     */
    void Initialize(const AutoDegradationConfig& config = AutoDegradationConfig());
    
    /**
     * Update state with new frame time
     * @param frameTime Current frame time in ms
     * @param currentVersion Current FSR version
     */
    void Update(float frameTime, FSRVersion currentVersion);
    
    /**
     * Check if should degrade
     * @return true if degradation is recommended
     */
    bool ShouldDegrade() const;
    
    /**
     * Check if should upgrade
     * @return true if upgrade is recommended
     */
    bool ShouldUpgrade() const;
    
    /**
     * Get target version for degradation/upgrade
     * @param currentVersion Current version
     * @return Target version
     */
    FSRVersion GetTargetVersion(FSRVersion currentVersion) const;
    
    /**
     * Reset all counters and states
     */
    void Reset();
    
    /**
     * Lock/unlock degradation state
     * @param locked true to lock
     */
    void SetLocked(bool locked);
    
    /**
     * Get current state
     */
    DegradationState GetState() const { return state_; }
    
    /**
     * Get performance statistics
     */
    const PerformanceStats& GetStats() const { return stats_; }
    
    /**
     * Get current configuration
     */
    const AutoDegradationConfig& GetConfig() const { return config_; }
    
    /**
     * Set configuration
     */
    void SetConfig(const AutoDegradationConfig& config);
    
    /**
     * Get statistics as string
     */
    std::string GetStatsString() const;

    /**
     * 
     */
    bool IsInitialized() const { return initialized_; }

    /**
     * 
     */
    void PrintStats() const;

private:
    AutoDegradationManager() = default;
    ~AutoDegradationManager() = default;

    AutoDegradationManager(const AutoDegradationManager&) = delete;
    AutoDegradationManager& operator=(const AutoDegradationManager&) = delete;
    
    /**
     *  FPS
     */
    float CalculateFPS() const;
    
    /**
     * 
     */
    void UpdateSlidingWindow(float frameTime);
    
    /**
     * 
     */
    bool IsPerformanceTrendingDown() const;

    mutable std::mutex mutex_;
    AutoDegradationConfig config_;
    DegradationState state_ = DegradationState::Normal;
    PerformanceStats stats_;
    bool initialized_ = false;

    static constexpr size_t SLIDING_WINDOW_SIZE = 120;
    static constexpr uint32_t TREND_WINDOW_MIN_SAMPLES = 10;
    float frameTimeWindow_[SLIDING_WINDOW_SIZE] = {};
    size_t windowIndex_ = 0;
    bool windowFull_ = false;

    uint32_t consecutiveLowFPSFrames_ = 0;
    uint32_t consecutiveGoodFPSFrames_ = 0;

    FSRVersion currentVersion_;
    uint64_t lastDegradationFrame_ = 0;
    uint64_t lastUpgradeFrame_ = 0;

    static constexpr uint64_t MIN_FRAMES_BETWEEN_SWITCHES = 300;
    static constexpr float PERFORMANCE_TREND_THRESHOLD = 1.1f;
};

} // namespace fsr
