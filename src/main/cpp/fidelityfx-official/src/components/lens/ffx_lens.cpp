#include <string.h>     
#include <cmath>        

#include <FidelityFX/host/ffx_lens.h>
#include <ffx_object_management.h>

#include "ffx_lens_private.h"

typedef struct ResourceBinding
{
    uint32_t    index;
    wchar_t     name[64];
}ResourceBinding;

static const ResourceBinding srvTextureBindingTable[] =
{
    {FFX_LENS_RESOURCE_IDENTIFIER_INPUT_TEXTURE,                   L"r_input_texture"},
};

static const ResourceBinding uavTextureBindingTable[] =
{
    {FFX_LENS_RESOURCE_IDENTIFIER_OUTPUT_TEXTURE,                  L"rw_output_texture"},
};

static const ResourceBinding cbResourceBindingTable[] =
{
    {FFX_LENS_CONSTANTBUFFER_IDENTIFIER_LENS,                      L"cbLens"},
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

static uint32_t getPipelinePermutationFlags(bool force64, bool fp16)
{
    
    uint32_t flags = 0;
    flags |= (force64) ? LENS_SHADER_PERMUTATION_FORCE_WAVE64 : 0;
    flags |= (fp16) ? LENS_SHADER_PERMUTATION_ALLOW_FP16 : 0;
    return flags;
}

static FfxErrorCode createPipelineStates(FfxLensContext_Private* context)
{
    FFX_ASSERT(context);

    FfxPipelineDescription pipelineDescription = {};
    pipelineDescription.contextFlags = context->contextDescription.flags;

    pipelineDescription.samplerCount  = 1;
    FfxSamplerDescription samplerDesc = {FFX_FILTER_TYPE_MINMAGMIP_LINEAR, FFX_ADDRESS_MODE_CLAMP, FFX_ADDRESS_MODE_CLAMP, FFX_ADDRESS_MODE_CLAMP, FFX_BIND_COMPUTE_SHADER_STAGE};
    pipelineDescription.samplers      = &samplerDesc;

    pipelineDescription.rootConstantBufferCount = 1;
    FfxRootConstantDescription rootConstantDesc = {sizeof(LensConstants) / sizeof(uint32_t), FFX_BIND_COMPUTE_SHADER_STAGE};
    pipelineDescription.rootConstants           = &rootConstantDesc;

    FfxDeviceCapabilities capabilities;
    context->contextDescription.backendInterface.fpGetDeviceCapabilities(&context->contextDescription.backendInterface, &capabilities);

    bool haveShaderModel66 = capabilities.minimumSupportedShaderModel >= FFX_SHADER_MODEL_6_6;
    bool supportedFP16 = capabilities.fp16Supported;
    bool canForceWave64 = false;

    const uint32_t waveLaneCountMin = capabilities.waveLaneCountMin;
    const uint32_t waveLaneCountMax = capabilities.waveLaneCountMax;
    if (waveLaneCountMin == 32 && waveLaneCountMax == 64)
        canForceWave64 = haveShaderModel66;
    else
        canForceWave64 = false;

    bool useFP16 = context->contextDescription.floatPrecision == FfxLensFloatPrecision::FFX_LENS_FLOAT_PRECISION_16BIT;

    wcscpy_s(pipelineDescription.name, L"LENS-MAIN");
    FFX_VALIDATE(context->contextDescription.backendInterface.fpCreatePipeline(&context->contextDescription.backendInterface, FFX_EFFECT_LENS, FFX_LENS_PASS_MAIN_PASS,
        getPipelinePermutationFlags(canForceWave64, supportedFP16 && useFP16),
        &pipelineDescription, context->effectContextId, &context->pipelineLens));

    patchResourceBindings(&context->pipelineLens);

    return FFX_OK;
}

static void scheduleDispatch(FfxLensContext_Private* context, const FfxLensDispatchDescription* params, const FfxPipelineState* pipeline, uint32_t dispatchX, uint32_t dispatchY, uint32_t dispatchZ)
{
    FfxGpuJobDescription dispatchJob = {FFX_GPU_JOB_COMPUTE};

    for (uint32_t currentShaderResourceViewIndex = 0; currentShaderResourceViewIndex < pipeline->srvTextureCount; ++currentShaderResourceViewIndex) {

        const uint32_t currentResourceId = pipeline->srvTextureBindings[currentShaderResourceViewIndex].resourceIdentifier;
        const FfxResourceInternal currentResource = context->srvResources[currentResourceId];
        dispatchJob.computeJobDescriptor.srvTextures[currentShaderResourceViewIndex] = currentResource;
        wcscpy_s(dispatchJob.computeJobDescriptor.srvTextureNames[currentShaderResourceViewIndex],
                 pipeline->srvTextureBindings[currentShaderResourceViewIndex].name);
    }

    uint32_t uavEntry = 0;  
    for (uint32_t currentUnorderedAccessViewIndex = 0; currentUnorderedAccessViewIndex < pipeline->uavTextureCount; ++currentUnorderedAccessViewIndex) {

        uint32_t numBindings = pipeline->uavTextureBindings[currentUnorderedAccessViewIndex].bindCount;
        uint32_t currentResourceId = pipeline->uavTextureBindings[currentUnorderedAccessViewIndex].resourceIdentifier;
        wcscpy_s(dispatchJob.computeJobDescriptor.uavTextureNames[currentUnorderedAccessViewIndex],
                 pipeline->uavTextureBindings[currentUnorderedAccessViewIndex].name);

        const FfxResourceInternal currentResource = context->uavResources[currentResourceId];
        dispatchJob.computeJobDescriptor.uavTextures[uavEntry] = currentResource;
        dispatchJob.computeJobDescriptor.uavTextureMips[uavEntry] = 0;

        ++uavEntry;
    }

    dispatchJob.computeJobDescriptor.dimensions[0] = dispatchX;
    dispatchJob.computeJobDescriptor.dimensions[1] = dispatchY;
    dispatchJob.computeJobDescriptor.dimensions[2] = dispatchZ;
    dispatchJob.computeJobDescriptor.pipeline      = *pipeline;

    wcscpy_s(dispatchJob.computeJobDescriptor.cbNames[0], pipeline->constantBufferBindings[0].name);
    dispatchJob.computeJobDescriptor.cbs[0] = context->constantBuffer;

    context->contextDescription.backendInterface.fpScheduleGpuJob(&context->contextDescription.backendInterface, &dispatchJob);
}

static FfxErrorCode lensDispatch(FfxLensContext_Private* context, const FfxLensDispatchDescription* params)
{
    
    FfxCommandList commandList = params->commandList;

    context->contextDescription.backendInterface.fpRegisterResource(&context->contextDescription.backendInterface, &params->resource, context->effectContextId, &context->srvResources[FFX_LENS_RESOURCE_IDENTIFIER_INPUT_TEXTURE]);

    context->contextDescription.backendInterface.fpRegisterResource(&context->contextDescription.backendInterface, &params->resourceOutput, context->effectContextId, &context->uavResources[FFX_LENS_RESOURCE_IDENTIFIER_OUTPUT_TEXTURE]);

    FfxResourceDescription desc = context->contextDescription.backendInterface.fpGetResourceDescription(&context->contextDescription.backendInterface, context->srvResources[FFX_LENS_RESOURCE_IDENTIFIER_INPUT_TEXTURE]);
    static const int threadGroupWorkRegionDim = 8;
    int      dispatchX = FFX_DIVIDE_ROUNDING_UP(params->renderSize.width, threadGroupWorkRegionDim);
    int      dispatchY = FFX_DIVIDE_ROUNDING_UP(params->renderSize.height, threadGroupWorkRegionDim);
    uint32_t dispatchZ = desc.depth;

    LensConstants lensConst = {};
    lensConst.grainScale  = params->grainScale;
    lensConst.grainAmount = params->grainAmount;
    lensConst.grainSeed   = params->grainSeed;
    lensConst.center[0]   = params->renderSize.width / 2;
    lensConst.center[1]   = params->renderSize.height / 2;
    lensConst.chromAb     = params->chromAb;
    lensConst.vignette    = params->vignette;

    memcpy(&context->constantBuffer.data, &lensConst, sizeof(LensConstants));
    scheduleDispatch(context, params, &context->pipelineLens, dispatchX, dispatchY, dispatchZ);

    context->contextDescription.backendInterface.fpExecuteGpuJobs(&context->contextDescription.backendInterface, commandList);

    context->contextDescription.backendInterface.fpUnregisterResources(&context->contextDescription.backendInterface, commandList, context->effectContextId);

    return FFX_OK;
}

static FfxErrorCode lensCreate(FfxLensContext_Private* context, const FfxLensContextDescription* contextDescription)
{
    FFX_ASSERT(context);
    FFX_ASSERT(contextDescription);

    memset(context, 0, sizeof(FfxLensContext_Private));
    context->device = contextDescription->backendInterface.device;

    memcpy(&context->contextDescription, contextDescription, sizeof(FfxLensContextDescription));

    context->constantBuffer.num32BitEntries = sizeof(LensConstants) / sizeof(uint32_t);

    FfxErrorCode errorCode = context->contextDescription.backendInterface.fpCreateBackendContext(&context->contextDescription.backendInterface, &context->effectContextId);
    FFX_RETURN_ON_ERROR(errorCode == FFX_OK, errorCode);

    errorCode = context->contextDescription.backendInterface.fpGetDeviceCapabilities(&context->contextDescription.backendInterface, &context->deviceCapabilities);
    FFX_RETURN_ON_ERROR(errorCode == FFX_OK, errorCode);

    memset(context->srvResources, 0, sizeof(context->srvResources));

    memcpy(context->uavResources, context->srvResources, sizeof(context->srvResources));

    errorCode = createPipelineStates(context);
    FFX_RETURN_ON_ERROR(errorCode == FFX_OK, errorCode);

    return FFX_OK;
}

static FfxErrorCode lensRelease(FfxLensContext_Private* context)
{
    FFX_ASSERT(context);

    ffxSafeReleasePipeline(&context->contextDescription.backendInterface, &context->pipelineLens, context->effectContextId);

    context->srvResources[FFX_LENS_RESOURCE_IDENTIFIER_INPUT_TEXTURE]  = { FFX_LENS_RESOURCE_IDENTIFIER_NULL };
    context->uavResources[FFX_LENS_RESOURCE_IDENTIFIER_OUTPUT_TEXTURE] = { FFX_LENS_RESOURCE_IDENTIFIER_NULL };

    ffxSafeReleaseCopyResource(&context->contextDescription.backendInterface, context->srvResources[FFX_LENS_RESOURCE_IDENTIFIER_INPUT_TEXTURE], context->effectContextId);
    ffxSafeReleaseResource(&context->contextDescription.backendInterface, context->srvResources[FFX_LENS_RESOURCE_IDENTIFIER_INPUT_TEXTURE], context->effectContextId);

    context->contextDescription.backendInterface.fpDestroyBackendContext(&context->contextDescription.backendInterface, context->effectContextId);

    return FFX_OK;
}

FfxErrorCode ffxLensContextCreate(FfxLensContext* context, const FfxLensContextDescription* contextDescription)
{
    
    memset(context, 0, sizeof(FfxLensContext));

    FFX_RETURN_ON_ERROR(context, FFX_ERROR_INVALID_POINTER);
    FFX_RETURN_ON_ERROR(contextDescription, FFX_ERROR_INVALID_POINTER);

    FFX_RETURN_ON_ERROR(contextDescription->backendInterface.fpGetDeviceCapabilities, FFX_ERROR_INCOMPLETE_INTERFACE);
    FFX_RETURN_ON_ERROR(contextDescription->backendInterface.fpCreateBackendContext, FFX_ERROR_INCOMPLETE_INTERFACE);
    FFX_RETURN_ON_ERROR(contextDescription->backendInterface.fpDestroyBackendContext, FFX_ERROR_INCOMPLETE_INTERFACE);

    if (contextDescription->backendInterface.scratchBuffer) {

        FFX_RETURN_ON_ERROR(contextDescription->backendInterface.scratchBufferSize, FFX_ERROR_INCOMPLETE_INTERFACE);
    }

    FFX_STATIC_ASSERT(sizeof(FfxLensContext) >= sizeof(FfxLensContext_Private));

    FfxLensContext_Private* contextPrivate = (FfxLensContext_Private*)(context);
    const FfxErrorCode errorCode = lensCreate(contextPrivate, contextDescription);

    return errorCode;
}

FfxErrorCode ffxLensContextDestroy(FfxLensContext* context)
{
    FFX_RETURN_ON_ERROR(context, FFX_ERROR_INVALID_POINTER);

    FfxLensContext_Private* contextPrivate = (FfxLensContext_Private*)(context);
    const FfxErrorCode errorCode = lensRelease(contextPrivate);
    return errorCode;
}

FfxErrorCode ffxLensContextDispatch(FfxLensContext* context, const FfxLensDispatchDescription* dispatchDescription)
{
    
    FFX_RETURN_ON_ERROR(context, FFX_ERROR_INVALID_POINTER);
    FFX_RETURN_ON_ERROR(dispatchDescription, FFX_ERROR_INVALID_POINTER);

    FfxLensContext_Private* contextPrivate = (FfxLensContext_Private*)(context);

    FFX_RETURN_ON_ERROR(contextPrivate->device, FFX_ERROR_NULL_DEVICE);

    const FfxErrorCode errorCode = lensDispatch(contextPrivate, dispatchDescription);
    return errorCode;

    return FFX_OK;
}