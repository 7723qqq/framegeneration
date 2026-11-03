#include "fsr_auto_degradation.h"
#include "fsr3_logging.h"
#include <sstream>
#include <iomanip>
#include <numeric>
#include <algorithm>

namespace fsr {

void AutoDegradationManager::Initialize(const AutoDegradationConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);

    config_ = config;
    state_ = DegradationState::Normal;
    stats_ = PerformanceStats();
    initialized_ = true;

    std::fill(std::begin(frameTimeWindow_), std::end(frameTimeWindow_), 0.0f);
    windowIndex_ = 0;
    windowFull_ = false;
    
    consecutiveLowFPSFrames_ = 0;
    consecutiveGoodFPSFrames_ = 0;
    
    currentVersion_ = FSRVersion::FSR1;
    lastDegradationFrame_ = 0;
    lastUpgradeFrame_ = 0;
    
    LOG_INFO("AutoDegradationManager initialized");
    LOG_INFO("Degradation threshold: %.1f FPS (frames: %u)", config_.minFpsThreshold, config_.framesBeforeDegradation);
    LOG_INFO("Upgrade threshold: %.1f FPS (frames: %u)", config_.upgradeFpsThreshold, config_.framesBeforeUpgrade);
    LOG_INFO("Version range: %s - %s", 
             utils::FSRVersionToString(config_.minimumVersion),
             utils::FSRVersionToString(config_.maximumVersion));
}

void AutoDegradationManager::Update(float frameTime, FSRVersion currentVersion) {
    if (!config_.enabled || state_ == DegradationState::Locked) {
        return;
    }
    
    std::lock_guard<std::mutex> lock(mutex_);
    
    currentVersion_ = currentVersion;

    UpdateSlidingWindow(frameTime);
    
    //  FPS
    float fps = CalculateFPS();

    stats_.currentFPS = fps;
    stats_.totalFrames++;
    
    if (fps < stats_.minFPS) stats_.minFPS = fps;
    if (fps > stats_.maxFPS) stats_.maxFPS = fps;

    bool isLowFPS = fps < config_.minFpsThreshold;
    bool isGoodFPS = fps >= config_.upgradeFpsThreshold;
    
    if (isLowFPS) {
        consecutiveLowFPSFrames_++;
        consecutiveGoodFPSFrames_ = 0;
        
        if (consecutiveLowFPSFrames_ >= config_.framesBeforeDegradation) {

            if (state_ != DegradationState::Degraded && 
                state_ != DegradationState::Degrading) {
                
                uint64_t framesSinceLastSwitch = stats_.totalFrames - lastDegradationFrame_;
                
                if (framesSinceLastSwitch >= MIN_FRAMES_BETWEEN_SWITCHES) {
                    state_ = DegradationState::Degrading;
                    
                    LOG_WARNING("========================================");
                    LOG_WARNING("[WARN] Performance degradation triggered!");
                    LOG_WARNING("   Current FPS: %.1f", fps);
                    LOG_WARNING("   Threshold: %.1f FPS", config_.minFpsThreshold);
                    LOG_WARNING("   Consecutive low FPS frames: %u/%u",
                               consecutiveLowFPSFrames_, config_.framesBeforeDegradation);
                    LOG_WARNING("   Current version: %s", utils::FSRVersionToString(currentVersion_));
                    LOG_WARNING("========================================");
                } else {
                    // Too soon since last switch
                    consecutiveLowFPSFrames_ = 0;
                    LOG_DEBUG("Skipping degradation, too soon (%llu/%llu)", 
                             framesSinceLastSwitch, MIN_FRAMES_BETWEEN_SWITCHES);
                }
            }
        }
    } else if (isGoodFPS) {
        consecutiveGoodFPSFrames_++;
        consecutiveLowFPSFrames_ = 0;
        
        if (consecutiveGoodFPSFrames_ >= config_.framesBeforeUpgrade) {

            if (state_ == DegradationState::Degraded || 
                state_ == DegradationState::Upgrading) {
                
                uint64_t framesSinceLastSwitch = stats_.totalFrames - lastUpgradeFrame_;
                
                if (framesSinceLastSwitch >= MIN_FRAMES_BETWEEN_SWITCHES) {
                    state_ = DegradationState::Upgrading;
                    
                    LOG_INFO("========================================");
                    LOG_INFO("[OK] Performance upgrade triggered!");
                    LOG_INFO("    Current FPS: %.1f", fps);
                    LOG_INFO("    Upgrade threshold: %.1f FPS", config_.upgradeFpsThreshold);
                    LOG_INFO("    Good FPS frames: %u/%u", 
                            consecutiveGoodFPSFrames_, config_.framesBeforeUpgrade);
                    LOG_INFO("    Current version: %s", utils::FSRVersionToString(currentVersion_));
                    LOG_INFO("========================================");
                } else {
                    consecutiveGoodFPSFrames_ = 0;
                    LOG_DEBUG("Skipping upgrade, too soon");
                }
            }
        }
    } else {
        // Normal FPS range
        consecutiveLowFPSFrames_ = 0;
        consecutiveGoodFPSFrames_ = 0;
        
        if (state_ == DegradationState::Warning) {
            state_ = DegradationState::Normal;
        }
    }
    
    // Warning state when approaching threshold
    if (fps < config_.minFpsThreshold + 5.0f && fps >= config_.minFpsThreshold) {
        state_ = DegradationState::Warning;
    }
}

bool AutoDegradationManager::ShouldDegrade() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!config_.enabled || state_ == DegradationState::Locked) {
        return false;
    }
    
    if (state_ != DegradationState::Degrading) {
        return false;
    }

    if (currentVersion_ <= config_.minimumVersion) {
        LOG_DEBUG("Already at minimum version %s, cannot degrade",
                 utils::FSRVersionToString(currentVersion_));
        return false;
    }
    
    return true;
}

