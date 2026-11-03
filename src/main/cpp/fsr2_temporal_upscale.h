#ifndef FSR2_TEMPORAL_UPSCALE_H
#define FSR2_TEMPORAL_UPSCALE_H

#include "fsr3_native_interface.h"
#include <stdint.h>
#include <vector>
#include <mutex>

#ifdef __cplusplus
extern "C" {
#endif

#define FSR2_MAX_HISTORY_FRAMES 8
#define FSR2_DEFAULT_SHARPNESS 0.3f
#define FSR2_DEFAULT_MV_SCALE 1.0f
#define FSR2_MOTION_THRESHOLD 0.01f

struct FSR2HistoryFrame {
    float* colorBuffer;
    float* depthBuffer;
    float* motionVectors;
    float viewMatrix[16];
    float projectionMatrix[16];
    int frameAge;
    float weight;
};

struct FSR2ContextInternal {

    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t outputWidth;
    uint32_t outputHeight;

    FSR3QualityMode qualityMode;
    float sharpness;
    float motionVectorScale[2];

    void* device;

    FSR2HistoryFrame history[FSR2_MAX_HISTORY_FRAMES];
    int currentHistoryIndex;
    int historyCount;

    float jitterX;
    float jitterY;
    int frameIndex;

    bool depthInverted;
    bool depthInfinite;
    float nearPlane;
    float farPlane;

    std::vector<float> tempBuffer;
    std::vector<float> upsampledBuffer;
    std::vector<float> motionVectorBuffer;
    std::vector<float> rcasBuffer;

    uint64_t totalFrames;
    float totalExecutionTime;
    float averageExecutionTime;
    float reprojectionError;

    bool initialized;
    bool useAutoExposure;
    bool resetHistory;
    bool highVelocityGhostReduction;
    float highVelocityGhostThreshold;
    float highVelocityGhostScale;

    std::mutex contextMutex;
};

FSR3Result FSR2_Initialize(const FSR3InitParams* params, FSR3Context* outContext);

void FSR2_Destroy(FSR3Context context);

FSR3Result FSR2_ReprojectMotionVectors(FSR3Context context, const FSR3DispatchParams* params);

FSR3Result FSR2_TemporalAccumulate(FSR3Context context, const FSR3DispatchParams* params);

FSR3Result FSR2_Upsample(FSR3Context context, const FSR3DispatchParams* params);

FSR3Result FSR2_RCAS(FSR3Context context, const FSR3DispatchParams* params);

FSR3Result FSR2_Dispatch(FSR3Context context, const FSR3DispatchParams* params);

FSR3Result FSR2_SetSharpness(FSR3Context context, float sharpness);

FSR3Result FSR2_SetQualityMode(FSR3Context context, FSR3QualityMode mode);

FSR3Result FSR2_SetMotionVectorScale(FSR3Context context, float scaleX, float scaleY);

FSR3Result FSR2_SetDepthConfig(
    FSR3Context context, 
    bool inverted, 
    bool infinite, 
    float nearPlane, 
    float farPlane
);

FSR3Result FSR2_ResetHistory(FSR3Context context);

void FSR2_CalculateJitter(FSR3Context context, int frameIndex, float* outJitterX, float* outJitterY);

uint32_t FSR2_GetVersion(void);

FSR3Result FSR2_GetOptimalSettings(
    uint32_t outputWidth,
    uint32_t outputHeight,
    FSR3QualityMode qualityMode,
    uint32_t* outRenderWidth,
    uint32_t* outRenderHeight
);

int FSR2_IsFeatureSupported(int feature);

FSR3Result FSR2_GetStats(FSR3Context context, FSR3Stats* outStats);

#ifdef __cplusplus
}
#endif

#endif
