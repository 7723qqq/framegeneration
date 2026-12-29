#ifndef FSR4_ML_H
#define FSR4_ML_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FSR4_VERSION_MAJOR 4
#define FSR4_VERSION_MINOR 1
#define FSR4_VERSION_PATCH 0
#define FSR4_VERSION ((FSR4_VERSION_MAJOR << 16) | (FSR4_VERSION_MINOR << 8) | FSR4_VERSION_PATCH)

#define FSR4_FLAG_ENABLE_EDGE_ENHANCEMENT    (1<<0)
#define FSR4_FLAG_ENABLE_COLOR_CORRECTION    (1<<1)
#define FSR4_FLAG_HDR                        (1<<2)
#define FSR4_FLAG_DEPTH_INVERTED             (1<<3)

#define FSR4_MAX_SHARPNESS 2.0f
#define FSR4_MIN_SHARPNESS 0.0f

#define FSR4_MODEL_PATH_MAX 256
#define FSR4_MODEL_NAME_MAX 128

typedef enum FSR4QualityMode {
    FSR4_QUALITY_ULTRA_PERFORMANCE = 0,
    FSR4_QUALITY_PERFORMANCE       = 1,
    FSR4_QUALITY_BALANCED          = 2,
    FSR4_QUALITY_QUALITY           = 3,
    FSR4_QUALITY_ULTRA_QUALITY     = 4,
    FSR4_QUALITY_NATIVE            = 5,
    FSR4_QUALITY_COUNT
} FSR4QualityMode;

typedef enum FSR4PrecisionMode {
    FSR4_PRECISION_FP32 = 0,
    FSR4_PRECISION_FP16 = 1,
    FSR4_PRECISION_INT8 = 2,
    FSR4_PRECISION_INT4 = 3,
    FSR4_PRECISION_COUNT
} FSR4PrecisionMode;

typedef enum FSR4NetworkType {
    FSR4_NETWORK_UPSAMPLE_ONLY = 0,
    FSR4_NETWORK_WITH_DENOISE  = 1,
    FSR4_NETWORK_WITH_EDGE     = 2,
    FSR4_NETWORK_FULL          = 3,
    FSR4_NETWORK_CONV          = 4,
    FSR4_NETWORK_COUNT
} FSR4NetworkType;

typedef enum FSR4ErrorCode {
    FSR4_OK                     = 0,
    FSR4_ERROR_INVALID_ARGUMENT = -1,
    FSR4_ERROR_OUT_OF_MEMORY    = -2,
    FSR4_ERROR_DEVICE_LOST      = -3,
    FSR4_ERROR_MODEL_NOT_LOADED = -4,
    FSR4_ERROR_INFERENCE_FAILED = -5,
    FSR4_ERROR_UNSUPPORTED      = -6,
    FSR4_ERROR_NOT_INITIALIZED  = -7,
    FSR4_ERROR_IO               = -8,
    FSR4_ERROR_CUDA             = -9,
    FSR4_ERROR_VULKAN           = -10,
    FSR4_ERROR_FILE_NOT_FOUND   = -11,
    FSR4_ERROR_INVALID_MODEL    = -12,
    FSR4_ERROR_NETWORK_ERROR    = -13,
    FSR4_ERROR_VULKAN_ERROR     = -14,
    FSR4_ERROR_FILE_WRITE_ERROR = -15,
    FSR4_ERROR_COUNT
} FSR4ErrorCode;

typedef struct FSR4InitParams {
    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t outputWidth;
    uint32_t outputHeight;
    float sharpness;
    FSR4QualityMode qualityMode;
    FSR4PrecisionMode precisionMode;
    FSR4NetworkType networkType;
    void* device;
    void* deviceContext;
    const char* modelPath;
    const char* modelName;
    int enableTensorCores;
    int enableAsyncInfer;
    int enableCache;
    uint32_t maxBatchSize;
    uint32_t reserved[16];
} FSR4InitParams;

typedef struct FSR4DispatchParams {
    void* colorTexture;
    void* depthTexture;
    void* motionTexture;
    void* exposureTexture;
    void* reactiveMaskTexture;
    void* transparencyMaskTexture;
    void* outputTexture;
    void* commandBuffer;
    float jitterX;
    float jitterY;
    float motionVectorScaleX;
    float motionVectorScaleY;
    uint64_t frameIndex;
    float deltaTime;
    float exposureValue;
    float preExposure;
    int reset;
    float cameraNear;
    float cameraFar;
    float cameraFovVerticalRadians;
    float viewSpaceToMetersFactor;
    float cameraPosition[3];
    float cameraUp[3];
    float cameraRight[3];
    float cameraForward[3];
    uint32_t flags;
    uint32_t reserved[16];
} FSR4DispatchParams;

