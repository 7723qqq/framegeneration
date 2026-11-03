// STUB permutation header - no compiled shader available
#ifndef FFX_STUB_FFX_FSR3UPSCALER_ACCUMULATE_PASS_H
#define FFX_STUB_FFX_FSR3UPSCALER_ACCUMULATE_PASS_H

#include <stdint.h>

typedef union ffx_fsr3upscaler_accumulate_pass_PermutationKey {
    struct {
        uint32_t FFX_FSR3UPSCALER_OPTION_REPROJECT_USE_LANCZOS_TYPE : 1;
        uint32_t FFX_FSR3UPSCALER_OPTION_HDR_COLOR_INPUT : 1;
        uint32_t FFX_FSR3UPSCALER_OPTION_LOW_RESOLUTION_MOTION_VECTORS : 1;
        uint32_t FFX_FSR3UPSCALER_OPTION_JITTERED_MOTION_VECTORS : 1;
        uint32_t FFX_FSR3UPSCALER_OPTION_INVERTED_DEPTH : 1;
        uint32_t FFX_FSR3UPSCALER_OPTION_APPLY_SHARPENING : 1;
        uint32_t FFX_FSR3UPSCALER_OPTION_DENOISE : 1;
        uint32_t FFX_FSR3UPSCALER_OPTION_DYNAMIC_VARIABILITY : 1;
        uint32_t FFX_FSR3UPSCALER_OPTION_HDR_COLOR_MAT : 1;
        uint32_t FFX_FSR3UPSCALER_OPTION_FP16_FORMAT : 1;
    };
    uint32_t index;
} ffx_fsr3upscaler_accumulate_pass_PermutationKey;

typedef struct ffx_fsr3upscaler_accumulate_pass_PermutationInfo {
    const uint32_t       blobSize;
    const unsigned char* blobData;
    const uint32_t  numConstantBuffers; const char**    constantBufferNames; const uint32_t* constantBufferBindings; const uint32_t* constantBufferCounts; const uint32_t* constantBufferSpaces;
    const uint32_t  numSRVTextures;     const char**    srvTextureNames;     const uint32_t* srvTextureBindings;     const uint32_t* srvTextureCounts;     const uint32_t* srvTextureSpaces;
    const uint32_t  numUAVTextures;     const char**    uavTextureNames;     const uint32_t* uavTextureBindings;     const uint32_t* uavTextureCounts;     const uint32_t* uavTextureSpaces;
    const uint32_t  numSRVBuffers;      const char**    srvBufferNames;      const uint32_t* srvBufferBindings;      const uint32_t* srvBufferCounts;      const uint32_t* srvBufferSpaces;
    const uint32_t  numUAVBuffers;      const char**    uavBufferNames;      const uint32_t* uavBufferBindings;      const uint32_t* uavBufferCounts;      const uint32_t* uavBufferSpaces;
    const uint32_t  numSamplers;        const char**    samplerNames;        const uint32_t* samplerBindings;        const uint32_t* samplerCounts;        const uint32_t* samplerSpaces;
    const uint32_t  numRTAccelerationStructures; const char** rtAccelerationStructureNames; const uint32_t* rtAccelerationStructureBindings; const uint32_t* rtAccelerationStructureCounts; const uint32_t* rtAccelerationStructureSpaces;
} ffx_fsr3upscaler_accumulate_pass_PermutationInfo;

static const uint32_t g_ffx_fsr3upscaler_accumulate_pass_IndirectionTable[] = { 0 };
static const ffx_fsr3upscaler_accumulate_pass_PermutationInfo g_ffx_fsr3upscaler_accumulate_pass_PermutationInfo[] = { { 0, 0, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0 } };

#endif // FFX_STUB_FFX_FSR3UPSCALER_ACCUMULATE_PASS_H
