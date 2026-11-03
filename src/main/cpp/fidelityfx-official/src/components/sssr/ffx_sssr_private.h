#pragma once
#include <FidelityFX/gpu/sssr/ffx_sssr_resources.h>
#include <FidelityFX/host/ffx_denoiser.h>
#include <stdint.h>

typedef enum SssrShaderPermutationOptions
{
    SSSR_SHADER_PERMUTATION_FORCE_WAVE64    = (1 << 0),  
    SSSR_SHADER_PERMUTATION_ALLOW_FP16      = (1 << 1),  
    SSSR_SHADER_PERMUTATION_DEPTH_INVERTED  = (1 << 2),  
} SssrShaderPermutationOptions;

struct SSSRConstants
{
    float           invViewProjection[16];
    float           projection[16];
    float           invProjection[16];
    float           view[16];
    float           invView[16];
    float           prevViewProjection[16];
    uint32_t        renderSize[2];
    float           inverseRenderSize[2];
    float           normalsUnpackMul;
    float           normalsUnpackAdd;
    uint32_t        roughnessChannel;
    bool            isRoughnessPerceptual;
    float           iblFactor;
    float           temporalStabilityFactor;
    float           depthBufferThickness;
    float           roughnessThreshold;
    float           varianceThreshold;
    uint32_t        frameIndex;
    uint32_t        maxTraversalIntersections;
    uint32_t        minTraversalOccupancy;
    uint32_t        mostDetailedMip;
    uint32_t        samplesPerQuad;
    uint32_t        temporalVarianceGuidedTracingEnabled;
};

typedef struct FfxSssrContext_Private
{
    FfxSssrContextDescription   contextDescription;
    FfxUInt32                   effectContextId;
    SSSRConstants               constants;
    FfxDevice                   device;
    FfxDeviceCapabilities       deviceCapabilities;
    FfxPipelineState            pipelineDepthDownsample;
    FfxPipelineState            pipelineClassifyTiles;
    FfxPipelineState            pipelinePrepareBlueNoiseTexture;
    FfxPipelineState            pipelinePrepareIndirectArgs;
    FfxPipelineState            pipelineIntersection;

    FfxDenoiserContext          denoiserContext;
    
    FfxResourceInternal srvResources[FFX_SSSR_RESOURCE_IDENTIFIER_COUNT];
    FfxResourceInternal uavResources[FFX_SSSR_RESOURCE_IDENTIFIER_COUNT];
    FfxConstantBuffer   constantBuffers[FFX_SSSR_CONSTANTBUFFER_IDENTIFIER_COUNT];

    bool        refreshPipelineStates;
    uint32_t    resourceFrameIndex;
} FfxSssrContext_Private;