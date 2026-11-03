#ifndef FSR3_NATIVE_INTERFACE_H
#define FSR3_NATIVE_INTERFACE_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FSR3_VERSION_MAJOR 3
#define FSR3_VERSION_MINOR 1
#define FSR3_VERSION_PATCH 5

#define FSR3_MAKE_VERSION(major, minor, patch) \
    ((major << 20) | (minor << 12) | patch)

#define FSR3_VERSION \
    FSR3_MAKE_VERSION(FSR3_VERSION_MAJOR, FSR3_VERSION_MINOR, FSR3_VERSION_PATCH)

typedef enum FSR3Result_ {
    FSR3_OK = 0,
    FSR3_ERROR_INVALID_ARGUMENT = -1,
    FSR3_ERROR_OUT_OF_MEMORY = -2,
    FSR3_ERROR_NOT_INITIALIZED = -3,
    FSR3_ERROR_UNSUPPORTED = -4,
    FSR3_ERROR_DEVICE_LOST = -5,
    FSR3_ERROR_INTERNAL = -6,
    FSR3_ERROR_SHADER_COMPILE = -7,
    FSR3_ERROR_GPU_TIMEOUT = -8,
    FSR3_ERROR_RESOURCE_IN_USE = -9,
    // Additional error codes
    FSR3_ERROR_OUT_OF_GPU_MEMORY = -14,
    FSR3_ERROR_OUT_OF_CPU_MEMORY = -10,
    FSR3_ERROR_INVALID_CONTEXT = -11,
    FSR3_ERROR_OUT_OF_RANGE = -12,
    FSR3_ERROR_BACKEND_API_ERROR = -13,
} FSR3Result;

typedef enum FSR3QualityMode_ {
    FSR3_QUALITY_NATIVE = 0,
    FSR3_QUALITY_QUALITY = 1,
    FSR3_QUALITY_BALANCED = 2,
    FSR3_QUALITY_PERFORMANCE = 3,
    FSR3_QUALITY_ULTRA_PERFORMANCE = 4,
} FSR3QualityMode;

typedef enum FSR3InitFlags_ {
    FSR3_INIT_FLAG_NONE = 0,
    FSR3_INIT_FLAG_ENABLE_HDR = 1 << 0,
    FSR3_INIT_FLAG_ENABLE_DEPTH_INVERTED = 1 << 1,
    FSR3_INIT_FLAG_ENABLE_DEPTH_INFINITE = 1 << 2,
    FSR3_INIT_FLAG_ENABLE_AUTO_EXPOSURE = 1 << 3,
    FSR3_INIT_FLAG_ENABLE_DYNAMIC_RESOLUTION = 1 << 4,
    FSR3_INIT_FLAG_ENABLE_FRAME_GENERATION = 1 << 5,
    FSR3_INIT_FLAG_ENABLE_RCAS = 1 << 6,
    FSR3_INIT_FLAG_ENABLE_DEBUG = 1 << 7,
    FSR3_INIT_FLAG_ENABLE_FSR4 = 1 << 8,
    FSR3_INIT_FLAG_ENABLE_ML = 1 << 9,
    FSR3_INIT_FLAG_ENABLE_ASYNC = 1 << 10,
} FSR3InitFlags;

typedef enum FSR3DispatchFlags_ {
    FSR3_DISPATCH_FLAG_NONE = 0,
    FSR3_DISPATCH_FLAG_RESET_HISTORY = 1 << 0,
    FSR3_DISPATCH_FLAG_DRAW_DEBUG_VIEW = 1 << 1,
    FSR3_DISPATCH_FLAG_DRAW_TEAR_LINES = 1 << 2,
} FSR3DispatchFlags;

typedef struct FSR3Context_* FSR3Context;

typedef struct FSR3Resource_ {
    void* resource;
    uint32_t width;
    uint32_t height;
    uint32_t format;
    uint32_t mipLevels;
} FSR3Resource;

typedef struct FSR3InitParams_ {

    uint32_t renderWidth;
    uint32_t renderHeight;

    uint32_t outputWidth;
    uint32_t outputHeight;

    void* device;
    void* physicalDevice;

    uint32_t flags;

    float sharpness;
    int enableFrameGeneration;
    int enableSharpening;
    int enableAutoExposure;
    int enableFSR4;
    int enableML;

    int enableDepthInverted;
    int enableDepthInfinite;
    float nearPlane;
    float farPlane;

    void* messageCallback;
    void* userData;
} FSR3InitParams;

