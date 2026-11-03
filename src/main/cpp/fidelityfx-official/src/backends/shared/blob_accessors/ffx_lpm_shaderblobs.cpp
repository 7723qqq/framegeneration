#include <FidelityFX/host/ffx_util.h>
#include "ffx_lpm_shaderblobs.h"
#include "lpm/ffx_lpm_private.h"

#include <ffx_lpm_filter_pass_permutations.h>
#include <ffx_lpm_filter_pass_wave64_permutations.h>
#include <ffx_lpm_filter_pass_16bit_permutations.h>
#include <ffx_lpm_filter_pass_wave64_16bit_permutations.h>

#include <string.h> 

#if defined(POPULATE_PERMUTATION_KEY)
#undef POPULATE_PERMUTATION_KEY
#endif 
#define POPULATE_PERMUTATION_KEY(options, key)                                                                              \
key.index = 0;

static FfxShaderBlob lpmGetFilterPermutationBlobByIndex(uint32_t permutationOptions, bool isWave64, bool is16bit)
{

    ffx_lpm_filter_pass_PermutationKey key;
    POPULATE_PERMUTATION_KEY(permutationOptions, key);

    if (isWave64) {
        if (is16bit) {

            const int32_t tableIndex = g_ffx_lpm_filter_pass_wave64_16bit_IndirectionTable[key.index];
            return POPULATE_SHADER_BLOB_FFX(g_ffx_lpm_filter_pass_wave64_16bit_PermutationInfo, tableIndex);
        } else {

            const int32_t tableIndex = g_ffx_lpm_filter_pass_wave64_IndirectionTable[key.index];
            return POPULATE_SHADER_BLOB_FFX(g_ffx_lpm_filter_pass_wave64_PermutationInfo, tableIndex);
        }
    } else {
        if (is16bit) {
            const int32_t tableIndex = g_ffx_lpm_filter_pass_16bit_IndirectionTable[key.index];
            return POPULATE_SHADER_BLOB_FFX(g_ffx_lpm_filter_pass_16bit_PermutationInfo, tableIndex);
        } else {

            const int32_t tableIndex = g_ffx_lpm_filter_pass_IndirectionTable[key.index];
            return POPULATE_SHADER_BLOB_FFX(g_ffx_lpm_filter_pass_PermutationInfo, tableIndex);
        }
    }
}

FfxErrorCode lpmGetPermutationBlobByIndex(
    FfxLpmPass passId,
    uint32_t permutationOptions,
    FfxShaderBlob* outBlob) {

    bool isWave64 = FFX_CONTAINS_FLAG(permutationOptions, LPM_SHADER_PERMUTATION_FORCE_WAVE64);
    bool is16bit  = FFX_CONTAINS_FLAG(permutationOptions, LPM_SHADER_PERMUTATION_ALLOW_FP16);

    switch (passId) {

        case FFX_LPM_PASS_FILTER:
        {
            FfxShaderBlob blob = lpmGetFilterPermutationBlobByIndex(permutationOptions, isWave64, is16bit);
            memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
            return FFX_OK;
        }

        default:
            FFX_ASSERT_FAIL("Should never reach here.");
            break;
    }

    memset(outBlob, 0, sizeof(FfxShaderBlob));
    return FFX_OK;
}

FfxErrorCode lpmIsWave64(uint32_t permutationOptions, bool& isWave64)
{
    isWave64 = FFX_CONTAINS_FLAG(permutationOptions, LPM_SHADER_PERMUTATION_FORCE_WAVE64);
    return FFX_OK;
}