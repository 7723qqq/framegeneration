#include "fsr2_validation.h"
#include "fsr3_constants.h"
#include <cstdio>
#include <cmath>
#include <cstring>
#include <algorithm>
#include <chrono>

using namespace fsr3::constants;

// Cross-platform macro for unused code hints
#if defined(_MSC_VER)
    #define FSR_UNUSED_FUNCTION static
#else
    #define FSR_UNUSED_FUNCTION static __attribute__((unused))
#endif

static inline bool IsFiniteFloat(float f) {
    return std::isfinite(f);
}

static inline bool IsNormalFloat(float f) {
    return std::isnormal(f);
}

FSR_UNUSED_FUNCTION float CalculateAspectRatio(uint32_t width, uint32_t height) {
    if (height == 0) return 1.0f;
    return static_cast<float>(width) / static_cast<float>(height);
}

FSR_UNUSED_FUNCTION bool IsPowerOfTwo(uint32_t value) {
    return value > 0 && (value & (value - 1)) == 0;
}

FSR2ValidationResult FSR2_ValidateDispatchParams(
    const FSR3DispatchParams* params,
    uint32_t validationFlags
) {
    FSR2ValidationResult result = {};
    result.errorLevel = FSR2_VALIDATION_OK;
    result.validationTimeNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();

    if (params == nullptr) {
        result.errorLevel = FSR2_VALIDATION_CRITICAL;
        result.errorCount = 1;
        snprintf(result.message, sizeof(result.message), "NULL dispatch parameters");
        return result;
    }

    if (validationFlags & FSR2_VALIDATE_INPUT_SIZE) {
        if (!FSR2_IsValidRenderSize(params->renderSize.x, params->renderSize.y)) {
            result.errorCount++;
            result.errorLevel = FSR2_VALIDATION_ERROR;
            snprintf(result.message, sizeof(result.message),
                "Invalid render size %ux%u (min: %ux%u, max: %ux%u)",
                params->renderSize.x, params->renderSize.y,
                FSR2_MIN_INPUT_WIDTH, FSR2_MIN_INPUT_HEIGHT,
                FSR2_MAX_INPUT_WIDTH, FSR2_MAX_INPUT_HEIGHT);
            return result;
        }
    }

    if (validationFlags & FSR2_VALIDATE_OUTPUT_SIZE) {
        if (!FSR2_IsValidOutputSize(params->displaySize.x, params->displaySize.y)) {
            result.errorCount++;
            result.errorLevel = FSR2_VALIDATION_ERROR;
            snprintf(result.message, sizeof(result.message),
                "Invalid output size %ux%u", params->displaySize.x, params->displaySize.y);
            return result;
        }
    }

    if (validationFlags & FSR2_VALIDATE_SCALE) {
        float scaleX = static_cast<float>(params->renderSize.x) / params->displaySize.x;
        float scaleY = static_cast<float>(params->renderSize.y) / params->displaySize.y;

        FSR2ValidationResult scaleResult = FSR2_ValidateScale(scaleX, scaleY, nullptr, nullptr);
        if (scaleResult.errorLevel != FSR2_VALIDATION_OK) {
            result.warningCount++;
            if (result.errorLevel < FSR2_VALIDATION_ERROR) {
                result.errorLevel = FSR2_VALIDATION_WARNING;
            }
            if (result.message[0] == '\0') {
                snprintf(result.message, sizeof(result.message), "%s", scaleResult.message);
            }
        }
    }

    if (validationFlags & FSR2_VALIDATE_SHARPNESS) {
        if (params->sharpness < FSR2_SHARPNESS_MIN || params->sharpness > FSR2_SHARPNESS_MAX) {
            result.warningCount++;
            if (result.errorLevel < FSR2_VALIDATION_WARNING) {
                result.errorLevel = FSR2_VALIDATION_WARNING;
            }
            snprintf(result.message, sizeof(result.message),
                "Sharpness %.2f out of range [%.2f, %.2f]",
                params->sharpness, FSR2_SHARPNESS_MIN, FSR2_SHARPNESS_MAX);
        }
    }

    result.validationTimeNs = std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count() - result.validationTimeNs;

    return result;
}

