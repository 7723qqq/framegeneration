// fsr3_state_manager_test_impl.cpp
// Lightweight standalone reimplementation of state manager validation functions
// for unit testing. Pure logic: no JNI, no Vulkan, no GL, no logging deps.
// Must be kept in sync with the production validation functions in
// fsr3_state_manager.cpp.
//
// The production versions log via LOG_ERROR/LOG_WARN macros; this test impl
// omits logging and only implements the validation logic so tests can run
// without linking against the logging infrastructure.

#include <cstdint>

namespace fsr3 {
namespace state_manager_test {

// ============================================================================
// Render Resolution Validation
// ============================================================================

bool validateRenderResolution(uint32_t width, uint32_t height) {
    if (width == 0 || height == 0) {
        return false;
    }
    if (width > 16384 || height > 16384) {
        return false;
    }
    // Odd dimensions are warned about in production but return true
    return true;
}

// ============================================================================
// Display Resolution Validation
// ============================================================================

bool validateDisplayResolution(uint32_t width, uint32_t height) {
    if (width == 0 || height == 0) {
        return false;
    }
    if (width > 7680 || height > 4320) {
        return false;
    }
    return true;
}

// ============================================================================
// Sharpness Validation
// ============================================================================

bool validateSharpness(float sharpness) {
    if (sharpness < 0.0f || sharpness > 2.0f) {
        return false;
    }
    return true;
}

// ============================================================================
// Render Scale Validation
// ============================================================================

bool validateRenderScale(float scale) {
    if (scale <= 0.0f || scale > 2.0f) {
        return false;
    }
    return true;
}

// ============================================================================
// Camera Parameters Validation
// ============================================================================

bool validateCameraParameters(float nearVal, float farVal, float fov) {
    if (nearVal < 0.0f) {
        return false;
    }
    if (farVal <= nearVal) {
        return false;
    }
    if (fov <= 0.0f || fov >= 180.0f) {
        return false;
    }
    return true;
}

// ============================================================================
// Frame Time Delta Validation
// ============================================================================

bool validateFrameTimeDelta(float delta) {
    if (delta <= 0.0f || delta > 1000.0f) {
        return false;
    }
    return true;
}

}  // namespace state_manager_test
}  // namespace fsr3