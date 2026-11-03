#pragma once

#include "../ffx_shader_blobs.h"
#include <FidelityFX/host/ffx_opticalflow.h>
#include <stdint.h>

#if defined(__cplusplus)
extern "C" {
#endif 

FfxErrorCode opticalflowGetPermutationBlobByIndex(
    FfxOpticalflowPass passId,
    uint32_t permutationOptions,
    FfxShaderBlob* outBlob);

#if defined(__cplusplus)
}
#endif