$tmpl = "// STUB permutation header - no compiled shader available
#ifndef FFX_STUB_{G}_H
#define FFX_STUB_{G}_H
typedef union {B}_PermutationKey {
    struct {
        uint32_t FFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH : 1;
    };
    uint32_t index;
} {B}_PermutationKey;
typedef struct {B}_PermutationInfo {
    const uint32_t       blobSize;
    const unsigned char* blobData;
    const uint32_t  numConstantBuffers; const char**    constantBufferNames; const uint32_t* constantBufferBindings; const uint32_t* constantBufferCounts; const uint32_t* constantBufferSpaces;
    const uint32_t  numSRVTextures;     const char**    srvTextureNames;     const uint32_t* srvTextureBindings;     const uint32_t* srvTextureCounts;     const uint32_t* srvTextureSpaces;
    const uint32_t  numUAVTextures;     const char**    uavTextureNames;     const uint32_t* uavTextureBindings;     const uint32_t* uavTextureCounts;     const uint32_t* uavTextureSpaces;
    const uint32_t  numSRVBuffers;      const char**    srvBufferNames;      const uint32_t* srvBufferBindings;      const uint32_t* srvBufferCounts;      const uint32_t* srvBufferSpaces;
    const uint32_t  numUAVBuffers;      const char**    uavBufferNames;      const uint32_t* uavBufferBindings;      const uint32_t* uavBufferCounts;      const uint32_t* uavBufferSpaces;
    const uint32_t  numSamplers;        const char**    samplerNames;        const uint32_t* samplerBindings;        const uint32_t* samplerCounts;        const uint32_t* samplerSpaces;
    const uint32_t  numRTAccelerationStructures; const char** rtAccelerationStructureNames; const uint32_t* rtAccelerationStructureBindings; const uint32_t* rtAccelerationStructureCounts; const uint32_t* rtAccelerationStructureSpaces;
} {B}_PermutationInfo;
static const uint32_t g_{B}_IndirectionTable[] = { 0 };
static const {B}_PermutationInfo g_{B}_PermutationInfo[] = { { 0, 0, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0, 0,0,0,0,0 } };
#endif
"
$d = "$PSScriptRoot\src\main\cpp\fidelityfx-official\src\backends\shared\blob_accessors"

$data = @(
    @{name="ffx_frameinterpolation_compute_game_vector_field_inainting_pyramid_pass_16bit_permutations.h"; b="ffx_frameinterpolation_compute_game_vector_field_inainting_pyramid_pass_16bit"; g="FFX_FRAMEINTERPOLATION_COMPUTE_GAME_VECTOR_FIELD_INAINTING_PYRAMID_PASS_16BIT"},
    @{name="ffx_frameinterpolation_compute_game_vector_field_inainting_pyramid_pass_wave64_16bit_permutations.h"; b="ffx_frameinterpolation_compute_game_vector_field_inainting_pyramid_pass_wave64_16bit"; g="FFX_FRAMEINTERPOLATION_COMPUTE_GAME_VECTOR_FIELD_INAINTING_PYRAMID_PASS_WAVE64_16BIT"},
    @{name="ffx_frameinterpolation_Compute_inainting_pyramid_pass_permutations.h"; b="ffx_frameinterpolation_Compute_inainting_pyramid_pass"; g="FFX_FRAMEINTERPOLATION_COMPUTE_INAINTING_PYRAMID_PASS"},
    @{name="ffx_frameinterpolation_Compute_inainting_pyramid_pass_wave64_permutations.h"; b="ffx_frameinterpolation_Compute_inainting_pyramid_pass_wave64"; g="FFX_FRAMEINTERPOLATION_COMPUTE_INAINTING_PYRAMID_PASS_WAVE64"},
    @{name="ffx_frameinterpolation_Compute_inainting_pyramid_pass_16bit_permutations.h"; b="ffx_frameinterpolation_Compute_inainting_pyramid_pass_16bit"; g="FFX_FRAMEINTERPOLATION_COMPUTE_INAINTING_PYRAMID_PASS_16BIT"},
    @{name="ffx_frameinterpolation_Compute_inainting_pyramid_pass_wave64_16bit_permutations.h"; b="ffx_frameinterpolation_Compute_inainting_pyramid_pass_wave64_16bit"; g="FFX_FRAMEINTERPOLATION_COMPUTE_INAINTING_PYRAMID_PASS_WAVE64_16BIT"}
)

foreach ($item in $data) {
    $content = $tmpl.Replace("{B}", $item.b).Replace("{G}", $item.g)
    $path = Join-Path $d $item.name
    [System.IO.File]::WriteAllText($path, $content)
    Write-Host ("  created: {0}" -f $item.name)
}
Write-Host "Done."
