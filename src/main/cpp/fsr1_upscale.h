#ifndef FSR1_UPSCALE_H
#define FSR1_UPSCALE_H

#include "fsr3_native_interface.h"
#include <stdint.h>
#include <vector>

#ifdef __cplusplus
extern "C" {
#endif

#define FSR1_MAX_SHARPNESS 2.0f
#define FSR1_DEFAULT_SHARPNESS 0.3f

struct FSR1ContextInternal {

    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t outputWidth;
    uint32_t outputHeight;

    FSR3QualityMode qualityMode;
    float sharpness;

    void* device;

    std::vector<float> tempBuffer;
    std::vector<float> edgeBuffer;

    uint64_t totalFrames;
    float totalExecutionTime;
    float averageExecutionTime;

    bool initialized;
    bool useGPU;
    bool useRCAS;
    bool useAutoExposure;
};

FSR3Result FSR1_Initialize(const FSR3InitParams* params, FSR3Context* outContext);

void FSR1_Destroy(FSR3Context context);

FSR3Result FSR1_EASU(FSR3Context context, const FSR3DispatchParams* params);

FSR3Result FSR1_RCAS(FSR3Context context, const FSR3DispatchParams* params);

FSR3Result FSR1_Dispatch(FSR3Context context, const FSR3DispatchParams* params);

FSR3Result FSR1_SetSharpness(FSR3Context context, float sharpness);

FSR3Result FSR1_SetQualityMode(FSR3Context context, FSR3QualityMode mode);

FSR3Result FSR1_SetRCASEnabled(FSR3Context context, bool enable);

uint32_t FSR1_GetVersion(void);

FSR3Result FSR1_GetOptimalSettings(
    uint32_t outputWidth, 
    uint32_t outputHeight,
    FSR3QualityMode qualityMode,
    uint32_t* outRenderWidth, 
    uint32_t* outRenderHeight
);

int FSR1_IsFeatureSupported(int feature);

#ifdef __cplusplus
}
#endif

#endif
