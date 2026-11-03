/**
 * @file fsr_utils.h
 * @brief FSR utility functions declarations
 */
#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// FSR Quality Presets
typedef enum {
    FSR_PRESET_NATIVE = 0,
    FSR_PRESET_ULTRA_QUALITY = 1,
    FSR_PRESET_QUALITY = 2,
    FSR_PRESET_BALANCED = 3,
    FSR_PRESET_PERFORMANCE = 4,
    FSR_PRESET_ULTRA_PERF = 5
} FSRQualityPreset;

// FSR Version Constants
#define FSR_VERSION_AUTO 0
#define FSR_VERSION_1_0 1
#define FSR_VERSION_2_0 2
#define FSR_VERSION_3_0 3
#define FSR_VERSION_4_0 4
#define FSR_VERSION_FSR1 1
#define FSR_VERSION_FSR2 2
#define FSR_VERSION_FSR3 3
#define FSR_VERSION_FSR4 4

typedef uint32_t FSRVersion;

// FSR Debug Configuration
typedef struct {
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
} FSRDebugConfig;

// FSR3 Result Codes
typedef enum {
    FSR3_RESULT_OK = 0,
    FSR3_RESULT_ERROR_INVALID_ARGUMENT = -1,
    FSR3_RESULT_ERROR_INVALID_POINTER = -2,
    FSR3_RESULT_ERROR_INVALID_STATE = -3,
    FSR3_RESULT_ERROR_OUT_OF_MEMORY = -4,
    FSR3_RESULT_ERROR_NOT_SUPPORTED = -5,
    FSR3_RESULT_ERROR_TIMEOUT = -6,
    FSR3_RESULT_ERROR_UNKNOWN = -99
} FSR3ResultCode;

typedef int FSR3Result;

// Error code aliases
#define FSR3_ERROR_OK FSR3_RESULT_OK
#define FSR3_ERROR_INVALID_ARGUMENT FSR3_RESULT_ERROR_INVALID_ARGUMENT
#define FSR3_ERROR_INVALID_POINTER FSR3_RESULT_ERROR_INVALID_POINTER
#define FSR3_ERROR_INVALID_STATE FSR3_RESULT_ERROR_INVALID_STATE
#define FSR3_ERROR_OUT_OF_MEMORY FSR3_RESULT_ERROR_OUT_OF_MEMORY
#define FSR3_ERROR_NOT_SUPPORTED FSR3_RESULT_ERROR_NOT_SUPPORTED
#define FSR3_ERROR_TIMEOUT FSR3_RESULT_ERROR_TIMEOUT
#define FSR3_ERROR_UNKNOWN FSR3_RESULT_ERROR_UNKNOWN
#define FSR3_OK FSR3_RESULT_OK

// FSR3 Init Parameters
typedef struct {
    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t displayWidth;
    uint32_t displayHeight;
    uint32_t outputWidth;
    uint32_t outputHeight;
    float sharpness;
    uint32_t enableFrameGeneration;
    uint32_t enableAutoExposure;
    uint32_t enableReactiveMask;
    uint32_t enableTransparencyAndComposition;
    uint32_t qualityMode;
    uint32_t fsrVersion;
} FSR3InitParams;

// FSR3 Dispatch Parameters
typedef struct {
    uint32_t frameIndex;
    float deltaTime;
    float sharpness;
    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t displayWidth;
    uint32_t displayHeight;
    uint32_t enableAutoExposure;
    uint32_t enableReactiveMask;
    uint32_t enableTransparencyAndComposition;
    void* colorTexture;
    void* outputTexture;
    void* depthTexture;
    void* motionVectors;
    void* reactiveMask;
    void* transparencyAndComposition;
} FSR3DispatchParams;

// FSR Hardware Capabilities
typedef struct {
    const char* gpuName;
    uint32_t gpuVendor;
    uint32_t gpuDeviceId;
    uint32_t driverVersion;
    uint32_t vulkanVersion;
    uint64_t vramSize;  // in MB
    uint32_t hasVulkan;
    uint32_t hasVulkan13;
    uint32_t hasSubgroupOps;
    uint32_t hasFP16;
    uint32_t hasFP64;
    uint32_t hasInt8;
    uint32_t hasInt16;
    uint32_t hasInt64;
    uint32_t hasMotionVectors;
    uint32_t hasDepthBuffer;
    uint32_t hasTensorCores;
    uint32_t hasMatrixCores;
    uint32_t hasDLSS;
    uint32_t hasXMX;
    uint32_t performanceLevel;  // 0=low, 1=medium, 2=high, 3=ultra
    uint32_t recommendedVersion;
    FSRQualityPreset recommendedPreset;
    uint32_t supportsShaderFloat16;
    uint32_t supportsShaderInt8;
    uint32_t supportsRayTracing;
    uint32_t supportsMeshShader;
    uint32_t supportsSynchronization2;
    uint32_t supportsDynamicRendering;
    uint32_t supportsScalarBlockLayout;
} FSRHardwareCaps;

// FSR Performance Statistics
typedef struct {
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
} FSRPerformanceStats;

uint32_t fsr_align(uint32_t value, uint32_t alignment);
float fsr_clamp(float value, float min_val, float max_val);

// FSR Utility Functions
float FSR_GetRenderScale(FSRQualityPreset preset);
void FSR_CalculateRenderResolution(
    uint32_t displayWidth, uint32_t displayHeight,
    FSRQualityPreset preset,
    uint32_t* outRenderWidth, uint32_t* outRenderHeight);
FSR3Result FSR_DetectHardwareCaps(void* device, FSRHardwareCaps* outCaps);
int FSR_RecommendVersion(const FSRHardwareCaps* caps, float targetFPS);
FSRQualityPreset FSR_RecommendPreset(const FSRHardwareCaps* caps, float targetFPS);
void FSR_InitPerformanceStats(FSRPerformanceStats* outStats);
void FSR_UpdatePerformanceStats(FSRPerformanceStats* stats, float frameTime);
void FSR_PrintPerformanceStats(const FSRPerformanceStats* stats);
const char* FSR_GetVersionString(FSRVersion version);
const char* FSR_GetPresetString(FSRQualityPreset preset);
void FSR_InitDebugConfig(FSRDebugConfig* config);
FSR3Result FSR_ValidateParams(const FSR3InitParams* params);
FSR3Result FSR_ValidateDispatchParams(const FSR3DispatchParams* params);

#ifdef __cplusplus
}
#endif