FSR2ValidationResult FSR2_ValidateInputTexture(
    const void* textureData,
    uint32_t width,
    uint32_t height,
    uint32_t bytesPerPixel
) {
    FSR2ValidationResult result = {};
    result.errorLevel = FSR2_VALIDATION_OK;

    if (textureData == nullptr) {
        result.errorLevel = FSR2_VALIDATION_ERROR;
        result.errorCount = 1;
        snprintf(result.message, sizeof(result.message), "NULL texture data");
        return result;
    }

    if (!FSR2_IsValidRenderSize(width, height)) {
        result.errorLevel = FSR2_VALIDATION_ERROR;
        result.errorCount = 1;
        snprintf(result.message, sizeof(result.message), "Invalid texture size %ux%u", width, height);
        return result;
    }

    if (bytesPerPixel < 1 || bytesPerPixel > 16) {
        result.errorLevel = FSR2_VALIDATION_ERROR;
        result.errorCount = 1;
        snprintf(result.message, sizeof(result.message), "Invalid bytesPerPixel %u", bytesPerPixel);
        return result;
    }

    return result;
}

FSR2ValidationResult FSR2_ValidateMotionVectors(
    const float* motionVectors,
    uint32_t width,
    uint32_t height,
    float scaleX,
    float scaleY
) {
    FSR2ValidationResult result = {};
    result.errorLevel = FSR2_VALIDATION_OK;

    if (motionVectors == nullptr) {
        result.errorLevel = FSR2_VALIDATION_ERROR;
        result.errorCount = 1;
        snprintf(result.message, sizeof(result.message), "NULL motion vector buffer");
        return result;
    }

    uint32_t pixelCount = width * height;
    int invalidCount = 0;
    int zeroCount = 0;
    int extremeCount = 0;

    for (uint32_t i = 0; i < pixelCount; i++) {
        float mvX = motionVectors[i * 2];
        float mvY = motionVectors[i * 2 + 1];

        if (mvX == 0.0f && mvY == 0.0f) {
            zeroCount++;
            continue;
        }

        if (!IsFiniteFloat(mvX) || !IsFiniteFloat(mvY)) {
            invalidCount++;
            continue;
        }

        float scaledX = mvX * scaleX;
        float scaledY = mvY * scaleY;

        if (scaledX < FSR2_MOTION_VECTOR_MIN || scaledX > FSR2_MOTION_VECTOR_MAX ||
            scaledY < FSR2_MOTION_VECTOR_MIN || scaledY > FSR2_MOTION_VECTOR_MAX) {
            extremeCount++;
        }
    }

    if (invalidCount > 0) {
        result.errorLevel = FSR2_VALIDATION_ERROR;
        result.errorCount = invalidCount;
        snprintf(result.message, sizeof(result.message),
            "%d invalid MV values (NaN/Infinity)", invalidCount);
        return result;
    }

    float zeroRatio = static_cast<float>(zeroCount) / pixelCount;
    float extremeRatio = static_cast<float>(extremeCount) / pixelCount;

    if (zeroRatio > 0.95f) {
        result.warningCount++;
        result.errorLevel = FSR2_VALIDATION_WARNING;
        snprintf(result.message, sizeof(result.message),
            "%.1f%% motion vectors are zero", zeroRatio * 100.0f);
    }

    if (extremeRatio > 0.1f) {
        result.warningCount++;
        if (result.errorLevel < FSR2_VALIDATION_WARNING) {
            result.errorLevel = FSR2_VALIDATION_WARNING;
        }
        if (result.message[0] == '\0') {
            snprintf(result.message, sizeof(result.message),
                "%.1f%% motion vectors exceed normal range", extremeRatio * 100.0f);
        }
    }

    return result;
}