typedef struct FSR3DispatchParams_ {

    void* colorTexture;
    void* depthTexture;
    void* motionVectors;
    void* reactiveMask;
    void* transparencyMask;

    void* outputTexture;

    void* prevColorTexture;
    void* prevDepthTexture;
    void* prevMotionVectors;

    float jitterX;
    float jitterY;

    float deltaTime;

    float nearPlane;
    float farPlane;

    float viewMatrix[16];
    float projectionMatrix[16];
    float prevViewMatrix[16];
    float prevProjectionMatrix[16];

    struct { uint32_t x; uint32_t y; } renderSize;
    struct { uint32_t x; uint32_t y; } displaySize;

    uint32_t flags;
    int resetHistory;
    int enableFrameGeneration;

    float sharpness;

    void* commandBuffer;

    float fMinDisocclusionAccumulation;
    float fShadingChangeScale;
    float fDisocclusionTex_Yrgb_bias;
    int enableHighVelocityGhostReduction;
} FSR3DispatchParams;

typedef struct FSR3FrameGenParams_ {

    void* currentColor;
    void* currentDepth;
    void* currentMotionVectors;

    void* prevColor;
    void* prevDepth;
    void* prevMotionVectors;

    void* outputFrame;

    float deltaTime;
    float blendFactor;

    int useOpticalFlow;
    int drawDebugView;
} FSR3FrameGenParams;

typedef struct FSR3OpticalFlowParams_ {
    void* currentColor;
    void* prevColor;
    void* outputFlow;
    uint32_t width;
    uint32_t height;
} FSR3OpticalFlowParams;

typedef struct FSR3Stats_ {

    float lastFrameTime;
    float averageFrameTime;
    float minFrameTime;
    float maxFrameTime;

    uint64_t totalFrames;
    uint64_t frameGenFrames;
    uint64_t droppedFrames;

    float gpuTime;
    float cpuTime;
    float upscaleTime;
    float frameGenTime;

    uint64_t memoryUsed;
    uint64_t memoryPeak;

    float averageSharpness;
    float motionVectorQuality;
    float averageExecutionTime;
    float reprojectionError;
    uint64_t historyFrameCount;
} FSR3Stats;

typedef struct FSR3JitterParams_ {
    float offsetX;
    float offsetY;
    float scale;
    int phase;
} FSR3JitterParams;

FSR3Result FSR3_Initialize(const FSR3InitParams* params, FSR3Context* outContext);

void FSR3_Destroy(FSR3Context context);

FSR3Result FSR3_Dispatch(FSR3Context context, const FSR3DispatchParams* params);

FSR3Result FSR3_DispatchFrameGeneration(FSR3Context context, const FSR3FrameGenParams* params);

FSR3Result FSR3_DispatchOpticalFlow(FSR3Context context, const FSR3OpticalFlowParams* params);

FSR3Result FSR3_SetSharpness(FSR3Context context, float sharpness);

FSR3Result FSR3_SetQualityMode(FSR3Context context, FSR3QualityMode mode);

FSR3Result FSR3_SetFrameGeneration(FSR3Context context, int enable);

FSR3Result FSR3_SetDepthConfig(FSR3Context context, int inverted, int infinite, float nearPlane, float farPlane);

FSR3Result FSR3_ResetHistory(FSR3Context context);

FSR3Result FSR3_SetDebugOutput(FSR3Context context, int enable);

FSR3Result FSR3_GetOptimalSettings(uint32_t outputWidth, uint32_t outputHeight,
                                    FSR3QualityMode qualityMode,
                                    uint32_t* outRenderWidth, uint32_t* outRenderHeight);

uint32_t FSR3_GetVersion(void);

uint32_t FSR3_GetFeatureVersion(void);

int FSR3_IsFSR4Supported(void);

int FSR3_IsFrameGenerationSupported(void);

int FSR3_IsMLSupported(void);

uint32_t FSR3_GetDeviceCapabilities(void* device);

FSR3Result FSR3_GetJitterOffset(FSR3Context context, FSR3JitterParams* params, int frameIndex);

void FSR3_GetHaltonJitter(int index, float* x, float* y, int sampleCount);

FSR3Result FSR3_GetStats(FSR3Context context, FSR3Stats* outStats);

FSR3Result FSR3_ResetStats(FSR3Context context);

FSR3Result FSR3_CreateResource(FSR3Context context, const FSR3Resource* desc, void** outResource);

void FSR3_DestroyResource(FSR3Context context, void* resource);

FSR3Result FSR3_UploadResource(FSR3Context context, void* resource, const void* data, size_t size);

void FSR3_EnableDebugOutput(int enable);

void FSR3_SetLogLevel(int level);

const char* FSR3_GetLastError(void);

void FSR3_SetLastError(const char* error);

FSR3Result FSR4_Initialize(const FSR3InitParams* params, FSR3Context* outContext);

FSR3Result FSR4_SetModelPath(FSR3Context context, const char* modelPath);

uint32_t FSR3_GetVulkanImageLayout(int resourceState);

FSR3Result FSR3_TransitionResource(FSR3Context context, void* resource,
                                    int oldState, int newState);

FSR3Result FSR3_CreateResourceFromGL(FSR3Context context, uint32_t glTexture,
                                      void** outResource);

FSR3Result FSR3_CopyToGLTexture(FSR3Context context, void* fsr3Resource,
                                 uint32_t glTexture);

#ifdef __cplusplus
}
#endif

#endif
