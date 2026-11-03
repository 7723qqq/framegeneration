#pragma once

#include "fsr2_temporal_upscale.h"
#include <cstdint>
#include <cstring>

#ifdef __cplusplus
extern "C" {
#endif

#define FSR2_VALIDATION_VERSION 1

#define FSR2_MIN_INPUT_WIDTH 64
#define FSR2_MIN_INPUT_HEIGHT 64
#define FSR2_MAX_INPUT_WIDTH 7680
#define FSR2_MAX_INPUT_HEIGHT 4320

#define FSR2_MIN_OUTPUT_WIDTH 64
#define FSR2_MIN_OUTPUT_HEIGHT 64
#define FSR2_MAX_OUTPUT_WIDTH 7680
#define FSR2_MAX_OUTPUT_HEIGHT 4320

#define FSR2_MIN_SCALE 0.5f
#define FSR2_MAX_SCALE 3.0f

#define FSR2_MOTION_VECTOR_MIN -2.0f
#define FSR2_MOTION_VECTOR_MAX 2.0f

#define FSR2_SHARPNESS_MIN 0.0f
#define FSR2_SHARPNESS_MAX 2.0f

typedef enum FSR2ValidationError {
    FSR2_VALIDATION_OK = 0,
    FSR2_VALIDATION_WARNING = 1,
    FSR2_VALIDATION_ERROR = 2,
    FSR2_VALIDATION_CRITICAL = 3
} FSR2ValidationError;

typedef enum FSR2ValidationFlag {
    FSR2_VALIDATE_INPUT_SIZE = 1 << 0,
    FSR2_VALIDATE_OUTPUT_SIZE = 1 << 1,
    FSR2_VALIDATE_MOTION_VECTORS = 1 << 2,
    FSR2_VALIDATE_DEPTH_BUFFER = 1 << 3,
    FSR2_VALIDATE_SCALE = 1 << 4,
    FSR2_VALIDATE_SHARPNESS = 1 << 5,
    FSR2_VALIDATE_HDR = 1 << 6,
    FSR2_VALIDATE_ALL = 0xFFFF
} FSR2ValidationFlag;

typedef struct FSR2ValidationResult {
    FSR2ValidationError errorLevel;
    int errorCount;
    int warningCount;
    char message[512];
    uint64_t validationTimeNs;
} FSR2ValidationResult;

typedef struct FSR2InputValidation {
    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t outputWidth;
    uint32_t outputHeight;
    float scaleX;
    float scaleY;
    float sharpness;
    bool isHDR;
    bool depthInverted;
    uint32_t validationFlags;
} FSR2InputValidation;

FSR2ValidationResult FSR2_ValidateDispatchParams(
    const FSR3DispatchParams* params,
    uint32_t validationFlags
);

FSR2ValidationResult FSR2_ValidateInputTexture(
    const void* textureData,
    uint32_t width,
    uint32_t height,
    uint32_t bytesPerPixel
);

FSR2ValidationResult FSR2_ValidateMotionVectors(
    const float* motionVectors,
    uint32_t width,
    uint32_t height,
    float scaleX,
    float scaleY
);

FSR2ValidationResult FSR2_ValidateDepthBuffer(
    const float* depthBuffer,
    uint32_t width,
    uint32_t height,
    bool inverted,
    bool* outHasNaN,
    bool* outHasInfinity
);

FSR2ValidationResult FSR2_ValidateScale(
    float scaleX,
    float scaleY,
    float* outRecommendedScaleX,
    float* outRecommendedScaleY
);

FSR2ValidationResult FSR2_ValidateSharpness(float sharpness);

FSR2ValidationResult FSR2_ValidateHDR(
    const void* colorBuffer,
    uint32_t width,
    uint32_t height,
    bool* outIsPQ,
    bool* outIsHLG,
    float* outMaxLuminance
);

bool FSR2_IsValidRenderSize(uint32_t width, uint32_t height);

bool FSR2_IsValidOutputSize(uint32_t width, uint32_t height);

bool FSR2_IsSupportedScale(float scaleX, float scaleY);

uint32_t FSR2_GetRecommendedRenderWidth(uint32_t outputWidth, float scale);

uint32_t FSR2_GetRecommendedRenderHeight(uint32_t outputHeight, float scale);

void FSR2_GetQualityModeScale(FSR3QualityMode mode, float* outScaleX, float* outScaleY);

FSR2ValidationResult FSR2_ValidateContext(FSR2ContextInternal* context);

const char* FSR2_ValidationErrorToString(FSR2ValidationError error);

#ifdef __cplusplus
}
#endif
