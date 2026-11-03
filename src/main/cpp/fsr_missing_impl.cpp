// fsr_missing_impl.cpp - Utility functions not yet moved to their own files
// All class method implementations have been moved to their respective .cpp files:
//   AutoDegradationManager -> fsr_auto_degradation.cpp
//   VulkanBackendFactory   -> vulkan_backend_factory.cpp
//   FramePredictor         -> frame_prediction.cpp
//   MatrixCaptureManager   -> matrix_capture.cpp
//   RenderTargetManager    -> render_target_manager.cpp
//   DynamicDescriptorPoolManager -> dynamic_descriptor_pool.cpp
//   VersionSwitchManager   -> fsr_version_switch_manager.cpp

#include "fsr3_logging.h"

#include <cstdint>

static constexpr int32_t MIN_RESOLUTION = 64;
static constexpr int32_t MAX_RESOLUTION = 8192;

enum class FSR3InitError : int32_t {
    OK = 0,
    INVALID_RENDER_WIDTH = 1,
    INVALID_RENDER_HEIGHT = 2,
    INVALID_DISPLAY_WIDTH = 3,
    INVALID_DISPLAY_HEIGHT = 4,
    RENDER_GREATER_THAN_DISPLAY = 5,
    RESOLUTION_MISMATCH = 6,
    INITIALIZATION_FAILED = 7,
    JNI_ERROR = 8
};

static bool validateResolution(int32_t value, const char* name) {
    if (value < MIN_RESOLUTION) {
        LOG_ERROR("[FSR3] Invalid %s %d (minimum: %d)", name, value, MIN_RESOLUTION);
        return false;
    }
    if (value > MAX_RESOLUTION) {
        LOG_ERROR("[FSR3] Invalid %s %d (maximum: %d)", name, value, MAX_RESOLUTION);
        return false;
    }
    return true;
}

static bool validateScalingRatio(int32_t renderW, int32_t renderH,
                                 int32_t displayW, int32_t displayH) {
    if (renderW > displayW || renderH > displayH) {
        LOG_ERROR("[FSR3] Render resolution (%dx%d) cannot exceed display resolution (%dx%d)",
                  renderW, renderH, displayW, displayH);
        return false;
    }

    float scaleX = static_cast<float>(renderW) / static_cast<float>(displayW);
    float scaleY = static_cast<float>(renderH) / static_cast<float>(displayH);

    if (scaleX < 0.25f || scaleX > 1.0f || scaleY < 0.25f || scaleY > 1.0f) {
        LOG_WARN("[FSR3] Unusual scaling ratio %.2fx%.2f (expected 0.25-1.0)", scaleX, scaleY);
    }

    return true;
}
