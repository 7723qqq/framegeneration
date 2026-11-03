#pragma once

#include "../ffx_shader_blobs.h"
#include <FidelityFX/host/ffx_denoiser.h>
#include <stdint.h>

#if defined(__cplusplus)
extern "C" {
#endif 

FfxErrorCode denoiserGetPermutationBlobByIndex(
    FfxDenoiserPass passId,
    uint32_t permutationOptions,
    FfxShaderBlob* outBlob);

FfxErrorCode denoiserIsWave64(uint32_t permutationOptions, bool& isWave64);

#if defined(__cplusplus)
}
#endif