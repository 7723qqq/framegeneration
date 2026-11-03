// fsr4_flags_test_impl.cpp
// Lightweight standalone reimplementation of FSR4 Flags enum and operators
// for unit testing. Pure logic: no JNI, no Vulkan, no GL runtime deps.
// Must be kept in sync with the production Flags enum and operators
// in fsr4/fsr4_context.h.

#include <cstdint>

namespace fsr4 {
namespace flags_test {

// ============================================================================
// Flags enum (standalone copy for testing)
// ============================================================================

enum class Flags : uint32_t {
    None = 0,
    HighDynamicRange = 1 << 0,
    DisplayResolutionMotionVectors = 1 << 1,
    MotionVectorsJitterCancellation = 1 << 2,
    DepthInverted = 1 << 3,
    DepthInfinite = 1 << 4,
    AutoExposure = 1 << 5,
    DynamicResolution = 1 << 6,
    DebugChecking = 1 << 7,
    NonLinearColorspace = 1 << 8,
    DebugVisualization = 1 << 9,
    EdgeEnhancement = 1 << 10,
    ColorCorrection = 1 << 11
};

Flags operator|(Flags a, Flags b) {
    return static_cast<Flags>(static_cast<uint32_t>(a) | static_cast<uint32_t>(b));
}

Flags operator&(Flags a, Flags b) {
    return static_cast<Flags>(static_cast<uint32_t>(a) & static_cast<uint32_t>(b));
}

bool hasFlag(Flags value, Flags flag) {
    return (static_cast<uint32_t>(value) & static_cast<uint32_t>(flag)) != 0;
}

// ============================================================================
// QualityMode enum (standalone copy for testing)
// ============================================================================

enum class QualityMode {
    NativeAA = 0,
    Quality = 1,
    Balanced = 2,
    Performance = 3,
    UltraPerformance = 4
};

float getUpscaleRatio(QualityMode mode) {
    switch (mode) {
        case QualityMode::NativeAA:       return 1.0f;
        case QualityMode::Quality:        return 1.5f;
        case QualityMode::Balanced:       return 1.7f;
        case QualityMode::Performance:    return 2.0f;
        case QualityMode::UltraPerformance: return 3.0f;
        default:                          return 1.0f;
    }
}

int getUpscaleRatioCount() {
    return 5;
}

}  // namespace flags_test
}  // namespace fsr4