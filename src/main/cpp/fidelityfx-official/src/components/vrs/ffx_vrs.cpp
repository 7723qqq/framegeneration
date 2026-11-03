#include <string.h>     
#include <stdlib.h>     
#include <cmath>        

#include <FidelityFX/host/ffx_vrs.h>
#include <FidelityFX/gpu/ffx_core.h>
#define FFX_CPP
#include <FidelityFX/gpu/vrs/ffx_variable_shading.h>
#include <ffx_object_management.h>

#include "ffx_vrs_private.h"

typedef struct ResourceBinding
{
    uint32_t index;
    wchar_t  name[64];
} ResourceBinding;

static const ResourceBinding srvTextureBindingTable[] = {
    {FFX_VRS_RESOURCE_IDENTIFIER_INPUT_COLOR, L"r_input_color"},
    {FFX_VRS_RESOURCE_IDENTIFIER_INPUT_MOTIONVECTORS, L"r_input_velocity"},
};

static const ResourceBinding uavTextureBindingTable[] = {
    {FFX_VRS_RESOURCE_IDENTIFIER_VRSIMAGE_OUTPUT, L"rw_vrsimage_output"},
};

static const ResourceBinding cbResourceBindingTable[] = {
    {FFX_VRS_CONSTANTBUFFER_IDENTIFIER_VRS, L"cbVRS"},
};

static FfxErrorCode patchResourceBindings(FfxPipelineState* inoutPipeline)
{
    
    for (uint32_t srvIndex = 0; srvIndex < inoutPipeline->srvTextureCount; ++srvIndex)
    {
        int32_t mapIndex = 0;
        for (mapIndex = 0; mapIndex < _countof(srvTextureBindingTable); ++mapIndex)
        {
            if (0 == wcscmp(srvTextureBindingTable[mapIndex].name, inoutPipeline->srvTextureBindings[srvIndex].name))
                break;
        }
        if (mapIndex == _countof(srvTextureBindingTable))
            return FFX_ERROR_INVALID_ARGUMENT;

        inoutPipeline->srvTextureBindings[srvIndex].resourceIdentifier = srvTextureBindingTable[mapIndex].index;
    }

    for (uint32_t uavIndex = 0; uavIndex < inoutPipeline->uavTextureCount; ++uavIndex)
    {
        int32_t mapIndex = 0;
        for (mapIndex = 0; mapIndex < _countof(uavTextureBindingTable); ++mapIndex)
        {
            if (0 == wcscmp(uavTextureBindingTable[mapIndex].name, inoutPipeline->uavTextureBindings[uavIndex].name))
                break;
        }
        if (mapIndex == _countof(uavTextureBindingTable))
            return FFX_ERROR_INVALID_ARGUMENT;

        inoutPipeline->uavTextureBindings[uavIndex].resourceIdentifier = uavTextureBindingTable[mapIndex].index;
    }

    for (uint32_t cbIndex = 0; cbIndex < inoutPipeline->constCount; ++cbIndex)
    {
        int32_t mapIndex = 0;
        for (mapIndex = 0; mapIndex < _countof(cbResourceBindingTable); ++mapIndex)
        {
            if (0 == wcscmp(cbResourceBindingTable[mapIndex].name, inoutPipeline->constantBufferBindings[cbIndex].name))
                break;
        }
        if (mapIndex == _countof(cbResourceBindingTable))
            return FFX_ERROR_INVALID_ARGUMENT;

        inoutPipeline->constantBufferBindings[cbIndex].resourceIdentifier = cbResourceBindingTable[mapIndex].index;
    }

    return FFX_OK;
}

static uint32_t getPipelinePermutationFlags(uint32_t contextFlags, FfxVrsPass passId, uint32_t tileSize, bool fp16, bool force64)
{
    
    uint32_t flags = 0;
    flags |= (contextFlags & FFX_VRS_ALLOW_ADDITIONAL_SHADING_RATES) ? VRS_SHADER_PERMUTATION_ADDITIONALSHADINGRATES : 0;
    flags |= (force64) ? VRS_SHADER_PERMUTATION_FORCE_WAVE64 : 0;
    
    switch (tileSize)
    {
    case 8:
        flags |= VRS_SHADER_PERMUTATION_TILESIZE_8;
        break;
    case 16:
        flags |= VRS_SHADER_PERMUTATION_TILESIZE_16;
        break;
    case 32:
        flags |= VRS_SHADER_PERMUTATION_TILESIZE_32;
        break;
    default:
        break;
    }
    return flags;
}