typedef struct FSR4Stats {
    uint64_t totalFrames;
    uint64_t inferenceCount;
    float averageInferenceTime;
    float averageQualityScore;
    float averagePSNR;
    float averageSSIM;
    float minInferenceTime;
    float maxInferenceTime;
    float stdDevInferenceTime;
    uint32_t memoryUsageMB;
    uint32_t cacheHits;
    uint32_t cacheMisses;
    uint32_t reserved[16];
} FSR4Stats;

typedef struct FSR4DeviceCapabilities {
    const char* deviceName;
    const char* driverVersion;
    int supportsTensorCores;
    int supportsMatrixCores;
    int supportsFP16;
    int supportsINT8;
    int supportsINT4;
    uint64_t totalVRAM;
    uint64_t freeVRAM;
    uint32_t computeUnits;
    float peakFP32Perf;
    float peakFP16Perf;
    float peakINT8Perf;
    uint32_t maxTextureSize;
    uint32_t maxWorkGroupSize;
    uint32_t reserved[16];
} FSR4DeviceCapabilities;

typedef struct FSR4ModelInfo {
    char modelName[FSR4_MODEL_NAME_MAX];
    char modelPath[FSR4_MODEL_PATH_MAX];
    uint32_t inputWidth;
    uint32_t inputHeight;
    uint32_t inputChannels;
    uint32_t outputWidth;
    uint32_t outputHeight;
    uint32_t outputChannels;
    uint32_t layers;
    uint32_t parameters;
    FSR4NetworkType networkType;
    FSR4PrecisionMode precision;
    float expectedQuality;
    float expectedPerformance;
    uint32_t fileSizeMB;
    uint32_t memoryUsageMB;
    uint32_t reserved[16];
} FSR4ModelInfo;

uint32_t FSR4_GetVersion(void);

int FSR4_GetSupportedPrecisionModes(void* device, uint32_t* outModes, uint32_t* outCount);

FSR4ErrorCode FSR4_GetDeviceCapabilities(void* device, FSR4DeviceCapabilities* outCaps);

FSR4ErrorCode FSR4_CreateContext(const FSR4InitParams* params, void** outContext);

void FSR4_Destroy(void* context);

FSR4ErrorCode FSR4_LoadModel(void* context, const char* modelPath);

FSR4ErrorCode FSR4_CompileModel(void* context);

FSR4ErrorCode FSR4_Dispatch(void* context, const FSR4DispatchParams* params);

FSR4ErrorCode FSR4_ResetHistory(void* context);

FSR4ErrorCode FSR4_SetSharpness(void* context, float sharpness);

FSR4ErrorCode FSR4_SetQualityMode(void* context, FSR4QualityMode mode);

FSR4ErrorCode FSR4_SetPrecisionMode(void* context, FSR4PrecisionMode mode);

FSR4ErrorCode FSR4_SetTensorCoreEnabled(void* context, int enabled);

FSR4ErrorCode FSR4_SetBatchSize(void* context, uint32_t batchSize);

FSR4ErrorCode FSR4_GetModelInfo(void* context, FSR4ModelInfo* outInfo);

FSR4ErrorCode FSR4_GetStats(void* context, FSR4Stats* outStats);

FSR4ErrorCode FSR4_GetCurrentConfig(void* context, FSR4InitParams* outParams);

FSR4ErrorCode FSR4_GetPerformanceAdvice(void* context, char* advice, uint32_t maxLength);

FSR4ErrorCode FSR4_GetOptimalRenderResolution(
    uint32_t outputWidth,
    uint32_t outputHeight,
    FSR4QualityMode qualityMode,
    uint32_t* outRenderWidth,
    uint32_t* outRenderHeight
);

float FSR4_QualityModeToScale(FSR4QualityMode mode);

float FSR4_PrecisionModeToPerformance(FSR4PrecisionMode mode);

const char* FSR4_ErrorToString(FSR4ErrorCode error);

int FSR4_IsTensorCoreSupported(void* device);

int FSR4_IsMatrixCoreSupported(void* device);

int FSR4_IsMLAccelerationSupported(void* device);

FSR4PrecisionMode FSR4_GetRecommendedPrecision(void* device);

FSR4ErrorCode FSR4_DownloadModel(const char* modelName, const char* outputPath);

FSR4ErrorCode FSR4_VerifyModel(const char* modelPath, const char* expectedHash);

FSR4ErrorCode FSR4_ClearModelCache(void* context);

FSR4ErrorCode FSR4_EnableDebug(void* context, int enabled);

FSR4ErrorCode FSR4_BeginProfile(void* context);

FSR4ErrorCode FSR4_EndProfile(void* context, char* report, uint32_t maxLength);

FSR4ErrorCode FSR4_GeneratePerformanceReport(void* context, const char* filename);

#ifdef __cplusplus
}
#endif

#endif
