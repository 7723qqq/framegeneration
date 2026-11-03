// missing_impl_validation_test_impl.cpp
// Lightweight standalone reimplementation of resolution validation and
// scaling ratio functions for testing. Pure logic: no Vulkan, no GL,
// no JNI runtime deps.
// Must be kept in sync with the production functions in fsr_missing_impl.cpp.

#include <cstdint>
#include <algorithm>

namespace fsr {
namespace validation_test {

static constexpr int32_t MIN_RESOLUTION = 64;
static constexpr int32_t MAX_RESOLUTION = 8192;

// ============================================================================
// Resolution Validation — matches production validateResolution
// ============================================================================

bool validateResolution(int32_t value) {
    if (value < MIN_RESOLUTION) {
        return false;
    }
    if (value > MAX_RESOLUTION) {
        return false;
    }
    return true;
}

// ============================================================================
// Scaling Ratio Validation — matches production validateScalingRatio
// ============================================================================

bool validateScalingRatio(int32_t renderW, int32_t renderH,
                          int32_t displayW, int32_t displayH) {
    // Basic dimension validation
    if (renderW <= 0 || renderH <= 0 || displayW <= 0 || displayH <= 0) {
        return false;
    }

    // Render cannot exceed display
    if (renderW > displayW || renderH > displayH) {
        return false;
    }

    // Check scaling ratio is within reasonable bounds [0.25, 1.0]
    float scaleX = static_cast<float>(renderW) / static_cast<float>(displayW);
    float scaleY = static_cast<float>(renderH) / static_cast<float>(displayH);

    if (scaleX < 0.25f || scaleX > 1.0f || scaleY < 0.25f || scaleY > 1.0f) {
        return false;
    }

    return true;
}

}  // namespace validation_test
}  // namespace fsr