static FfxErrorCode createPipelineState(FfxVrsContext_Private* context)
{
    FFX_ASSERT(context);

    FfxPipelineDescription pipelineDescription = {};
    pipelineDescription.contextFlags            = context->contextDescription.flags;

    pipelineDescription.samplerCount            = 0;
    pipelineDescription.samplers                = nullptr;

    pipelineDescription.rootConstantBufferCount = 1;
    FfxRootConstantDescription rootConstantDesc = {sizeof(VrsConstants) / sizeof(uint32_t), FFX_BIND_COMPUTE_SHADER_STAGE};
    pipelineDescription.rootConstants           = &rootConstantDesc;

    FfxDeviceCapabilities capabilities;
    context->contextDescription.backendInterface.fpGetDeviceCapabilities(&context->contextDescription.backendInterface, &capabilities);

    bool haveShaderModel66 = capabilities.minimumSupportedShaderModel >= FFX_SHADER_MODEL_6_6;
    bool supportedFP16     = capabilities.fp16Supported;
    bool canForceWave64    = false;

    const uint32_t waveLaneCountMin = capabilities.waveLaneCountMin;
    const uint32_t waveLaneCountMax = capabilities.waveLaneCountMax;
    if (waveLaneCountMin == 32 && waveLaneCountMax == 64)
        canForceWave64 = haveShaderModel66;
    else
        canForceWave64 = false;

    uint32_t contextFlags = context->contextDescription.flags;

    FFX_VALIDATE(context->contextDescription.backendInterface.fpCreatePipeline(
        &context->contextDescription.backendInterface,
        FFX_EFFECT_VARIABLE_SHADING,
        FFX_VRS_PASS_IMAGEGEN,
        getPipelinePermutationFlags(contextFlags, FFX_VRS_PASS_IMAGEGEN, context->contextDescription.shadingRateImageTileSize, supportedFP16, canForceWave64),
        &pipelineDescription, context->effectContextId,
        &context->pipelineImageGen));

    patchResourceBindings(&context->pipelineImageGen);

    return FFX_OK;
}

static FfxErrorCode vrsCreate(FfxVrsContext_Private* context, const FfxVrsContextDescription* contextDescription)
{
    FFX_ASSERT(context);
    FFX_ASSERT(contextDescription);

    memset(context, 0, sizeof(FfxVrsContext_Private));
    context->device = contextDescription->backendInterface.device;

    memcpy(&context->contextDescription, contextDescription, sizeof(FfxVrsContextDescription));

    context->constantBuffer.num32BitEntries = sizeof(VrsConstants) / sizeof(uint32_t);

    FfxErrorCode errorCode =
        context->contextDescription.backendInterface.fpCreateBackendContext(&context->contextDescription.backendInterface, &context->effectContextId);
    FFX_RETURN_ON_ERROR(errorCode == FFX_OK, errorCode);

    errorCode = context->contextDescription.backendInterface.fpGetDeviceCapabilities(
        &context->contextDescription.backendInterface, &context->deviceCapabilities);
    FFX_RETURN_ON_ERROR(errorCode == FFX_OK, errorCode);

    memset(context->srvResources, 0, sizeof(context->srvResources));

    errorCode = createPipelineState(context);
    FFX_RETURN_ON_ERROR(errorCode == FFX_OK, errorCode);

    return FFX_OK;
}

FFX_API FfxErrorCode ffxVrsContextCreate(FfxVrsContext* context, const FfxVrsContextDescription* contextDescription)
{
    
    memset(context, 0, sizeof(FfxVrsContext));

    FFX_RETURN_ON_ERROR(context, FFX_ERROR_INVALID_POINTER);
    FFX_RETURN_ON_ERROR(contextDescription, FFX_ERROR_INVALID_POINTER);

    FFX_RETURN_ON_ERROR(contextDescription->backendInterface.fpGetDeviceCapabilities, FFX_ERROR_INCOMPLETE_INTERFACE);
    FFX_RETURN_ON_ERROR(contextDescription->backendInterface.fpCreateBackendContext, FFX_ERROR_INCOMPLETE_INTERFACE);
    FFX_RETURN_ON_ERROR(contextDescription->backendInterface.fpDestroyBackendContext, FFX_ERROR_INCOMPLETE_INTERFACE);

    if (contextDescription->backendInterface.scratchBuffer)
    {
        FFX_RETURN_ON_ERROR(contextDescription->backendInterface.scratchBufferSize, FFX_ERROR_INCOMPLETE_INTERFACE);
    }

    FFX_STATIC_ASSERT(sizeof(FfxVrsContext) >= sizeof(FfxVrsContext_Private));

    FfxVrsContext_Private* contextPrivate = (FfxVrsContext_Private*)(context);
    const FfxErrorCode     errorCode      = vrsCreate(contextPrivate, contextDescription);

    return errorCode;
}

