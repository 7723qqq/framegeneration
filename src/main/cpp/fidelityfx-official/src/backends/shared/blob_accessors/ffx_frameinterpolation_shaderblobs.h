#pragma once

#include "../ffx_shader_blobs.h"
#include <FidelityFX/host/ffx_frameinterpolation.h>
#include <stdint.h>

#if defined(__cplusplus)
extern "C" {
#endif 

FfxErrorCode frameInterpolationGetPermutationBlobByIndex(
    FfxFrameInterpolationPass passId, 
    FfxBindStage stageId,
    uint32_t permutationOptions,
    FfxShaderBlob* outBlob);

#if defined(__cplusplus)
}
#endif