#pragma once
#include <FidelityFX/gpu/dof/ffx_dof_resources.h>

typedef enum DofShaderPermutationOptions
{
    DOF_SHADER_PERMUTATION_REVERSE_DEPTH           = (1 << 0),  
    DOF_SHADER_PERMUTATION_COMBINE_IN_PLACE        = (1 << 1),  
    DOF_SHADER_PERMUTATION_MERGE_RINGS             = (1 << 2),  
    DOF_SHADER_PERMUTATION_USE_FP16                = (1 << 3),  
    DOF_SHADER_PERMUTATION_FORCE_WAVE64            = (1 << 4),  
} DofShaderPermutationOptions;

typedef struct DofConstants
{
    float       cocScale;
    float       cocBias;
    uint32_t    inputSizeHalf[2];
    uint32_t    inputSize[2];
    float       inputSizeHalfRcp[2];
    float       cocLimit;
    uint32_t    maxRings;
} DofConstants;

struct FfxDofContextDescription;
struct FfxDeviceCapabilities;
struct FfxPipelineState;
struct FfxResource;

typedef struct FfxDofContext_Private {

    FfxDofContextDescription   contextDescription;
    FfxUInt32                  effectContextId;
    FfxDevice                  device;
    FfxDeviceCapabilities      deviceCapabilities;

    FfxPipelineState           pipelineDsColor;
    FfxPipelineState           pipelineDsDepth;
    FfxPipelineState           pipelineDilate;
    FfxPipelineState           pipelineBlur;
    FfxPipelineState           pipelineComposite;

    FfxResourceInternal srvResources[FFX_DOF_RESOURCE_IDENTIFIER_COUNT];
    FfxResourceInternal uavResources[FFX_DOF_RESOURCE_IDENTIFIER_COUNT];
    FfxConstantBuffer   constantBuffer;

} FfxDofContext_Private;