static void scheduleDispatch(FfxVrsContext_Private*           context,
                             const FfxVrsDispatchDescription* params,
                             const FfxPipelineState*          pipeline,
                             uint32_t                         dispatchX,
                             uint32_t                         dispatchY,
                             uint32_t                         dispatchZ)
{
    FfxGpuJobDescription     dispatchJob   = {FFX_GPU_JOB_COMPUTE};

    for (uint32_t currentShaderResourceViewIndex = 0; currentShaderResourceViewIndex < pipeline->srvTextureCount; ++currentShaderResourceViewIndex)
    {
        const uint32_t            currentResourceId               = pipeline->srvTextureBindings[currentShaderResourceViewIndex].resourceIdentifier;
        const FfxResourceInternal currentResource                 = context->srvResources[currentResourceId];
        dispatchJob.computeJobDescriptor.srvTextures[currentShaderResourceViewIndex] = currentResource;
        wcscpy_s(dispatchJob.computeJobDescriptor.srvTextureNames[currentShaderResourceViewIndex],
                 pipeline->srvTextureBindings[currentShaderResourceViewIndex].name);
    }

    for (uint32_t currentUnorderedAccessViewIndex = 0; currentUnorderedAccessViewIndex < pipeline->uavTextureCount; ++currentUnorderedAccessViewIndex)
    {
        const uint32_t currentResourceId = pipeline->uavTextureBindings[currentUnorderedAccessViewIndex].resourceIdentifier;
        wcscpy_s(dispatchJob.computeJobDescriptor.uavTextureNames[currentUnorderedAccessViewIndex],
                 pipeline->uavTextureBindings[currentUnorderedAccessViewIndex].name);

        const FfxResourceInternal currentResource                     = context->uavResources[currentResourceId];
        dispatchJob.computeJobDescriptor.uavTextures[currentUnorderedAccessViewIndex] = currentResource;
        dispatchJob.computeJobDescriptor.uavTextureMips[currentUnorderedAccessViewIndex] = 0;
    }

    dispatchJob.computeJobDescriptor.dimensions[0] = dispatchX;
    dispatchJob.computeJobDescriptor.dimensions[1] = dispatchY;
    dispatchJob.computeJobDescriptor.dimensions[2] = dispatchZ;
    dispatchJob.computeJobDescriptor.pipeline      = *pipeline;

    wcscpy_s(dispatchJob.computeJobDescriptor.cbNames[0], pipeline->constantBufferBindings[0].name);
    dispatchJob.computeJobDescriptor.cbs[0] = context->constantBuffer;

    context->contextDescription.backendInterface.fpScheduleGpuJob(&context->contextDescription.backendInterface, &dispatchJob);
}

