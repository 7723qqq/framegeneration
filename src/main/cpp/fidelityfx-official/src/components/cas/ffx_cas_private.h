#pragma once
#include <FidelityFX/gpu/cas/ffx_cas_resources.h>

typedef enum CasShaderPermutationOptions
{
    CAS_SHADER_PERMUTATION_SHARPEN_ONLY                  = (1 << 0),  
    CAS_SHADER_PERMUTATION_FORCE_WAVE64                  = (1 << 1),  
    CAS_SHADER_PERMUTATION_ALLOW_FP16                    = (1 << 2),  
    CAS_SHADER_PERMUTATION_COLOR_SPACE_LINEAR            = (1 << 3),  
    CAS_SHADER_PERMUTATION_COLOR_SPACE_GAMMA20           = (1 << 4),  
    CAS_SHADER_PERMUTATION_COLOR_SPACE_GAMMA22           = (1 << 5),  
    CAS_SHADER_PERMUTATION_COLOR_SPACE_SRGB_OUTPUT       = (1 << 6),  
    CAS_SHADER_PERMUTATION_COLOR_SPACE_SRGB_INPUT_OUTPUT = (1 << 7),  
} Fs1ShaderPermutationOptions;

typedef struct CasConstants
{
    FfxUInt32x4 const0;
    FfxUInt32x4 const1;
} CasConstants;

struct FfxCasContextDescription;
struct FfxDeviceCapabilities;
struct FfxPipelineState;
struct FfxResource;

typedef struct FfxCasContext_Private
{
    FfxCasContextDescription contextDescription;
    FfxUInt32                effectContextId;
    CasConstants             constants;
    FfxDevice                device;
    FfxDeviceCapabilities    deviceCapabilities;
    FfxConstantBuffer        constantBuffer;

    FfxPipelineState pipelineSharpen;

    FfxResourceInternal srvResources[FFX_CAS_RESOURCE_IDENTIFIER_COUNT];
    FfxResourceInternal uavResources[FFX_CAS_RESOURCE_IDENTIFIER_COUNT];

} FfxCasContext_Private;