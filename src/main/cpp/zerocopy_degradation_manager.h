#pragma once

// ============================================================================
// zerocopy_degradation_manager.h
// Smart performance degradation manager for ZeroCopy FSR pipeline.
//
// Extracted from fsr3_zerocopy_impl.h to reduce header bloat.
// Adjusts sharpness based on frame timing to maintain target FPS.
// ============================================================================

#include <string>

#ifndef ZEROCOPY_LOG_INFO
#define ZEROCOPY_LOG_INFO(fmt, ...) printf("[ZeroCopy] " fmt "\n", ##__VA_ARGS__)
#endif
#ifndef ZEROCOPY_LOG_WARN
#define ZEROCOPY_LOG_WARN(fmt, ...) printf("[ZeroCopy WARN] " fmt "\n", ##__VA_ARGS__)
#endif

namespace framegen {
namespace zerocopy {

enum class PerformanceLevel {
    NORMAL = 0,
    LIGHT_DEGRADE = 1,
    MEDIUM_DEGRADE = 2,
    HEAVY_DEGRADE = 3
};

class SmartDegradationManager {
private:
    PerformanceLevel currentLevel = PerformanceLevel::NORMAL;
    int consecutiveSlowFrames = 0;
    int consecutiveFastFrames = 0;
    static constexpr int SLOW_THRESHOLD_MS = 20;
    static constexpr int FAST_THRESHOLD_MS = 15;
    static constexpr int DOWNGRADE_FRAMES = 5;
    static constexpr int UPGRADE_FRAMES = 10;
    float currentSharpness = 0.2f;
    bool degradationActive = false;
    std::string degradationReason;
public:
    static SmartDegradationManager& GetInstance() {
        static SmartDegradationManager instance;
        return instance;
    }
    void Update(double frameTimeMs);
    void Downgrade();
    void Upgrade();
    void ApplyLevel(PerformanceLevel level);
    PerformanceLevel GetCurrentLevel() const { return currentLevel; }
    float GetCurrentSharpness() const { return currentSharpness; }
    bool IsDegradationActive() const { return degradationActive; }
    const std::string& GetDegradationReason() const { return degradationReason; }
    void Reset();
};

} // namespace zerocopy
} // namespace framegen