static FfxErrorCode vrsDispatch(FfxVrsContext_Private* context, const FfxVrsDispatchDescription* params)
{
    
    FfxCommandList commandList = params->commandList;

    context->contextDescription.backendInterface.fpRegisterResource(
        &context->contextDescription.backendInterface, &params->historyColor, context->effectContextId, &context->srvResources[FFX_VRS_RESOURCE_IDENTIFIER_INPUT_COLOR]);
    context->contextDescription.backendInterface.fpRegisterResource(
        &context->contextDescription.backendInterface, &params->motionVectors, context->effectContextId, &context->srvResources[FFX_VRS_RESOURCE_IDENTIFIER_INPUT_MOTIONVECTORS]);
    context->contextDescription.backendInterface.fpRegisterResource(
        &context->contextDescription.backendInterface, &params->output, context->effectContextId, &context->uavResources[FFX_VRS_RESOURCE_IDENTIFIER_VRSIMAGE_OUTPUT]);

    VrsConstants constants;

    constants.width                = params->renderSize.width;
    constants.height               = params->renderSize.height;
    constants.tileSize             = params->tileSize;
    constants.motionFactor         = params->motionFactor;
    constants.varianceCutoff       = params->varianceCutoff;
    constants.motionVectorScale[0] = params->motionVectorScale.x;
    constants.motionVectorScale[1] = params->motionVectorScale.y;

    uint32_t dispatchX;
    uint32_t dispatchY;
    uint32_t dispatchZ = 1;

    bool allowAdditionalVRSRates = context->contextDescription.flags & FFX_VRS_ALLOW_ADDITIONAL_SHADING_RATES;
    ffxVariableShadingGetDispatchInfo(params->renderSize, params->tileSize, allowAdditionalVRSRates, dispatchX, dispatchY);

    memcpy(&context->constantBuffer.data, &constants, sizeof(VrsConstants));
    scheduleDispatch(context, params, &context->pipelineImageGen, dispatchX, dispatchY, dispatchZ);

    context->contextDescription.backendInterface.fpExecuteGpuJobs(&context->contextDescription.backendInterface, commandList);

    context->contextDescription.backendInterface.fpUnregisterResources(&context->contextDescription.backendInterface, commandList, context->effectContextId);

    return FFX_OK;
}

FFX_API FfxErrorCode ffxVrsContextDispatch(FfxVrsContext* context, const FfxVrsDispatchDescription* dispatchDescription)
{
    
    FFX_RETURN_ON_ERROR(context, FFX_ERROR_INVALID_POINTER);
    FFX_RETURN_ON_ERROR(dispatchDescription, FFX_ERROR_INVALID_POINTER);

    FfxVrsContext_Private* contextPrivate = (FfxVrsContext_Private*)(context);

    FFX_RETURN_ON_ERROR(contextPrivate->device, FFX_ERROR_NULL_DEVICE);

    const FfxErrorCode errorCode = vrsDispatch(contextPrivate, dispatchDescription);
    return errorCode;

    return FFX_OK;
}

static FfxErrorCode vrsRelease(FfxVrsContext_Private* context)
{
    FFX_ASSERT(context);

    ffxSafeReleasePipeline(&context->contextDescription.backendInterface, &context->pipelineImageGen, context->effectContextId);

    context->srvResources[FFX_VRS_RESOURCE_IDENTIFIER_INPUT_COLOR]                     = {FFX_VRS_RESOURCE_IDENTIFIER_NULL};
    context->srvResources[FFX_VRS_RESOURCE_IDENTIFIER_INPUT_MOTIONVECTORS]             = {FFX_VRS_RESOURCE_IDENTIFIER_NULL};

    context->uavResources[FFX_VRS_RESOURCE_IDENTIFIER_VRSIMAGE_OUTPUT]                 = {FFX_VRS_RESOURCE_IDENTIFIER_NULL};

    context->contextDescription.backendInterface.fpDestroyBackendContext(&context->contextDescription.backendInterface, context->effectContextId);

    return FFX_OK;
}

FFX_API FfxErrorCode ffxVrsContextDestroy(FfxVrsContext* context)
{
    FFX_RETURN_ON_ERROR(context, FFX_ERROR_INVALID_POINTER);

    FfxVrsContext_Private* contextPrivate = (FfxVrsContext_Private*)(context);
    const FfxErrorCode     errorCode      = vrsRelease(contextPrivate);
    return errorCode;
}

FFX_API FfxErrorCode ffxVrsGetImageSizeFromeRenderResolution(
    uint32_t* imageWidth, uint32_t* imageHeight, uint32_t renderWidth, uint32_t renderHeight, uint32_t shadingRateImageTileSize)
{
    FFX_RETURN_ON_ERROR(renderWidth, FFX_ERROR_INVALID_POINTER);
    FFX_RETURN_ON_ERROR(renderHeight, FFX_ERROR_INVALID_POINTER);

    *imageWidth  = FFX_DIVIDE_ROUNDING_UP(renderWidth, shadingRateImageTileSize);
    *imageHeight = FFX_DIVIDE_ROUNDING_UP(renderHeight, shadingRateImageTileSize);

    return FFX_OK;
}