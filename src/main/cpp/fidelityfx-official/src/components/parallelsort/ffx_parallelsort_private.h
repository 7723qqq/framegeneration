#pragma once
#include <FidelityFX/gpu/parallelsort/ffx_parallelsort_resources.h>
#include <FidelityFX/gpu/parallelsort/ffx_parallelsort.h>

typedef enum ParallelSortShaderPermutationOptions
{
    PARALLELSORT_SHADER_PERMUTATION_HAS_PAYLOAD     = (1 << 0),  
    PARALLELSORT_SHADER_PERMUTATION_FORCE_WAVE64    = (1 << 1),  
    PARALLELSORT_SHADER_PERMUTATION_ALLOW_FP16      = (1 << 2),  

} ParallelSortShaderPermutationOptions;

typedef FfxParallelSortConstants ParallelSortConstants;

#define FFX_PARALLELSORT_ITERATION_COUNT (32u / FFX_PARALLELSORT_SORT_BITS_PER_PASS)

typedef struct FfxParallelSortContext_Private {

    FfxParallelSortContextDescription   contextDescription;
    FfxUInt32                           effectContextId;
    ParallelSortConstants               constants;
    FfxDevice                           device;
    FfxDeviceCapabilities               deviceCapabilities;
    FfxConstantBuffer                   constantBuffer;

    FfxPipelineState                    pipelineSetupIndirectArgs;
    FfxPipelineState                    pipelineCount[FFX_PARALLELSORT_ITERATION_COUNT];
    FfxPipelineState                    pipelineReduce[FFX_PARALLELSORT_ITERATION_COUNT];
    FfxPipelineState                    pipelineScan[FFX_PARALLELSORT_ITERATION_COUNT];
    FfxPipelineState                    pipelineScanAdd[FFX_PARALLELSORT_ITERATION_COUNT];
    FfxPipelineState                    pipelineScatter[FFX_PARALLELSORT_ITERATION_COUNT];

    FfxResourceInternal                 srvResources[FFX_PARALLELSORT_RESOURCE_IDENTIFIER_COUNT];
    FfxResourceInternal                 uavResources[FFX_PARALLELSORT_RESOURCE_IDENTIFIER_COUNT];

} FfxParallelSortContext_Private;