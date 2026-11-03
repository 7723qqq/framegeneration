#pragma once

#include <cstdint>

#ifndef FFX_API
#define FFX_API
#endif

enum FfxFsr4QualityMode : uint32_t {
    FFX_FSR4_QUALITY_MODE_NATIVE_AA = 0,
    FFX_FSR4_QUALITY_MODE_QUALITY = 1,
    FFX_FSR4_QUALITY_MODE_BALANCED = 2,
    FFX_FSR4_QUALITY_MODE_PERFORMANCE = 3,
    FFX_FSR4_QUALITY_MODE_ULTRA_PERFORMANCE = 4
};

struct FfxFsr4Context {
    uint8_t data[4096];
};

struct FfxFsr4ContextDescription {
    uint32_t flags;
    uint32_t maxRenderWidth;
    uint32_t maxRenderHeight;
    uint32_t displayWidth;
    uint32_t displayHeight;
    void* device;
};

struct FfxFsr4DispatchDescription {
    void* commandList;
    void* color;
    void* depth;
    void* motionVectors;
    void* exposure;
    void* reactive;
    void* transparencyAndComposition;
    void* output;
    float jitterOffsetX;
    float jitterOffsetY;
    float motionVectorScaleX;
    float motionVectorScaleY;
    uint32_t renderWidth;
    uint32_t renderHeight;
    int32_t enableSharpening;
    float sharpness;
    float frameTimeDelta;
    float preExposure;
    int32_t reset;
    float cameraNear;
    float cameraFar;
    float cameraFovAngleVertical;
    float viewSpaceToMetersFactor;
};

FFX_API uint32_t ffxFsr4ContextCreate(FfxFsr4Context* context, const FfxFsr4ContextDescription* desc);
FFX_API uint32_t ffxFsr4ContextDestroy(FfxFsr4Context* context);
FFX_API uint32_t ffxFsr4ContextDispatch(FfxFsr4Context* context, const FfxFsr4DispatchDescription* desc);
FFX_API float ffxFsr4GetUpscaleRatioFromQualityMode(FfxFsr4QualityMode qualityMode);
FFX_API void ffxFsr4GetRenderResolutionFromQualityMode(uint32_t* outRenderWidth, uint32_t* outRenderHeight, uint32_t displayWidth, uint32_t displayHeight, FfxFsr4QualityMode qualityMode);
FFX_API int32_t ffxFsr4GetJitterPhaseCount(int32_t renderWidth, int32_t displayWidth);
FFX_API void ffxFsr4GetJitterOffset(float* outX, float* outY, int32_t index, int32_t phaseCount);
FFX_API int32_t ffxFsr4IsSupported(void* device);
FFX_API const char* ffxFsr4GetVersionString();
