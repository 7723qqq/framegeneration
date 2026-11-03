#ifndef FSR_OFFICIAL_SDK_WRAPPER_H
#define FSR_OFFICIAL_SDK_WRAPPER_H

#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include <FidelityFX/host/ffx_fsr2.h>

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum FSR_SDK_Version {
    FSR_SDK_VERSION_AUTO = 0,
    FSR_SDK_VERSION_FSR1 = 1,
    FSR_SDK_VERSION_FSR2 = 2,
    FSR_SDK_VERSION_FSR3 = 3,
    FSR_SDK_VERSION_FSR4 = 4
} FSR_SDK_Version;

struct FSR_SDK_Context {
    FSR_SDK_Version version;

    void* fsr1Context;

    void* fsr2Context;
    FfxFsr2ContextDescription fsr2Desc;

    void* fsr3Context;
    FfxFsr3UpscalerContextDescription fsr3Desc;

    void* device;
    void* commandList;

    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t outputWidth;
    uint32_t outputHeight;
    float sharpness;
    bool depthInverted;
    bool enableAutoExposure;
    bool enableFrameGeneration;
};

FSR_SDK_Context* FSR_SDK_CreateContext(FSR_SDK_Version version, void* device);

void FSR_SDK_DestroyContext(FSR_SDK_Context* context);

bool FSR_SDK_Initialize(
    FSR_SDK_Context* context,
    uint32_t renderWidth,
    uint32_t renderHeight,
    uint32_t outputWidth,
    uint32_t outputHeight,
    float sharpness
);

bool FSR1_SDK_Initialize(FSR_SDK_Context* context);

bool FSR1_SDK_Dispatch(
    FSR_SDK_Context* context,
    void* colorTexture,
    void* outputTexture
);

void FSR1_SDK_Destroy(FSR_SDK_Context* context);

bool FSR2_SDK_Initialize(FSR_SDK_Context* context);

bool FSR2_SDK_Dispatch(
    FSR_SDK_Context* context,
    void* colorTexture,
    void* depthTexture,
    void* motionVectors,
    void* outputTexture,
    float jitterX,
    float jitterY,
    float frameTimeDelta
);

void FSR2_SDK_Destroy(FSR_SDK_Context* context);

bool FSR3_SDK_Initialize(FSR_SDK_Context* context);

bool FSR3_SDK_Dispatch(
    FSR_SDK_Context* context,
    void* colorTexture,
    void* depthTexture,
    void* motionVectors,
    void* outputTexture,
    float jitterX,
    float jitterY,
    float frameTimeDelta,
    const float* viewProjectionMatrix,
    const float* prevViewProjectionMatrix
);

bool FSR3_SDK_GenerateReactiveMask(
    FSR_SDK_Context* context,
    void* colorOpaqueOnly,
    void* colorPreUpscale,
    void* outReactive
);

void FSR3_SDK_Destroy(FSR_SDK_Context* context);

const char* FSR_SDK_GetVersionString(FSR_SDK_Version version);

void FSR_SDK_GetOfficialVersion(
    FSR_SDK_Version version,
    int* outMajor,
    int* outMinor,
    int* outPatch
);

bool FSR_SDK_IsAvailable(void);

#ifdef __cplusplus
}
#endif

#endif
