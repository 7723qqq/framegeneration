#pragma once
#include <FidelityFX/gpu/lens/ffx_lens_resources.h>

typedef enum LensShaderPermutationOptions
{
    LENS_SHADER_PERMUTATION_FORCE_WAVE64             = (1 << 0),  
    LENS_SHADER_PERMUTATION_ALLOW_FP16               = (1 << 1),  
} LensShaderPermutationOptions;

typedef struct LensConstants
{
    float grainScale;
    float grainAmount;
    uint32_t grainSeed;
    uint32_t pad;

    uint32_t center[2];
    float chromAb;
    float vignette;

} LensConstants;

struct FfxLensContextDescription;
struct FfxDeviceCapabilities;
struct FfxPipelineState;
struct FfxResource;

typedef struct FfxLensContext_Private
{
    FfxLensContextDescription contextDescription;
    FfxUInt32                 effectContextId;
    FfxDevice                 device;
    FfxDeviceCapabilities     deviceCapabilities;

    FfxPipelineState          pipelineLens;
    FfxResourceInternal srvResources[FFX_LENS_RESOURCE_IDENTIFIER_COUNT];
    FfxResourceInternal uavResources[FFX_LENS_RESOURCE_IDENTIFIER_COUNT];

    FfxConstantBuffer constantBuffer;

} FfxLensContext_Private;