bool AutoDegradationManager::ShouldUpgrade() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (!config_.enabled || state_ == DegradationState::Locked) {
        return false;
    }
    
    if (state_ != DegradationState::Upgrading) {
        return false;
    }

    if (currentVersion_ >= config_.maximumVersion) {
        LOG_DEBUG("Already at maximum version %s, cannot upgrade",
                 utils::FSRVersionToString(currentVersion_));
        return false;
    }
    
    return true;
}

FSRVersion AutoDegradationManager::GetTargetVersion(FSRVersion currentVersion) const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (state_ == DegradationState::Degrading) {
        FSRVersion target = static_cast<FSRVersion>(static_cast<int>(currentVersion) - 1);
        
        if (target < config_.minimumVersion) {
            target = config_.minimumVersion;
        }
        
        LOG_INFO("Degradation target: %s -> %s",
                utils::FSRVersionToString(currentVersion),
                utils::FSRVersionToString(target));
        
        return target;
    }
    
    if (state_ == DegradationState::Upgrading) {
        FSRVersion target = static_cast<FSRVersion>(static_cast<int>(currentVersion) + 1);
        
        if (target > config_.maximumVersion) {
            target = config_.maximumVersion;
        }
        
        LOG_INFO("Upgrade target: %s -> %s",
                utils::FSRVersionToString(currentVersion),
                utils::FSRVersionToString(target));
        
        return target;
    }
    
    return currentVersion;
}

void AutoDegradationManager::Reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    
    state_ = DegradationState::Normal;
    consecutiveLowFPSFrames_ = 0;
    consecutiveGoodFPSFrames_ = 0;
    
    LOG_INFO("AutoDegradationManager reset");
}

void AutoDegradationManager::SetLocked(bool locked) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    if (locked) {
        state_ = DegradationState::Locked;
        LOG_INFO("Degradation locked");
    } else {
        state_ = DegradationState::Normal;
        LOG_INFO("Degradation unlocked");
    }
}

void AutoDegradationManager::SetConfig(const AutoDegradationConfig& config) {
    std::lock_guard<std::mutex> lock(mutex_);
    
    bool wasEnabled = config_.enabled;
    config_ = config;
    
    if (!wasEnabled && config.enabled) {
        LOG_INFO("AutoDegradation enabled");
    } else if (wasEnabled && !config.enabled) {
        LOG_INFO("AutoDegradation disabled");
        state_ = DegradationState::Normal;
    }
}

float AutoDegradationManager::CalculateFPS() const {
    if (!windowFull_ && windowIndex_ == 0) {
        return 60.0f;  // 
    }

    size_t count = windowFull_ ? SLIDING_WINDOW_SIZE : windowIndex_;
    if (count == 0) return 60.0f;
    
    float sum = 0.0f;
    for (size_t i = 0; i < count; i++) {
        sum += frameTimeWindow_[i];
    }
    
    float avgFrameTime = sum / static_cast<float>(count);
    
    if (avgFrameTime <= 0.0f) {
        return 60.0f;
    }
    
    return 1000.0f / avgFrameTime;  // ms -> FPS
}

void AutoDegradationManager::UpdateSlidingWindow(float frameTime) {
    frameTimeWindow_[windowIndex_] = frameTime;
    windowIndex_ = (windowIndex_ + 1) % SLIDING_WINDOW_SIZE;
    
    if (windowIndex_ == 0) {
        windowFull_ = true;
    }

    size_t count = windowFull_ ? SLIDING_WINDOW_SIZE : windowIndex_;
    if (count > 0) {
        float sum = 0.0f;
        for (size_t i = 0; i < count; i++) {
            sum += frameTimeWindow_[i];
        }
        stats_.averageFrameTime = sum / static_cast<double>(count);
    }
}

bool AutoDegradationManager::IsPerformanceTrendingDown() const {
    if (!windowFull_) return false;

    constexpr size_t HALF_WINDOW = SLIDING_WINDOW_SIZE / 2;
    
    float firstHalfSum = 0.0f;
    float secondHalfSum = 0.0f;
    
    for (size_t i = 0; i < HALF_WINDOW; i++) {
        firstHalfSum += frameTimeWindow_[i];
        secondHalfSum += frameTimeWindow_[HALF_WINDOW + i];
    }
    
    float firstHalfAvg = firstHalfSum / HALF_WINDOW;
    float secondHalfAvg = secondHalfSum / HALF_WINDOW;
    
    // Performance is trending down if second half is 20% slower
    return secondHalfAvg > firstHalfAvg * 1.2f;  // 20% threshold
}

std::string AutoDegradationManager::GetStatsString() const {
    std::lock_guard<std::mutex> lock(mutex_);
    
    std::ostringstream oss;
    
    oss << std::fixed << std::setprecision(1);
    oss << "=== AutoDegradation Stats ===\n";
    oss << "State: " << static_cast<int>(state_) << "\n";
    oss << "Current FPS: " << stats_.currentFPS << "\n";
    oss << "Average Frame Time: " << stats_.averageFrameTime << "ms\n";
    oss << "Min/Max FPS: " << stats_.minFPS << "/" << stats_.maxFPS << "\n";
    oss << "Low FPS frames: " << consecutiveLowFPSFrames_ << "\n";
    oss << "Good FPS frames: " << consecutiveGoodFPSFrames_ << "\n";
    oss << "Total frames: " << stats_.totalFrames << "\n";
    
    return oss.str();
}

} // namespace fsr
