#pragma once

#include "../ffx_shader_blobs.h"
#include <FidelityFX/host/ffx_cas.h>
#include <stdint.h>

#if defined(__cplusplus)
extern "C" {
#endif  

FfxErrorCode casGetPermutationBlobByIndex(
    FfxCasPass passId, 
    uint32_t permutationOptions, 
    FfxShaderBlob* outBlob);

FfxErrorCode casIsWave64(uint32_t permutationOptions, bool& isWave64);

#if defined(__cplusplus)
}
#endif