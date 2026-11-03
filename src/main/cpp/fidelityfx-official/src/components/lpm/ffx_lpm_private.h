#pragma once
#include <FidelityFX/gpu/lpm/ffx_lpm_resources.h>

typedef enum LpmShaderPermutationOptions
{
    LPM_SHADER_PERMUTATION_FORCE_WAVE64             = (1 << 1),  
    LPM_SHADER_PERMUTATION_ALLOW_FP16               = (1 << 2),  
} LpmShaderPermutationOptions;

typedef struct LpmConstants
{
    FfxUInt32 ctl[24 * 4];  
    FfxUInt32 shoulder;     
    FfxUInt32 con;          
    FfxUInt32 soft;         
    FfxUInt32 con2;         
    FfxUInt32 clip;         
    FfxUInt32 scaleOnly;    
    FfxUInt32 pad[2];       
} LpmConstants;

struct FfxLpmContextDescription;
struct FfxDeviceCapabilities;
struct FfxPipelineState;
struct FfxResource;

typedef struct FfxLpmContext_Private
{
    FfxLpmContextDescription    contextDescription;
    FfxUInt32                   effectContextId;
    LpmConstants                constants;
    FfxDevice                   device;
    FfxDeviceCapabilities       deviceCapabilities;
    FfxConstantBuffer           constantBuffer;

    FfxPipelineState            pipelineLPMFilter;

    FfxResourceInternal srvResources[FFX_LPM_RESOURCE_IDENTIFIER_COUNT];
    FfxResourceInternal uavResources[FFX_LPM_RESOURCE_IDENTIFIER_COUNT];

} FfxSpdContext_Private;