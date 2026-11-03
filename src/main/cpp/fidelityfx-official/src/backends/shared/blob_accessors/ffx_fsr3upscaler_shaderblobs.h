#pragma once

#include "../ffx_shader_blobs.h"
#include <FidelityFX/host/ffx_fsr3upscaler.h>
#include <stdint.h>

#if defined(__cplusplus)
extern "C" {
#endif 

FfxErrorCode fsr3UpscalerGetPermutationBlobByIndex(
    FfxFsr3UpscalerPass passId,
    uint32_t permutationOptions,
    FfxShaderBlob* outBlob);

#if defined(__cplusplus)
}
#endif