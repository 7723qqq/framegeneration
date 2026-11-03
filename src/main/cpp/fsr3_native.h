#ifndef FSR3_NATIVE_H
#define FSR3_NATIVE_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum FSR3NativeResult_ {
    FSR3_NATIVE_OK = 0,
    FSR3_NATIVE_ERROR_INVALID_ARGUMENT = -1,
    FSR3_NATIVE_ERROR_OUT_OF_MEMORY = -2,
    FSR3_NATIVE_ERROR_NOT_INITIALIZED = -3,
    FSR3_NATIVE_ERROR_UNSUPPORTED = -4,
    FSR3_NATIVE_ERROR_DEVICE_LOST = -5,
    FSR3_NATIVE_ERROR_INTERNAL = -6,
} FSR3NativeResult;

typedef enum FSR3NativeQualityMode_ {
    FSR3_NATIVE_QUALITY_NATIVE = 0,
    FSR3_NATIVE_QUALITY_QUALITY = 1,
    FSR3_NATIVE_QUALITY_BALANCED = 2,
    FSR3_NATIVE_QUALITY_PERFORMANCE = 3,
    FSR3_NATIVE_QUALITY_ULTRA_PERFORMANCE = 4,
} FSR3NativeQualityMode;

typedef struct FSR3NativeContext_* FSR3NativeContext;

typedef struct FSR3NativeInitParams_ {
    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t displayWidth;
    uint32_t displayHeight;
    void* device;
    void* physicalDevice;
    void* queue;
    float sharpness;
    int enableFrameGeneration;
    int enableDepthInverted;
    int enableDepthInfinite;
    int enableAutoExposure;
    FSR3NativeQualityMode qualityMode;
} FSR3NativeInitParams;

typedef struct FSR3NativeDispatchParams_ {
    void* colorTexture;
    void* depthTexture;
    void* motionVectorTexture;
    void* reactiveMaskTexture;
    void* outputTexture;
    void* commandBuffer;
    float jitterX;
    float jitterY;
    float deltaTime;
    float nearPlane;
    float farPlane;
    int frameId;
    int resetHistory;
} FSR3NativeDispatchParams;

FSR3NativeResult FSR3Native_Initialize(const FSR3NativeInitParams* params, FSR3NativeContext* outContext);

void FSR3Native_Destroy(FSR3NativeContext context);

FSR3NativeResult FSR3Native_Dispatch(FSR3NativeContext context, const FSR3NativeDispatchParams* params);

void FSR3Native_GetJitterOffset(FSR3NativeContext context, int frameId, float* jitterX, float* jitterY);

FSR3NativeResult FSR3Native_SetSharpness(FSR3NativeContext context, float sharpness);

FSR3NativeResult FSR3Native_ResetHistory(FSR3NativeContext context);

FSR3NativeResult FSR3Native_UpdateResolution(FSR3NativeContext context, 
                                              uint32_t renderWidth, uint32_t renderHeight,
                                              uint32_t displayWidth, uint32_t displayHeight);

int FSR3Native_IsFrameGenerationSupported(void);

const char* FSR3Native_GetVersion(void);

void FSR3Native_GetRenderResolution(uint32_t displayWidth, uint32_t displayHeight,
                                     FSR3NativeQualityMode mode,
                                     uint32_t* outRenderWidth, uint32_t* outRenderHeight);

#ifdef __cplusplus
}
#endif

#endif
