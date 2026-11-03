#pragma once

#include "../ffx_shader_blobs.h"
#include <FidelityFX/host/ffx_fsr2.h>
#include <stdint.h>

#if defined(__cplusplus)
extern "C" {
#endif 

FfxErrorCode fsr2GetPermutationBlobByIndex(
    FfxFsr2Pass passId,
    uint32_t permutationOptions,
    FfxShaderBlob* outBlob);

FfxErrorCode fsr2IsWave64(uint32_t permutationOptions, bool& isWave64);

#if defined(__cplusplus)
}
#endif