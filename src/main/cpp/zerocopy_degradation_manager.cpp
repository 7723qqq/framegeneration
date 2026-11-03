// ============================================================================
// zerocopy_degradation_manager.cpp
// Implementation of SmartDegradationManager — extracted from fsr3_zerocopy_impl.h
// ============================================================================

#include "zerocopy_degradation_manager.h"

namespace framegen {
namespace zerocopy {

void SmartDegradationManager::Update(double frameTimeMs) {
    if (frameTimeMs > SLOW_THRESHOLD_MS) {
        consecutiveSlowFrames++;
        consecutiveFastFrames = 0;
        if (consecutiveSlowFrames >= DOWNGRADE_FRAMES) {
            Downgrade();
            consecutiveSlowFrames = 0;
        }
    } else if (frameTimeMs < FAST_THRESHOLD_MS) {
        consecutiveFastFrames++;
        consecutiveSlowFrames = 0;
        if (consecutiveFastFrames >= UPGRADE_FRAMES) {
            Upgrade();
            consecutiveFastFrames = 0;
        }
    } else {
        consecutiveSlowFrames = 0;
        consecutiveFastFrames = 0;
    }
}

void SmartDegradationManager::Downgrade() {
    if (currentLevel == PerformanceLevel::HEAVY_DEGRADE) {
        return;
    }
    currentLevel = static_cast<PerformanceLevel>(static_cast<int>(currentLevel) + 1);
    ApplyLevel(currentLevel);
    degradationActive = true;
    degradationReason = "Frame time exceeds threshold";
    ZEROCOPY_LOG_WARN("Performance degradation: level %d, sharpness %.2f",
                      static_cast<int>(currentLevel), currentSharpness);
}

void SmartDegradationManager::Upgrade() {
    if (currentLevel == PerformanceLevel::NORMAL) {
        return;
    }
    currentLevel = static_cast<PerformanceLevel>(static_cast<int>(currentLevel) - 1);
    ApplyLevel(currentLevel);
    if (currentLevel == PerformanceLevel::NORMAL) {
        degradationActive = false;
        degradationReason = "";
    }
    ZEROCOPY_LOG_INFO("Performance restored: level %d, sharpness %.2f",
                      static_cast<int>(currentLevel), currentSharpness);
}

void SmartDegradationManager::ApplyLevel(PerformanceLevel level) {
    switch (level) {
        case PerformanceLevel::NORMAL:
            currentSharpness = 0.2f;
            break;
        case PerformanceLevel::LIGHT_DEGRADE:
            currentSharpness = 0.15f;
            break;
        case PerformanceLevel::MEDIUM_DEGRADE:
            currentSharpness = 0.1f;
            break;
        case PerformanceLevel::HEAVY_DEGRADE:
            currentSharpness = 0.05f;
            break;
    }
}

void SmartDegradationManager::Reset() {
    currentLevel = PerformanceLevel::NORMAL;
    consecutiveSlowFrames = 0;
    consecutiveFastFrames = 0;
    currentSharpness = 0.2f;
    degradationActive = false;
    degradationReason = "";
}

} // namespace zerocopy
} // namespace framegen
