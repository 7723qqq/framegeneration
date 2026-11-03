// fsr_utils_test_impl.cpp
// Lightweight standalone reimplementation of FSR utility functions for unit
// testing. Pure logic: no JNI, no Vulkan, no GL runtime deps.
// Must be kept in sync with the production functions in fsr_utils.cpp.

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace fsr_utils_test {

// ============================================================================
// Type definitions (mirrors fsr_utils.h)
// ============================================================================

enum FSRQualityPreset {
    FSR_PRESET_NATIVE = 0,
    FSR_PRESET_ULTRA_QUALITY = 1,
    FSR_PRESET_QUALITY = 2,
    FSR_PRESET_BALANCED = 3,
    FSR_PRESET_PERFORMANCE = 4,
    FSR_PRESET_ULTRA_PERF = 5
};

#define FSR_VERSION_AUTO 0
#define FSR_VERSION_FSR1 1
#define FSR_VERSION_FSR2 2
#define FSR_VERSION_FSR3 3
#define FSR_VERSION_FSR4 4
typedef uint32_t FSRVersion;

struct FSRPerformanceStats {
    float currentFPS;
    float averageFPS;
    float minFPS;
    float maxFPS;
    float currentFrameTime;
    float averageFrameTime;
    float minFrameTime;
    float maxFrameTime;
    float fsrExecutionTime;
    float upsampleTime;
    float frameGenTime;
    float gpuUtilization;
    float vramUsage;
    uint32_t frameCount;
    uint32_t droppedFrames;
    uint32_t totalFrames;
    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t displayWidth;
    uint32_t displayHeight;
    FSRQualityPreset currentPreset;
    float renderScale;
    float sharpness;
    uint32_t currentVersion;
};

struct FSRDebugConfig {
    uint32_t enableDebugMode;
    uint32_t enableValidation;
    uint32_t enableGpuMarkers;
    uint32_t enableTiming;
    uint32_t visualizeMotionVectors;
    uint32_t visualizeDepth;
    uint32_t visualizeReactiveMask;
    uint32_t visualizeJitter;
    uint32_t logLevel;
    uint32_t logToFile;
    const char* logFilePath;
};

// ============================================================================
// FSR_GetRenderScale -- Quality Preset → Render Scale (identical to
// fsr_utils.cpp:13-28)
// ============================================================================

float FSR_GetRenderScale(FSRQualityPreset preset) {
    switch (preset) {
        case FSR_PRESET_NATIVE:
            return 1.0f;
        case FSR_PRESET_QUALITY:
            return 0.67f;
        case FSR_PRESET_BALANCED:
            return 0.59f;
        case FSR_PRESET_PERFORMANCE:
            return 0.50f;
        case FSR_PRESET_ULTRA_PERF:
            return 0.33f;
        default:
            return 0.67f;
    }
}

// ============================================================================
// FSR_GetVersionString -- Version → String (identical to fsr_utils.cpp:422-431)
// ============================================================================

const char* FSR_GetVersionString(FSRVersion version) {
    switch (version) {
        case FSR_VERSION_AUTO: return "Auto";
        case FSR_VERSION_FSR1: return "FSR 1";
        case FSR_VERSION_FSR2: return "FSR 2";
        case FSR_VERSION_FSR3: return "FSR 3";
        case FSR_VERSION_FSR4: return "FSR 4";
        default: return "Unknown";
    }
}

// ============================================================================
// FSR_GetPresetString -- Preset → String (identical to fsr_utils.cpp:433-442)
// ============================================================================

const char* FSR_GetPresetString(FSRQualityPreset preset) {
    switch (preset) {
        case FSR_PRESET_NATIVE: return "Native";
        case FSR_PRESET_QUALITY: return "Quality";
        case FSR_PRESET_BALANCED: return "Balanced";
        case FSR_PRESET_PERFORMANCE: return "Performance";
        case FSR_PRESET_ULTRA_PERF: return "Ultra Performance";
        default: return "Unknown";
    }
}

// ============================================================================
// FSR_FormatFileSize -- Byte Size to Human-Readable String (identical to
// fsr_utils.cpp:444-457)
// ============================================================================

void FSR_FormatFileSize(uint64_t sizeBytes, char* outBuffer, uint32_t bufferSize) {
    if (!outBuffer || bufferSize == 0) return;

    const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    int unitIndex = 0;
    double size = (double)sizeBytes;

    while (size >= 1024.0 && unitIndex < 4) {
        size /= 1024.0;
        unitIndex++;
    }

    snprintf(outBuffer, bufferSize, "%.2f %s", size, units[unitIndex]);
}

// ============================================================================
// FSR_FormatTime -- Milliseconds to Human-Readable String (identical to
// fsr_utils.cpp:459-468)
// ============================================================================

void FSR_FormatTime(float milliseconds, char* outBuffer, uint32_t bufferSize) {
    if (!outBuffer || bufferSize == 0) return;

    if (milliseconds < 1.0f) {
        snprintf(outBuffer, bufferSize, "%.3f ms", milliseconds);
    } else if (milliseconds < 1000.0f) {
        snprintf(outBuffer, bufferSize, "%.2f ms", milliseconds);
    } else {
        snprintf(outBuffer, bufferSize, "%.2f s", milliseconds / 1000.0f);
    }
}

// ============================================================================
// FSR_InitPerformanceStats -- Statistics Struct Initialization (identical to
// fsr_utils.cpp:224-250)
// ============================================================================

void FSR_InitPerformanceStats(FSRPerformanceStats* outStats) {
    if (!outStats) return;

    memset(outStats, 0, sizeof(FSRPerformanceStats));

    outStats->currentFPS = 0.0f;
    outStats->averageFPS = 0.0f;
    outStats->minFPS = 999.0f;
    outStats->maxFPS = 0.0f;
    outStats->frameCount = 0;

    outStats->currentFrameTime = 0.0f;
    outStats->averageFrameTime = 0.0f;
    outStats->minFrameTime = 999.0f;
    outStats->maxFrameTime = 0.0f;

    outStats->fsrExecutionTime = 0.0f;
    outStats->upsampleTime = 0.0f;
    outStats->frameGenTime = 0.0f;

    outStats->gpuUtilization = 0.0f;
    outStats->vramUsage = 0.0f;

    outStats->currentVersion = FSR_VERSION_AUTO;
    outStats->currentPreset = FSR_PRESET_QUALITY;
    outStats->renderScale = 1.0f;
}

// ============================================================================
// FSR_InitDebugConfig -- Debug Configuration Struct Initialization (identical
// to fsr_utils.cpp:317-335)
// ============================================================================

void FSR_InitDebugConfig(FSRDebugConfig* config) {
    if (!config) return;

    memset(config, 0, sizeof(FSRDebugConfig));

    config->enableDebugMode = false;
    config->enableValidation = true;
    config->enableGpuMarkers = false;
    config->enableTiming = true;

    config->visualizeMotionVectors = false;
    config->visualizeDepth = false;
    config->visualizeReactiveMask = false;
    config->visualizeJitter = false;

    config->logLevel = 3;
    config->logToFile = false;
    config->logFilePath = nullptr;
}

}  // namespace fsr_utils_test