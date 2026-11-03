#pragma once
#include <FidelityFX/gpu/blur/ffx_blur_resources.h>

typedef enum BlurShaderPermutationOptions
{
    BLUR_SHADER_PERMUTATION_3x3_KERNEL   = (1 << 0),  
    BLUR_SHADER_PERMUTATION_5x5_KERNEL   = (1 << 1),  
    BLUR_SHADER_PERMUTATION_7x7_KERNEL   = (1 << 2),  
    BLUR_SHADER_PERMUTATION_9x9_KERNEL   = (1 << 3),  
    BLUR_SHADER_PERMUTATION_11x11_KERNEL = (1 << 4),  
    BLUR_SHADER_PERMUTATION_13x13_KERNEL = (1 << 5),  
    BLUR_SHADER_PERMUTATION_15x15_KERNEL = (1 << 6),  
    BLUR_SHADER_PERMUTATION_17x17_KERNEL = (1 << 7),  
    BLUR_SHADER_PERMUTATION_19x19_KERNEL = (1 << 8),  
    BLUR_SHADER_PERMUTATION_21x21_KERNEL = (1 << 9),  
    BLUR_SHADER_PERMUTATION_FORCE_WAVE64 = (1 << 10),  
    BLUR_SHADER_PERMUTATION_ALLOW_FP16   = (1 << 11),  
    BLUR_SHADER_PERMUTATION_KERNEL_0     = (1 << 12),  
    BLUR_SHADER_PERMUTATION_KERNEL_1     = (1 << 13),  
    BLUR_SHADER_PERMUTATION_KERNEL_2     = (1 << 14),  
} BlurShaderPermutationOptions;

typedef struct BlurConstants
{
    uint32_t width; 
    uint32_t height; 
} BlurConstants;

struct FfxBlurContextDescription;
struct FfxDeviceCapabilities;
struct FfxPipelineState;
struct FfxResource;

typedef struct FfxBlurContext_Private
{
    FfxBlurContextDescription contextDescription;
    FfxUInt32                 effectContextId;
    FfxConstantBuffer         blurConstants;
    FfxDevice                 device;
    FfxDeviceCapabilities     deviceCapabilities;
    FfxUInt32                 numKernelSizes;
    FfxPipelineState*         pBlurPipelines;
    FfxResourceInternal       srvResources[FFX_BLUR_RESOURCE_IDENTIFIER_COUNT];
    FfxResourceInternal       uavResources[FFX_BLUR_RESOURCE_IDENTIFIER_COUNT];
} FfxBlurContext_Private;