FSR2ValidationResult FSR2_ValidateDepthBuffer(
    const float* depthBuffer,
    uint32_t width,
    uint32_t height,
    bool inverted,
    bool* outHasNaN,
    bool* outHasInfinity
) {
    FSR2ValidationResult result = {};
    result.errorLevel = FSR2_VALIDATION_OK;

    if (outHasNaN) *outHasNaN = false;
    if (outHasInfinity) *outHasInfinity = false;

    if (depthBuffer == nullptr) {
        result.errorLevel = FSR2_VALIDATION_ERROR;
        result.errorCount = 1;
        snprintf(result.message, sizeof(result.message), "NULL depth buffer");
        return result;
    }

    uint32_t pixelCount = width * height;
    int nanCount = 0;
    int infCount = 0;
    int outOfRangeCount = 0;

    float expectedMin = inverted ? 0.0f : 1.0f;
    float expectedMax = inverted ? 1.0f : 0.0f;

    for (uint32_t i = 0; i < pixelCount; i++) {
        float depth = depthBuffer[i];

        if (!IsFiniteFloat(depth)) {
            if (std::isnan(depth)) {
                nanCount++;
            } else {
                infCount++;
            }
            continue;
        }

        float effectiveDepth = inverted ? (1.0f - depth) : depth;
        if (effectiveDepth < 0.0f || effectiveDepth > 1.0f) {
            if (depth < -100.0f || depth > 100.0f) {
                outOfRangeCount++;
            }
        }
    }

    if (nanCount > 0) {
        if (outHasNaN) *outHasNaN = true;
        result.warningCount++;
        result.errorLevel = FSR2_VALIDATION_WARNING;
        snprintf(result.message, sizeof(result.message),
            "Depth buffer contains %d NaN values", nanCount);
    }

    if (infCount > 0) {
        if (outHasInfinity) *outHasInfinity = true;
        result.warningCount++;
        if (result.errorLevel < FSR2_VALIDATION_WARNING) {
            result.errorLevel = FSR2_VALIDATION_WARNING;
        }
        if (result.message[0] == '\0') {
            snprintf(result.message, sizeof(result.message),
                "Depth buffer contains %d Infinity values", infCount);
        }
    }

    if (outOfRangeCount > pixelCount * 0.01f) {
        result.warningCount++;
        if (result.errorLevel < FSR2_VALIDATION_WARNING) {
            result.errorLevel = FSR2_VALIDATION_WARNING;
        }
    }

    return result;
}

FSR2ValidationResult FSR2_ValidateScale(
    float scaleX,
    float scaleY,
    float* outRecommendedScaleX,
    float* outRecommendedScaleY
) {
    FSR2ValidationResult result = {};
    result.errorLevel = FSR2_VALIDATION_OK;

    if (scaleX < FSR2_MIN_SCALE || scaleX > FSR2_MAX_SCALE ||
        scaleY < FSR2_MIN_SCALE || scaleY > FSR2_MAX_SCALE) {
        result.errorLevel = FSR2_VALIDATION_ERROR;
        result.errorCount = 1;
        snprintf(result.message, sizeof(result.message),
            "Scale (%.2fx%.2f) out of supported range [%.2f, %.2f]",
            scaleX, scaleY, FSR2_MIN_SCALE, FSR2_MAX_SCALE);

        if (outRecommendedScaleX) *outRecommendedScaleX = FSR2_MIN_SCALE;
        if (outRecommendedScaleY) *outRecommendedScaleY = FSR2_MIN_SCALE;
        return result;
    }

    float aspectDiff = std::abs(scaleX - scaleY) / (std::max)(scaleX, scaleY);
    if (aspectDiff > 0.2f) {
        result.warningCount++;
        result.errorLevel = FSR2_VALIDATION_WARNING;
        snprintf(result.message, sizeof(result.message),
            "Non-square scaling ratio (%.2f:%.2f) may cause artifacts", scaleX, scaleY);
    }

    if (outRecommendedScaleX) *outRecommendedScaleX = scaleX;
    if (outRecommendedScaleY) *outRecommendedScaleY = scaleY;

    return result;
}

