#include <FidelityFX/host/ffx_util.h>
#include "ffx_classifier_shaderblobs.h"
#include "classifier/ffx_classifier_private.h"

#include <ffx_classifier_shadows_pass_permutations.h>
#include <ffx_classifier_reflections_pass_permutations.h>

#include <ffx_classifier_shadows_pass_wave64_permutations.h>
#include <ffx_classifier_reflections_pass_wave64_permutations.h>

#include <ffx_classifier_shadows_pass_16bit_permutations.h>
#include <ffx_classifier_reflections_pass_16bit_permutations.h>

#include <ffx_classifier_shadows_pass_wave64_16bit_permutations.h>
#include <ffx_classifier_reflections_pass_wave64_16bit_permutations.h>

#include <string.h> 

#if defined(POPULATE_PERMUTATION_KEY)
#undef POPULATE_PERMUTATION_KEY
#endif 
#define POPULATE_PERMUTATION_KEY(options, key)                                                                   \
    key.index = 0;                                                                                               \
    key.FFX_CLASSIFIER_OPTION_INVERTED_DEPTH = FFX_CONTAINS_FLAG(options, CLASSIFIER_SHADER_PERMUTATION_DEPTH_INVERTED);      \
if(FFX_CONTAINS_FLAG(options, CLASSIFIER_SHADER_PERMUTATION_CLASSIFY_BY_NORMALS)) \
    key.FFX_CLASSIFIER_OPTION_CLASSIFIER_MODE = 0;      \
else if(FFX_CONTAINS_FLAG(options, CLASSIFIER_SHADER_PERMUTATION_CLASSIFY_BY_CASCADES)) \
    key.FFX_CLASSIFIER_OPTION_CLASSIFIER_MODE = 1;      \

static FfxShaderBlob classifierGetPassClassifierPermutationBlobByIndex(uint32_t permutationOptions, bool isWave64, bool is16bit)
{

    ffx_classifier_shadows_pass_PermutationKey key;
    POPULATE_PERMUTATION_KEY(permutationOptions, key);

    if (isWave64)
    {
        const int32_t tableIndex = g_ffx_classifier_shadows_pass_wave64_16bit_IndirectionTable[key.index];
        return POPULATE_SHADER_BLOB_FFX(g_ffx_classifier_shadows_pass_wave64_16bit_PermutationInfo, tableIndex);

    }
    else
    {
        const int32_t tableIndex = g_ffx_classifier_shadows_pass_16bit_IndirectionTable[key.index];
        return POPULATE_SHADER_BLOB_FFX(g_ffx_classifier_shadows_pass_16bit_PermutationInfo, tableIndex);

    }
}

static FfxShaderBlob classifierGetPassReflectionsPermutationBlobByIndex(uint32_t permutationOptions, bool isWave64, bool is16bit)
{

    ffx_classifier_reflections_pass_PermutationKey key;
    POPULATE_PERMUTATION_KEY(permutationOptions, key);

    if (isWave64) {

        if (is16bit) {

            const int32_t tableIndex = g_ffx_classifier_reflections_pass_wave64_16bit_IndirectionTable[key.index];
            return POPULATE_SHADER_BLOB_FFX(g_ffx_classifier_reflections_pass_wave64_16bit_PermutationInfo, tableIndex);
        }
        else {

            const int32_t tableIndex = g_ffx_classifier_reflections_pass_wave64_IndirectionTable[key.index];
            return POPULATE_SHADER_BLOB_FFX(g_ffx_classifier_reflections_pass_wave64_PermutationInfo, tableIndex);
        }
    }
    else {

        if (is16bit) {

            const int32_t tableIndex = g_ffx_classifier_reflections_pass_16bit_IndirectionTable[key.index];
            return POPULATE_SHADER_BLOB_FFX(g_ffx_classifier_reflections_pass_16bit_PermutationInfo, tableIndex);
        }
        else {

            const int32_t tableIndex = g_ffx_classifier_reflections_pass_IndirectionTable[key.index];
            return POPULATE_SHADER_BLOB_FFX(g_ffx_classifier_reflections_pass_PermutationInfo, tableIndex);
        }
    }
}

FfxErrorCode classifierGetPermutationBlobByIndex(
    FfxClassifierPass passId,
    uint32_t permutationOptions,
    FfxShaderBlob* outBlob) {

    bool isWave64 = FFX_CONTAINS_FLAG(permutationOptions, CLASSIFIER_SHADER_PERMUTATION_FORCE_WAVE64);
    bool is16bit = FFX_CONTAINS_FLAG(permutationOptions, CLASSIFIER_SHADER_PERMUTATION_ALLOW_FP16);

    switch (passId) {

        case FFX_CLASSIFIER_SHADOW_PASS_CLASSIFIER:
        {
            FfxShaderBlob blob = classifierGetPassClassifierPermutationBlobByIndex(permutationOptions, isWave64, is16bit);
            memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
            return FFX_OK;
        }

        case FFX_CLASSIFIER_REFLECTION_PASS_TILE_CLASSIFIER:
        {
            FfxShaderBlob blob = classifierGetPassReflectionsPermutationBlobByIndex(permutationOptions, isWave64, is16bit);
            memcpy(outBlob, &blob, sizeof(FfxShaderBlob));
            return FFX_OK;
        }

        default:
            FFX_ASSERT_FAIL("Should never reach here.");
            break;
    }

    memset(&outBlob, 0, sizeof(FfxShaderBlob));
    return FFX_OK;
}

FfxErrorCode classifierIsWave64(uint32_t permutationOptions, bool& isWave64)
{
    isWave64 = FFX_CONTAINS_FLAG(permutationOptions, CLASSIFIER_SHADER_PERMUTATION_FORCE_WAVE64);
    return FFX_OK;
}