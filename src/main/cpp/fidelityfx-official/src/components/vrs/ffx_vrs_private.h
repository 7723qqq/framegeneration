#pragma once
#include <FidelityFX/gpu/vrs/ffx_vrs_resources.h>

struct FfxVrsContextDescription;
struct FfxPipelineState;
struct FfxResource;

typedef enum VrsShaderPermutationOptions
{
    VRS_SHADER_PERMUTATION_ADDITIONALSHADINGRATES = (1 << 0),
    VRS_SHADER_PERMUTATION_FORCE_WAVE64           = (1 << 1),  
    VRS_SHADER_PERMUTATION_ALLOW_FP16             = (1 << 2),  
    VRS_SHADER_PERMUTATION_TILESIZE_8             = (1 << 3),
    VRS_SHADER_PERMUTATION_TILESIZE_16            = (1 << 4),
    VRS_SHADER_PERMUTATION_TILESIZE_32            = (1 << 5),
} VrsShaderPermutationOptions;

typedef struct VrsConstants
{
    float       motionVectorScale[2];
    float       varianceCutoff;
    float       motionFactor;
    uint32_t    width, height;
    uint32_t    tileSize;
} VrsConstants;

typedef struct FfxVrsContext_Private
{
    FfxVrsContextDescription contextDescription;
    FfxUInt32                effectContextId;
    VrsConstants             constants;
    FfxConstantBuffer        constantBuffer;

    FfxDevice             device;
    FfxDeviceCapabilities deviceCapabilities;

    FfxPipelineState pipelineImageGen;

    FfxResourceInternal srvResources[FFX_VRS_RESOURCE_IDENTIFIER_COUNT];
    FfxResourceInternal uavResources[FFX_VRS_RESOURCE_IDENTIFIER_COUNT];

} FfxVrsContext_Private;