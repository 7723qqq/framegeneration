#pragma once

#include <stdint.h>
#include <FidelityFX/host/ffx_interface.h>

#if defined(__cplusplus)
extern "C" {
#endif 

struct FfxShaderBlob;

FfxErrorCode ffxGetPermutationBlobByIndex(FfxEffect effectId,
    FfxPass passId,
    FfxBindStage bindStage,
    uint32_t permutationOptions,
    FfxShaderBlob* outBlob);

FfxErrorCode ffxIsWave64(FfxEffect effectId, uint32_t permutationOptions, bool& isWave64);

#if defined(__cplusplus)
}
#endif