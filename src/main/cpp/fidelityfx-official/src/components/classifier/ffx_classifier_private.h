#pragma once
#include <FidelityFX/gpu/classifier/ffx_classifier_resources.h>

typedef enum ClassifierShaderPermutationOptions
{
    CLASSIFIER_SHADER_PERMUTATION_FORCE_WAVE64             = (1 << 1),  
    CLASSIFIER_SHADER_PERMUTATION_ALLOW_FP16               = (1 << 2),  
    CLASSIFIER_SHADER_PERMUTATION_DEPTH_INVERTED           = (1 << 3),  
    CLASSIFIER_SHADER_PERMUTATION_CLASSIFY_BY_NORMALS      = (1 << 4),  
    CLASSIFIER_SHADER_PERMUTATION_CLASSIFY_BY_CASCADES     = (1 << 5),  
} ClassifierShaderPermutationOptions;

typedef struct ClassifierConstants
{
    FfxFloat32x4 textureSize;
    FfxFloat32x3 lightDir;
    float skyHeight;

    FfxFloat32x4 blockerOffset_cascadeSize_sunSizeLightSpace_pad;
    FfxUInt32x4 cascadeCount_tileTolerance_pad_pad;
    FfxFloat32x4  bRejectLitPixels_bUseCascadesForRayT_normalsUnpackMul_unpackAdd;

    FfxFloat32x4 cascadeScale[4];
    FfxFloat32x4 cascadeOffset[4];

    FfxFloat32 viewToWorld[16];
    FfxFloat32 lightView[16];
    FfxFloat32 inverseLightView[16];
} ClassifierConstants;

typedef struct ClassifierReflectionsConstants
{
    float           invViewProjection[16];
    float           projection[16];
    float           invProjection[16];
    float           view[16];
    float           invView[16];
    float           prevViewProjection[16];
    uint32_t        renderSize[2];
    float           inverseRenderSize[2];
    float           iblFactor;
    uint32_t        frameIndex;
    uint32_t        samplesPerQuad;
    uint32_t        temporalVarianceGuidedTracingEnabled;
    float           globalRoughnessThreshold;
    float           rtRoughnessThreshold;
    uint32_t        mask;
    uint32_t        reflectionWidth;
    uint32_t        reflectionHeight;
    float           hybridMissWeight;
    float           hybridSpawnRate;
    float           vrtVarianceThreshold;
    float           reflectionsBackfacingThreshold;
    uint32_t        randomSamplesPerPixel;
    float           motionVectorScale[2];
    float           normalsUnpackMul;
    float           normalsUnpackAdd;
    uint32_t        roughnessChannel;
    uint32_t        isRoughnessPerceptual;

} ClassifierReflectionsConstants;

struct FfxClassifierContextDescription;
struct FfxDeviceCapabilities;
struct FfxPipelineState;
struct FfxResource;

typedef struct FfxClassifierContext_Private {

    FfxClassifierContextDescription contextDescription;
    FfxUInt32                       effectContextId;

    FfxConstantBuffer reflectionsConstants;
    FfxConstantBuffer classifierConstants;

    FfxDevice             device;
    FfxDeviceCapabilities deviceCapabilities;

    FfxPipelineState shadowClassifierPipeline;
    FfxPipelineState reflectionsClassifierPipeline;

    FfxResourceInternal srvResources[FFX_CLASSIFIER_RESOURCE_IDENTIFIER_COUNT];
    FfxResourceInternal uavResources[FFX_CLASSIFIER_RESOURCE_IDENTIFIER_COUNT];

} FfxClassifierContext_Private;