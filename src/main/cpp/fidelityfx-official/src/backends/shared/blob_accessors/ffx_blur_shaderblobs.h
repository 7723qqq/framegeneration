#pragma once

#include "../ffx_shader_blobs.h"
#include <FidelityFX/host/ffx_blur.h>
#include <stdint.h>

#if defined(__cplusplus)
extern "C" {
#endif 

FfxErrorCode blurGetPermutationBlobByIndex(
    FfxBlurPass passId,
    uint32_t permutationOptions,
    FfxShaderBlob* outBlob);

FfxErrorCode blurIsWave64(uint32_t permutationOptions, bool& isWave64);

#if defined(__cplusplus)
}
#endif