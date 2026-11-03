$ErrorActionPreference = "Stop"
$base = "$PSScriptRoot\src\main\cpp\fidelityfx-official\src\backends\shared\blob_accessors"
if (-not (Test-Path $base)) { Write-Host "Directory not found: $base"; exit 1 }

function global:New-Stub([string]$fname, [string]$basename, [string]$guard, [string]$bitfield) {
    $tmpl = "// STUB permutation header - no compiled shader available
#ifndef FFX_STUB_{G}_H
#define FFX_STUB_{G}_H
typedef union {B}_PermutationKey {
    struct {
$bitfield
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
    $content = $tmpl.Replace("{B}", $basename).Replace("{G}", $guard) -replace "\$bitfield", $bitfield
    $out = Join-Path $base $fname
    [System.IO.File]::WriteAllText($out, $content)
    Write-Host ("  + {0}" -f $fname)
}

$variants = @("", "_wave64", "_16bit", "_wave64_16bit")

function Write-PassVariants([string[]]$passes, [string]$guardPrefix, [string]$bitfield) {
    foreach ($p in $passes) {
        foreach ($v in $variants) {
            $fname = "{0}{1}_permutations.h" -f $p, $v
            $basename = "{0}{1}" -f $p, $v
    $safeName = $basename -replace "[^a-zA-Z0-9]", "_"
    $guard = ("FFX_STUB_" + $safeName + "_H").ToUpper() -replace "_+H$", "_H" -replace "__+", "_"
    New-Stub $fname $basename $guard $bitfield
        }
    }
}

# FSR3 Upscaler: 6 bits used by the POPULATE_PERMUTATION_KEY macro
$fsr3bits = @(
    "        uint32_t FFX_FSR3UPSCALER_OPTION_REPROJECT_USE_LANCZOS_TYPE : 1;",
    "        uint32_t FFX_FSR3UPSCALER_OPTION_HDR_COLOR_INPUT : 1;",
    "        uint32_t FFX_FSR3UPSCALER_OPTION_LOW_RESOLUTION_MOTION_VECTORS : 1;",
    "        uint32_t FFX_FSR3UPSCALER_OPTION_JITTERED_MOTION_VECTORS : 1;",
    "        uint32_t FFX_FSR3UPSCALER_OPTION_INVERTED_DEPTH : 1;",
    "        uint32_t FFX_FSR3UPSCALER_OPTION_APPLY_SHARPENING : 1;"
)
$fsr3bitfield = ($fsr3bits -join "`n")

Write-Host "Generating FSR3 upscaler stubs..."
Write-PassVariants @(
    "ffx_fsr3upscaler_autogen_reactive_pass",
    "ffx_fsr3upscaler_accumulate_pass",
    "ffx_fsr3upscaler_compute_luminance_pyramid_pass",
    "ffx_fsr3upscaler_depth_clip_pass",
    "ffx_fsr3upscaler_lock_pass",
    "ffx_fsr3upscaler_reconstruct_previous_depth_pass",
    "ffx_fsr3upscaler_rcas_pass"
) "FFX_FSR3UPSCALER" $fsr3bitfield

# FrameInterpolation: 1 bit - FFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH
$fipassbits = @(
    "        uint32_t FFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH : 1;"
)
$fipassbitfield = ($fipassbits -join "`n")

Write-Host "Generating Frame Interpolation stubs..."
Write-PassVariants @(
    "ffx_frameinterpolation_disocclusion_mask_pass",
    "ffx_frameinterpolation_reconstruct_previous_depth_pass",
    "ffx_frameinterpolation_setup_pass",
    "ffx_frameinterpolation_game_motion_vector_field_pass",
    "ffx_frameinterpolation_optical_flow_vector_field_pass",
    "ffx_frameinterpolation_pass",
    "ffx_frameinterpolation_Compute_Game_Vector_Field_Inpainting_Pyramid_pass",
    "ffx_frameinterpolation_Compute_Inpainting_Pyramid_pass",
    "ffx_frameinterpolation_Inpainting_pass",
    "ffx_frameinterpolation_debug_view_pass"
) "FFX_FRAMEINTERPOLATION" $fipassbitfield

# OpticalFlow: 1 bit - FFX_OPTICALFLOW_OPTION_HDR_COLOR_INPUT (ALL passes use this)
$ofpassbits = @(
    "        uint32_t FFX_OPTICALFLOW_OPTION_HDR_COLOR_INPUT : 1;"
)
$ofpassbitfield = ($ofpassbits -join "`n")

Write-Host "Generating Optical Flow stubs..."
Write-PassVariants @(
    "ffx_opticalflow_compute_luminance_pyramid_pass",
    "ffx_opticalflow_compute_optical_flow_advanced_pass_v5",
    "ffx_opticalflow_compute_scd_divergence_pass",
    "ffx_opticalflow_filter_optical_flow_pass_v5",
    "ffx_opticalflow_generate_scd_histogram_pass",
    "ffx_opticalflow_prepare_luma_pass",
    "ffx_opticalflow_scale_optical_flow_advanced_pass_v5"
) "FFX_OPTICALFLOW" $ofpassbitfield

# FrameInterpolation: 1 bit - FFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH
# Note: "Compute_Inpainting_Pyramid_pass" has capital C/I/P, but the function uses lowercase
# So we need BOTH: ffx_frameinterpolation_Compute_Inpainting_Pyramid_pass AND ffx_frameinterpolation_compute_inpainting_pyramid_pass
$fipassbits = @(
    "        uint32_t FFX_FRAMEINTERPOLATION_OPTION_INVERTED_DEPTH : 1;"
)
$fipassbitfield = ($fipassbits -join "`n")

Write-Host "Generating Frame Interpolation stubs..."
Write-PassVariants @(
    "ffx_frameinterpolation_disocclusion_mask_pass",
    "ffx_frameinterpolation_reconstruct_previous_depth_pass",
    "ffx_frameinterpolation_setup_pass",
    "ffx_frameinterpolation_game_motion_vector_field_pass",
    "ffx_frameinterpolation_optical_flow_vector_field_pass",
    "ffx_frameinterpolation_pass",
    "ffx_frameinterpolation_Compute_Game_Vector_Field_Inpainting_Pyramid_pass",
    "ffx_frameinterpolation_Compute_Inpainting_Pyramid_pass",
    "ffx_frameinterpolation_Inpainting_pass",
    "ffx_frameinterpolation_debug_view_pass"
) "FFX_FRAMEINTERPOLATION" $fipassbitfield

# Also add the lowercase variants referenced by the blob accessor functions
Write-Host "Generating Frame Interpolation lowercase-variant stubs..."
Write-PassVariants @(
    "ffx_frameinterpolation_compute_inpainting_pyramid_pass",
    "ffx_frameinterpolation_compute_game_vector_field_inpainting_pyramid_pass"
) "FFX_FRAMEINTERPOLATION" $fipassbitfield

# SPD: 3 bits - FFX_SPD_OPTION_LINEAR_SAMPLE, FFX_SPD_OPTION_WAVE_INTEROP_LDS, FFX_SPD_OPTION_DOWNSAMPLE_FILTER
$spdpassbits = @(
    "        uint32_t FFX_SPD_OPTION_LINEAR_SAMPLE : 1;",
    "        uint32_t FFX_SPD_OPTION_WAVE_INTEROP_LDS : 1;",
    "        uint32_t FFX_SPD_OPTION_DOWNSAMPLE_FILTER : 2;"
)
$spdpassbitfield = ($spdpassbits -join "`n")

Write-Host "Generating SPD stubs..."
Write-PassVariants @("ffx_spd_downsample_pass") "FFX_SPD_DOWNSAMPLE_PASS" $spdpassbitfield

Write-Host "Done."
