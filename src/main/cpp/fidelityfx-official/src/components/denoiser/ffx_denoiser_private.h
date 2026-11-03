#pragma once
#include <FidelityFX/gpu/denoiser/ffx_denoiser_resources.h>

typedef enum DenoiserShaderPermutationOptions
{
    DENOISER_SHADER_PERMUTATION_FORCE_WAVE64             = (1 << 0),  
    DENOISER_SHADER_PERMUTATION_ALLOW_FP16               = (1 << 1),  
    DENOISER_SHADER_PERMUTATION_DEPTH_INVERTED           = (1 << 2),  
} DenoiserShaderPermutationOptions;

#define DENOISER_SHADOWS_CONSTANT_BUFFER_0_SIZE 2
#define DENOISER_SHADOWS_CONSTANT_BUFFER_1_SIZE 60
#define DENOISER_SHADOWS_CONSTANT_BUFFER_2_SIZE 24

typedef struct FfxDenoiserContext_Private
{
    FfxDenoiserContextDescription   contextDescription;
    FfxUInt32                       effectContextId;
    FfxDevice                       device;
    FfxDeviceCapabilities           deviceCapabilities;

    FfxPipelineState    pipelinePrepareShadowMask;
    FfxPipelineState    pipelineTileClassification;
    FfxPipelineState    pipelineFilterSoftShadows0;
    FfxPipelineState    pipelineFilterSoftShadows1;
    FfxPipelineState    pipelineFilterSoftShadows2;

    FfxPipelineState    pipelineReprojectReflections;
    FfxPipelineState    pipelinePrefilterReflections;
    FfxPipelineState    pipelineResolveTemporalReflections;

    FfxResourceInternal srvResources[FFX_DENOISER_RESOURCE_IDENTIFIER_COUNT];
    FfxResourceInternal uavResources[FFX_DENOISER_RESOURCE_IDENTIFIER_COUNT];
    FfxConstantBuffer   shadowsConstants[FFX_DENOISER_SHADOWS_CONSTANTBUFFER_IDENTIFIER_DENOISER_SHADOWS_COUNT];
    FfxConstantBuffer   reflectionsConstants[FFX_DENOISER_REFLECTIONS_CONSTANTBUFFER_IDENTIFIER_COUNT];

    bool isFirstShadowFrame;
    bool isFirstReflectionsFrame;
} FfxDenoiserContext_Private;