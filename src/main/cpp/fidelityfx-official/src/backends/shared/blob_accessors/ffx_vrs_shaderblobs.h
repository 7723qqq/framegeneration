#pragma once

#include "../ffx_shader_blobs.h"
#include <FidelityFX/host/ffx_vrs.h>
#include <stdint.h>

#if defined(__cplusplus)
extern "C" {
#endif 

FfxErrorCode vrsGetPermutationBlobByIndex(
    FfxVrsPass passId,
    uint32_t permutationOptions,
    FfxShaderBlob* outBlob);

FfxErrorCode vrsIsWave64(uint32_t permutationOptions, bool& isWave64);

#if defined(__cplusplus)
}
#endif