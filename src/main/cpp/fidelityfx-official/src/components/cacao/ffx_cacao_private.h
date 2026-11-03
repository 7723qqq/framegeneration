#pragma once
#include <FidelityFX/gpu/cacao/ffx_cacao_resources.h>

struct FfxPipelineState;
struct FfxResource;

typedef enum CacaoShaderPermutationOptions
{
    CACAO_SHADER_PERMUTATION_ALLOW_FP16              = (1 << 0),  
    CACAO_SHADER_PERMUTATION_APPLY_SMART             = (1 << 1), 
    CACAO_SHADER_PERMUTATION_FORCE_WAVE64 = (1 << 2),
} CacaoShaderPermutationOptions;

struct FfxCacaoContext_Private
{
    FfxCacaoSettings settings;
    bool               useDownsampledSsao;
    FfxCacaoConstants constants;
    FfxConstantBuffer  constantBuffer;

    FfxUInt32 effectContextId;

    FfxDevice device;
    FfxCacaoContextDescription contextDescription;

    FfxCacaoBufferSizeInfo bufferSizeInfo;
    FfxPipelineState pipelineClearLoadCounter;

    FfxPipelineState pipelinePrepareDownsampledDepths;
    FfxPipelineState pipelinePrepareNativeDepths;
    FfxPipelineState pipelinePrepareDownsampledDepthsAndMips;
    FfxPipelineState pipelinePrepareNativeDepthsAndMips;
    FfxPipelineState pipelinePrepareDownsampledDepthsHalf;
    FfxPipelineState pipelinePrepareNativeDepthsHalf;
    
    FfxPipelineState pipelinePrepareDownsampledNormals;
    FfxPipelineState pipelinePrepareNativeNormals;
    FfxPipelineState pipelinePrepareDownsampledNormalsFromInputNormals;
    FfxPipelineState pipelinePrepareNativeNormalsFromInputNormals;

    FfxPipelineState pipelineGenerateQ[5];

    FfxPipelineState pipelineGenerateImportanceMap;
    FfxPipelineState pipelineProcessImportanceMapA;
    FfxPipelineState pipelineProcessImportanceMapB;

    FfxPipelineState pipelineEdgeSensitiveBlur[8];

    FfxPipelineState pipelineApplyNonSmartHalf;
    FfxPipelineState pipelineApplyNonSmart;
    FfxPipelineState pipelineApply;

    FfxPipelineState pipelineUpscaleBilateral5x5Half;
    FfxPipelineState pipelineUpscaleBilateral5x5Smart;
    FfxPipelineState pipelineUpscaleBilateral5x5NonSmart;

    FfxResourceInternal textures[FFX_CACAO_RESOURCE_IDENTIFIER_COUNT];
};