FSR2ValidationResult FSR2_ValidateSharpness(float sharpness) {
    FSR2ValidationResult result = {};
    result.errorLevel = FSR2_VALIDATION_OK;

    if (sharpness < FSR2_SHARPNESS_MIN || sharpness > FSR2_SHARPNESS_MAX) {
        result.errorLevel = FSR2_VALIDATION_ERROR;
        result.errorCount = 1;
        snprintf(result.message, sizeof(result.message),
            "Sharpness %.2f out of range [%.2f, %.2f]",
            sharpness, FSR2_SHARPNESS_MIN, FSR2_SHARPNESS_MAX);
        return result;
    }

    if (sharpness > 1.5f) {
        result.warningCount = 1;
        result.errorLevel = FSR2_VALIDATION_WARNING;
        snprintf(result.message, sizeof(result.message),
            "High sharpness %.2f may cause artifacts", sharpness);
    }

    return result;
}

FSR2ValidationResult FSR2_ValidateHDR(
    const void* colorBuffer,
    uint32_t width,
    uint32_t height,
    bool* outIsPQ,
    bool* outIsHLG,
    float* outMaxLuminance
) {
    FSR2ValidationResult result = {};
    result.errorLevel = FSR2_VALIDATION_OK;

    if (outIsPQ) *outIsPQ = false;
    if (outIsHLG) *outIsHLG = false;
    if (outMaxLuminance) *outMaxLuminance = 100.0f;

    if (colorBuffer == nullptr) {
        result.errorLevel = FSR2_VALIDATION_ERROR;
        result.errorCount = 1;
        snprintf(result.message, sizeof(result.message), "NULL color buffer");
        return result;
    }

    const float* pixels = static_cast<const float*>(colorBuffer);
    uint32_t pixelCount = width * height;

    float maxLuminance = 0.0f;
    float sumLuminance = 0.0f;
    int overbrightCount = 0;

    for (uint32_t i = 0; i < pixelCount; i++) {
        float r = pixels[i * 4];
        float g = pixels[i * 4 + 1];
        float b = pixels[i * 4 + 2];

        float luminance = 0.2126f * r + 0.7152f * g + 0.0722f * b;
        sumLuminance += luminance;
        maxLuminance = (std::max)(maxLuminance, luminance);

        if (luminance > 1.0f) {
            overbrightCount++;
        }
    }

    float avgLuminance = sumLuminance / pixelCount;

    if (maxLuminance > 100.0f) {
        if (outIsPQ) *outIsPQ = true;
        result.warningCount++;
        result.errorLevel = FSR2_VALIDATION_WARNING;
        snprintf(result.message, sizeof(result.message),
            "HDR detected: max luminance %.1f nits (PQ format)", maxLuminance);
    } else if (maxLuminance > 1.0f && maxLuminance <= 100.0f) {
        if (outIsHLG) *outIsHLG = true;
        result.warningCount++;
        result.errorLevel = FSR2_VALIDATION_WARNING;
        snprintf(result.message, sizeof(result.message),
            "HDR detected: max luminance %.1f nits (HLG format)", maxLuminance);
    }

    if (outMaxLuminance) *outMaxLuminance = maxLuminance;

    return result;
}

bool FSR2_IsValidRenderSize(uint32_t width, uint32_t height) {
    return width >= FSR2_MIN_INPUT_WIDTH && width <= FSR2_MAX_INPUT_WIDTH &&
           height >= FSR2_MIN_INPUT_HEIGHT && height <= FSR2_MAX_INPUT_HEIGHT;
}

bool FSR2_IsValidOutputSize(uint32_t width, uint32_t height) {
    return width >= FSR2_MIN_OUTPUT_WIDTH && width <= FSR2_MAX_OUTPUT_WIDTH &&
           height >= FSR2_MIN_OUTPUT_HEIGHT && height <= FSR2_MAX_OUTPUT_HEIGHT;
}

