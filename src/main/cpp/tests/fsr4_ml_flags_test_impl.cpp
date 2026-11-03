// fsr4_ml_flags_test_impl.cpp
// Lightweight standalone reimplementation of FSR4 ML flag macros, enums,
// and utility functions for unit testing. Pure logic: no JNI, no Vulkan,
// no GL runtime deps.
// Must be kept in sync with the production definitions in fsr4_ml.h.

#include <cstdint>

namespace fsr4 {
namespace ml_test {

// ============================================================================
// Version constants
// ============================================================================

static constexpr int VERSION_MAJOR = 4;
static constexpr int VERSION_MINOR = 1;
static constexpr int VERSION_PATCH = 0;

int getVersionMajor() { return VERSION_MAJOR; }
int getVersionMinor() { return VERSION_MINOR; }
int getVersionPatch() { return VERSION_PATCH; }

uint32_t getVersionPacked() {
    return (static_cast<uint32_t>(VERSION_MAJOR) << 16)
         | (static_cast<uint32_t>(VERSION_MINOR) << 8)
         | static_cast<uint32_t>(VERSION_PATCH);
}

// ============================================================================
// Flag macros
// ============================================================================

static constexpr uint32_t FSR4_FLAG_ENABLE_EDGE_ENHANCEMENT = 1U << 0;
static constexpr uint32_t FSR4_FLAG_ENABLE_COLOR_CORRECTION = 1U << 1;
static constexpr uint32_t FSR4_FLAG_HDR                     = 1U << 2;
static constexpr uint32_t FSR4_FLAG_DEPTH_INVERTED          = 1U << 3;

uint32_t flagEnableEdgeEnhancement() { return FSR4_FLAG_ENABLE_EDGE_ENHANCEMENT; }
uint32_t flagEnableColorCorrection() { return FSR4_FLAG_ENABLE_COLOR_CORRECTION; }
uint32_t flagHdr()                   { return FSR4_FLAG_HDR; }
uint32_t flagDepthInverted()         { return FSR4_FLAG_DEPTH_INVERTED; }

// ============================================================================
// Sharpness bounds
// ============================================================================

static constexpr float FSR4_MAX_SHARPNESS = 2.0f;
static constexpr float FSR4_MIN_SHARPNESS = 0.0f;

float getMaxSharpness() { return FSR4_MAX_SHARPNESS; }
float getMinSharpness() { return FSR4_MIN_SHARPNESS; }

// ============================================================================
// QualityMode enum
// ============================================================================

enum class QualityMode {
    UltraPerformance = 0,
    Performance = 1,
    Balanced = 2,
    Quality = 3,
    UltraQuality = 4,
    Native = 5
};

int getQualityModeCount() { return 6; }

float qualityModeToScale(QualityMode mode) {
    switch (mode) {
        case QualityMode::UltraPerformance: return 0.50f;
        case QualityMode::Performance:      return 0.59f;
        case QualityMode::Balanced:         return 0.67f;
        case QualityMode::Quality:          return 0.77f;
        case QualityMode::UltraQuality:     return 0.89f;
        case QualityMode::Native:           return 1.00f;
        default:                            return 1.00f;
    }
}

// ============================================================================
// PrecisionMode enum
// ============================================================================

enum class PrecisionMode {
    FP32 = 0,
    FP16 = 1,
    INT8 = 2,
    INT4 = 3
};

int getPrecisionModeCount() { return 4; }

// ============================================================================
// NetworkType enum
// ============================================================================

enum class NetworkType {
    UpsampleOnly = 0,
    WithDenoise = 1,
    WithEdge = 2,
    Full = 3,
    Conv = 4
};

int getNetworkTypeCount() { return 5; }

// ============================================================================
// ErrorCode enum
// ============================================================================

enum class ErrorCode {
    Ok = 0,
    InvalidArgument = -1,
    OutOfMemory = -2,
    DeviceLost = -3,
    ModelNotLoaded = -4,
    InferenceFailed = -5,
    Unsupported = -6,
    NotInitialized = -7,
    Io = -8,
    Cuda = -9,
    Vulkan = -10,
    FileNotFound = -11,
    InvalidModel = -12,
    NetworkError = -13,
    VulkanError = -14,
    FileWriteError = -15
};

const char* errorToString(ErrorCode error) {
    switch (error) {
        case ErrorCode::Ok:               return "FSR4_OK";
        case ErrorCode::InvalidArgument:  return "FSR4_ERROR_INVALID_ARGUMENT";
        case ErrorCode::OutOfMemory:      return "FSR4_ERROR_OUT_OF_MEMORY";
        case ErrorCode::DeviceLost:       return "FSR4_ERROR_DEVICE_LOST";
        case ErrorCode::ModelNotLoaded:   return "FSR4_ERROR_MODEL_NOT_LOADED";
        case ErrorCode::InferenceFailed:  return "FSR4_ERROR_INFERENCE_FAILED";
        case ErrorCode::Unsupported:      return "FSR4_ERROR_UNSUPPORTED";
        case ErrorCode::NotInitialized:   return "FSR4_ERROR_NOT_INITIALIZED";
        case ErrorCode::Io:               return "FSR4_ERROR_IO";
        case ErrorCode::Cuda:             return "FSR4_ERROR_CUDA";
        case ErrorCode::Vulkan:           return "FSR4_ERROR_VULKAN";
        case ErrorCode::FileNotFound:     return "FSR4_ERROR_FILE_NOT_FOUND";
        case ErrorCode::InvalidModel:     return "FSR4_ERROR_INVALID_MODEL";
        case ErrorCode::NetworkError:     return "FSR4_ERROR_NETWORK_ERROR";
        case ErrorCode::VulkanError:      return "FSR4_ERROR_VULKAN_ERROR";
        case ErrorCode::FileWriteError:   return "FSR4_ERROR_FILE_WRITE_ERROR";
        default:                          return "FSR4_ERROR_UNKNOWN";
    }
}

}  // namespace ml_test
}  // namespace fsr4