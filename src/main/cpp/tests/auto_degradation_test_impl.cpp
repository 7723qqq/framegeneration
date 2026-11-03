// auto_degradation_test_impl.cpp
// Lightweight standalone reimplementation of AutoDegradationManager functions
// for testing. Pure logic: no Vulkan, no GL, no JNI runtime deps.
// Must be kept in sync with the production AutoDegradationManager functions
// in fsr_auto_degradation.cpp.

#include <cmath>
#include <cstddef>

namespace fsr {
namespace auto_degradation_test {

// Type definitions duplicated from auto_degradation_test.cpp (identical
// definitions across TUs are ODR-safe for types with no emitted symbols).
// The impl TU previously referenced these types without defining them,
// so this translation unit never compiled.
enum class DegradationState {
    Normal,
    Warning,
    Degrading,
    Upgrading,
    Degraded,
    Locked
};

enum class FSRVersion {
    FSR1 = 1,
    FSR2 = 2,
    FSR2_2 = 3,
    FSR2_3 = 4,
    FSR3 = 5,
    FSR3_1 = 6,
    FSR3_1_5 = 7,
    FSR4 = 8,
    FSR4_1 = 9,
    RSR = 10,
    DirectSR = 11
};

// ============================================================================
// FPS Calculation — matches production AutoDegradationManager::CalculateFPS
// ============================================================================

float calculateFPS(const float* frameTimeWindow, size_t windowIndex, bool windowFull, size_t windowSize) {
    if (!windowFull && windowIndex == 0) {
        return 60.0f;
    }

    size_t count = windowFull ? windowSize : windowIndex;
    if (count == 0) return 60.0f;

    float sum = 0.0f;
    for (size_t i = 0; i < count; ++i) {
        sum += frameTimeWindow[i];
    }

    float avgFrameTime = sum / static_cast<float>(count);

    if (avgFrameTime <= 0.0f) {
        return 60.0f;
    }

    return 1000.0f / avgFrameTime;
}

// ============================================================================
// Sliding Window Update — matches production AutoDegradationManager::UpdateSlidingWindow
// ============================================================================

void updateSlidingWindow(float* frameTimeWindow, size_t& windowIndex, bool& windowFull, size_t windowSize, float frameTime) {
    frameTimeWindow[windowIndex] = frameTime;
    windowIndex = (windowIndex + 1) % windowSize;

    if (windowIndex == 0) {
        windowFull = true;
    }
}

// ============================================================================
// Should Degrade — matches production AutoDegradationManager::ShouldDegrade
// ============================================================================

bool shouldDegrade(bool configEnabled, DegradationState state, FSRVersion currentVersion, FSRVersion minimumVersion) {
    if (!configEnabled || state == DegradationState::Locked) {
        return false;
    }

    if (state != DegradationState::Degrading) {
        return false;
    }

    if (currentVersion <= minimumVersion) {
        return false;
    }

    return true;
}

// ============================================================================
// Should Upgrade — matches production AutoDegradationManager::ShouldUpgrade
// ============================================================================

bool shouldUpgrade(bool configEnabled, DegradationState state, FSRVersion currentVersion, FSRVersion maximumVersion) {
    if (!configEnabled || state == DegradationState::Locked) {
        return false;
    }

    if (state != DegradationState::Upgrading) {
        return false;
    }

    if (currentVersion >= maximumVersion) {
        return false;
    }

    return true;
}

// ============================================================================
// Get Target Version — matches production AutoDegradationManager::GetTargetVersion
// ============================================================================

FSRVersion getTargetVersion(DegradationState state, FSRVersion currentVersion, FSRVersion minimumVersion, FSRVersion maximumVersion) {
    if (state == DegradationState::Degrading) {
        int target = static_cast<int>(currentVersion) - 1;
        if (target < static_cast<int>(minimumVersion)) {
            target = static_cast<int>(minimumVersion);
        }
        return static_cast<FSRVersion>(target);
    }

    if (state == DegradationState::Upgrading) {
        int target = static_cast<int>(currentVersion) + 1;
        if (target > static_cast<int>(maximumVersion)) {
            target = static_cast<int>(maximumVersion);
        }
        return static_cast<FSRVersion>(target);
    }

    return currentVersion;
}

// ============================================================================
// Performance Trend Detection — matches production AutoDegradationManager::IsPerformanceTrendingDown
// ============================================================================

bool isPerformanceTrendingDown(const float* frameTimeWindow, bool windowFull, size_t windowSize) {
    if (!windowFull) return false;

    size_t halfWindow = windowSize / 2;

    float firstHalfSum = 0.0f;
    float secondHalfSum = 0.0f;

    for (size_t i = 0; i < halfWindow; ++i) {
        firstHalfSum += frameTimeWindow[i];
        secondHalfSum += frameTimeWindow[halfWindow + i];
    }

    float firstHalfAvg = firstHalfSum / static_cast<float>(halfWindow);
    float secondHalfAvg = secondHalfSum / static_cast<float>(halfWindow);

    // 20% threshold
    return secondHalfAvg > firstHalfAvg * 1.2f;
}

// ============================================================================
// Average Frame Time — matches production logic in UpdateSlidingWindow
// ============================================================================

// Returns float to match the declaration in auto_degradation_test.cpp
// (was double, causing an unresolved-external link error).
float calculateAverageFrameTime(const float* frameTimeWindow, size_t windowIndex, bool windowFull, size_t windowSize) {
    size_t count = windowFull ? windowSize : windowIndex;
    if (count == 0) return 0.0f;

    float sum = 0.0f;
    for (size_t i = 0; i < count; ++i) {
        sum += frameTimeWindow[i];
    }

    return sum / static_cast<float>(count);
}

// ============================================================================
// Warning Range Detection — matches production logic in Update()
// ============================================================================

bool isWithinWarningRange(float fps, float minFpsThreshold) {
    // Warning band is (minFpsThreshold, minFpsThreshold + buffer): exactly at
    // the threshold is NOT a warning (matches FpsAtThresholdNotWarning).
    float warningBuffer = 5.0f;
    return fps > minFpsThreshold && fps < minFpsThreshold + warningBuffer;
}

}  // namespace auto_degradation_test
}  // namespace fsr