bool FSR2_IsSupportedScale(float scaleX, float scaleY) {
    return scaleX >= FSR2_MIN_SCALE && scaleX <= FSR2_MAX_SCALE &&
           scaleY >= FSR2_MIN_SCALE && scaleY <= FSR2_MAX_SCALE;
}

uint32_t FSR2_GetRecommendedRenderWidth(uint32_t outputWidth, float scale) {
    uint32_t renderWidth = static_cast<uint32_t>(outputWidth * scale);
    renderWidth = (renderWidth + 7) & ~7u;
    return (std::max)(renderWidth, static_cast<uint32_t>(FSR2_MIN_INPUT_WIDTH));
}

uint32_t FSR2_GetRecommendedRenderHeight(uint32_t outputHeight, float scale) {
    uint32_t renderHeight = static_cast<uint32_t>(outputHeight * scale);
    renderHeight = (renderHeight + 7) & ~7u;
    return (std::max)(renderHeight, static_cast<uint32_t>(FSR2_MIN_INPUT_HEIGHT));
}

void FSR2_GetQualityModeScale(FSR3QualityMode mode, float* outScaleX, float* outScaleY) {
    switch (mode) {
        case FSR3_QUALITY_QUALITY:
            if (outScaleX) *outScaleX = 0.666667f;
            if (outScaleY) *outScaleY = 0.666667f;
            break;
        case FSR3_QUALITY_BALANCED:
            if (outScaleX) *outScaleX = 0.588235f;
            if (outScaleY) *outScaleY = 0.588235f;
            break;
        case FSR3_QUALITY_PERFORMANCE:
            if (outScaleX) *outScaleX = 0.5f;
            if (outScaleY) *outScaleY = 0.5f;
            break;
        case FSR3_QUALITY_ULTRA_PERFORMANCE:
            if (outScaleX) *outScaleX = 0.333333f;
            if (outScaleY) *outScaleY = 0.333333f;
            break;
        case FSR3_QUALITY_NATIVE:
        default:
            if (outScaleX) *outScaleX = 1.0f;
            if (outScaleY) *outScaleY = 1.0f;
            break;
    }
}

FSR2ValidationResult FSR2_ValidateContext(FSR2ContextInternal* context) {
    FSR2ValidationResult result = {};
    result.errorLevel = FSR2_VALIDATION_OK;

    if (context == nullptr) {
        result.errorLevel = FSR2_VALIDATION_CRITICAL;
        result.errorCount = 1;
        snprintf(result.message, sizeof(result.message), "NULL context");
        return result;
    }

    if (!FSR2_IsValidRenderSize(context->renderWidth, context->renderHeight)) {
        result.errorCount++;
        result.errorLevel = FSR2_VALIDATION_ERROR;
        snprintf(result.message, sizeof(result.message),
            "Invalid render size %ux%u", context->renderWidth, context->renderHeight);
    }

    if (!FSR2_IsValidOutputSize(context->outputWidth, context->outputHeight)) {
        result.errorCount++;
        result.errorLevel = FSR2_VALIDATION_ERROR;
        if (result.message[0] != '\0') {
            strncat(result.message, "; ", sizeof(result.message) - strlen(result.message) - 1);
        }
        strncat(result.message, "Invalid output size", sizeof(result.message) - strlen(result.message) - 1);
    }

    if (context->sharpness < FSR2_SHARPNESS_MIN || context->sharpness > FSR2_SHARPNESS_MAX) {
        result.warningCount++;
        if (result.errorLevel < FSR2_VALIDATION_WARNING) {
            result.errorLevel = FSR2_VALIDATION_WARNING;
        }
    }

    return result;
}

const char* FSR2_ValidationErrorToString(FSR2ValidationError error) {
    switch (error) {
        case FSR2_VALIDATION_OK: return "OK";
        case FSR2_VALIDATION_WARNING: return "Warning";
        case FSR2_VALIDATION_ERROR: return "Error";
        case FSR2_VALIDATION_CRITICAL: return "Critical";
        default: return "Unknown";
    }
}

