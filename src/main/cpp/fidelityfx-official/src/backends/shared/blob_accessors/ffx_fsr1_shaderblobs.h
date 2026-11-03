#pragma once

#include "../ffx_shader_blobs.h"
#include <FidelityFX/host/ffx_fsr1.h>
#include <stdint.h>

#if defined(__cplusplus)
extern "C" {
#endif 

FfxErrorCode fsr1GetPermutationBlobByIndex(
    FfxFsr1Pass passId,
    uint32_t permutationOptions,
    FfxShaderBlob* outBlob);

FfxErrorCode fsr1IsWave64(uint32_t permutationOptions, bool& isWave64);

#if defined(__cplusplus)
}
#endif