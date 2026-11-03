#include "fsr2_temporal_upscale.h"
#include "fsr2_validation.h"
#include "fsr3_constants.h"
#include <cstring>
#include <cmath>
#include <algorithm>
#include <new>

#ifndef FSR2_STANDALONE
// These functions are provided by fsr2_vulkan.cpp to avoid ODR violation
// when both files are compiled in the same target.
// Wrapper functions that delegate to the Vulkan implementation:
#include "fsr2_vulkan.h"

FSR3Result FSR2_Initialize(const FSR3InitParams* params, FSR3Context* outContext) {
    return FSR2_Vk_Initialize(params, outContext);
}

void FSR2_Destroy(FSR3Context context) {
    FSR2_Vk_Destroy(context);
}

FSR3Result FSR2_Dispatch(FSR3Context context, const FSR3DispatchParams* params) {
    return FSR2_Vk_Dispatch(context, params);
}

FSR3Result FSR2_ResetHistory(FSR3Context context) {
    return FSR2_Vk_ResetHistory(context);
}

#else

using namespace fsr3::constants;

static float Halton(int index, int base) {
    float result = 0.0f;
    float f = 1.0f / base;
    int i = index;

    while (i > 0) {
        result += f * (i % base);
        i /= base;
        f /= base;
    }

    return result;
}

static constexpr float FSR2_SCALE_NATIVE = 1.0f;
static constexpr float FSR2_SCALE_QUALITY = 0.66666667f;
static constexpr float FSR2_SCALE_BALANCED = 0.58823529f;
static constexpr float FSR2_SCALE_PERFORMANCE = 0.5f;
static constexpr float FSR2_SCALE_ULTRA_PERFORMANCE = 0.33333333f;

static float GetRenderScale(FSR3QualityMode mode) {
    switch (mode) {
        case FSR3_QUALITY_NATIVE:
            return FSR2_SCALE_NATIVE;
        case FSR3_QUALITY_QUALITY:
            return FSR2_SCALE_QUALITY;
        case FSR3_QUALITY_BALANCED:
            return FSR2_SCALE_BALANCED;
        case FSR3_QUALITY_PERFORMANCE:
            return FSR2_SCALE_PERFORMANCE;
        case FSR3_QUALITY_ULTRA_PERFORMANCE:
            return FSR2_SCALE_ULTRA_PERFORMANCE;
        default:
            return FSR2_SCALE_QUALITY;
    }
}

static inline float Lerp(float a, float b, float t) {
    return a + (b - a) * t;
}

static void MatrixMultiply(const float* a, const float* b, float* result) {
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            result[i * 4 + j] = 0;
            for (int k = 0; k < 4; k++) {
                result[i * 4 + j] += a[i * 4 + k] * b[k * 4 + j];
            }
        }
    }
}

static bool MatrixInverse(const float* m, float* inv) {
    float det;
    int i;

    inv[0] = m[5]  * m[10] * m[15] - m[5]  * m[11] * m[14] - m[9]  * m[6] * m[15] + 
             m[9]  * m[7] * m[14] + m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
    inv[4] = -m[4]  * m[10] * m[15] + m[4]  * m[11] * m[14] + m[8]  * m[6] * m[15] - 
              m[8]  * m[7] * m[14] - m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
    inv[8] = m[4]  * m[9] * m[15] - m[4]  * m[11] * m[13] - m[8] * m[5] * m[15] + 
             m[8]  * m[7] * m[13] + m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
    inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - 
               m[8] * m[6] * m[13] - m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
    inv[1] = -m[1]  * m[10] * m[15] + m[1]  * m[11] * m[14] + m[9] * m[2] * m[15] - 
              m[9]  * m[3] * m[14] - m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
    inv[5] = m[0]  * m[10] * m[15] - m[0]  * m[11] * m[14] - m[8] * m[2] * m[15] + 
             m[8]  * m[3] * m[14] + m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
    inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - 
              m[8] * m[3] * m[13] - m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
    inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + 
              m[8] * m[2] * m[13] + m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
    inv[2] = m[1]  * m[6] * m[15] - m[1]  * m[7] * m[14] - m[5] * m[2] * m[15] + 
             m[5]  * m[3] * m[14] + m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
    inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - 
              m[4] * m[3] * m[14] - m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
    inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + 
              m[4] * m[3] * m[13] + m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
    inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - 
               m[4] * m[2] * m[13] - m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
    inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - 
              m[5] * m[3] * m[10] - m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
    inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + 
             m[4] * m[3] * m[10] + m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
    inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - 
               m[4] * m[3] * m[9] - m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
    inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + 
              m[4] * m[2] * m[9] + m[8] * m[1] * m[6] - m[8] * m[2] * m[5];

    det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];

    if (fabs(det) < 1e-6f) {
        return false;
    }

    det = 1.0f / det;

    for (i = 0; i < 16; i++) {
        inv[i] *= det;
    }

    return true;
}

static void VectorMatrixMultiply(const float* vec, const float* mat, float* result) {
    result[0] = vec[0] * mat[0] + vec[1] * mat[4] + vec[2] * mat[8] + vec[3] * mat[12];
    result[1] = vec[0] * mat[1] + vec[1] * mat[5] + vec[2] * mat[9] + vec[3] * mat[13];
    result[2] = vec[0] * mat[2] + vec[1] * mat[6] + vec[2] * mat[10] + vec[3] * mat[14];
    result[3] = vec[0] * mat[3] + vec[1] * mat[7] + vec[2] * mat[11] + vec[3] * mat[15];
}

static float GetViewSpaceDepth(float deviceDepth, float nearPlane, float farPlane, bool inverted, bool infinite) {
    // Guard against degenerate near/far planes that would cause division by zero
    float denomBase = farPlane - nearPlane;
    if (fabs(denomBase) < 1e-6f) {
        return nearPlane; // Degenerate frustum: return near plane as best approximation
    }

    float depth = deviceDepth;

    if (inverted) {
        if (infinite) {
            const float fDeviceToViewDepth0 = nearPlane;
            const float fDeviceToViewDepth1 = nearPlane;
            return fDeviceToViewDepth1 / (depth - fDeviceToViewDepth0);
        } else {
            const float fDeviceToViewDepth0 = nearPlane * farPlane / (farPlane - nearPlane);
            const float fDeviceToViewDepth1 = (nearPlane - farPlane) * nearPlane * farPlane / ((farPlane - nearPlane) * nearPlane * farPlane / (farPlane - nearPlane));
            return fDeviceToViewDepth1 / (depth - fDeviceToViewDepth0);
        }
    } else {
        if (infinite) {
            const float fDeviceToViewDepth0 = 0.0f;
            const float fDeviceToViewDepth1 = nearPlane;
            return fDeviceToViewDepth1 / (depth - fDeviceToViewDepth0);
        } else {
            const float fDeviceToViewDepth0 = nearPlane / (nearPlane - farPlane);
            const float fDeviceToViewDepth1 = nearPlane * farPlane / (nearPlane - farPlane);
            return fDeviceToViewDepth1 / (depth - fDeviceToViewDepth0);
        }
    }
}

static void ReprojectPixel(
    float x, float y, float depth,
    const float* viewMatrix, const float* projMatrix,
    const float* prevViewMatrix, const float* prevProjMatrix,
    float nearPlane, float farPlane,
    bool depthInverted, bool depthInfinite,
    float* outPrevX, float* outPrevY
) {
    float ndcX = x * 2.0f - 1.0f;
    float ndcY = y * 2.0f - 1.0f;

    float ndcZ;
    if (depthInverted) {
        ndcZ = 1.0f - depth * 2.0f;
    } else {
        ndcZ = depth * 2.0f - 1.0f;
    }

    float viewProj[16];
    MatrixMultiply(projMatrix, viewMatrix, viewProj);

    float viewProjInv[16];
    if (!MatrixInverse(viewProj, viewProjInv)) {
        *outPrevX = x;
        *outPrevY = y;
        return;
    }

    float ndcPos[4] = {ndcX, ndcY, ndcZ, 1.0f};
    float worldPos[4];
    VectorMatrixMultiply(ndcPos, viewProjInv, worldPos);

    float w = worldPos[3];
    if (fabs(w) < 1e-8f) {
        *outPrevX = x;
        *outPrevY = y;
        return;
    }

    float invW = 1.0f / w;
    worldPos[0] *= invW;
    worldPos[1] *= invW;
    worldPos[2] *= invW;
    worldPos[3] = 1.0f;

    float prevViewProj[16];
    MatrixMultiply(prevProjMatrix, prevViewMatrix, prevViewProj);

    float prevClipPos[4];
    VectorMatrixMultiply(worldPos, prevViewProj, prevClipPos);

    w = prevClipPos[3];
    if (fabs(w) < 1e-8f) {
        *outPrevX = x;
        *outPrevY = y;
        return;
    }

    invW = 1.0f / w;
    float prevNdcX = prevClipPos[0] * invW;
    float prevNdcY = prevClipPos[1] * invW;

    *outPrevX = prevNdcX * 0.5f + 0.5f;
    *outPrevY = prevNdcY * 0.5f + 0.5f;
}

static void CalculateMotionVector(
    float x, float y, float depth,
    const float* viewProjMatrix, const float* prevViewProjMatrix,
    float nearPlane, float farPlane,
    bool depthInverted, bool depthInfinite,
    float* outMVX, float* outMVY
) {
    float viewProjInv[16];
    if (!MatrixInverse(viewProjMatrix, viewProjInv)) {
        *outMVX = 0.0f;
        *outMVY = 0.0f;
        return;
    }

    float ndcX = x * 2.0f - 1.0f;
    float ndcY = y * 2.0f - 1.0f;

    float ndcZ;
    if (depthInverted) {
        ndcZ = 1.0f - depth * 2.0f;
    } else {
        ndcZ = depth * 2.0f - 1.0f;
    }

    float ndcPos[4] = {ndcX, ndcY, ndcZ, 1.0f};
    float worldPos[4];
    VectorMatrixMultiply(ndcPos, viewProjInv, worldPos);

    float w = worldPos[3];
    if (fabs(w) < 1e-8f) {
        *outMVX = 0.0f;
        *outMVY = 0.0f;
        return;
    }

    float invW = 1.0f / w;
    worldPos[0] *= invW;
    worldPos[1] *= invW;
    worldPos[2] *= invW;
    worldPos[3] = 1.0f;

    float prevClipPos[4];
    VectorMatrixMultiply(worldPos, prevViewProjMatrix, prevClipPos);

    w = prevClipPos[3];
    if (fabs(w) < 1e-8f) {
        *outMVX = 0.0f;
        *outMVY = 0.0f;
        return;
    }

    invW = 1.0f / w;
    float prevNdcX = prevClipPos[0] * invW;
    float prevNdcY = prevClipPos[1] * invW;

    float prevX = prevNdcX * 0.5f + 0.5f;
    float prevY = prevNdcY * 0.5f + 0.5f;

    *outMVX = x - prevX;
    *outMVY = y - prevY;
}

static float BilinearSample(const float* image, uint32_t width, uint32_t height, 
                           float x, float y, int channel) {
    if (!image || width == 0 || height == 0 || channel < 0 || channel >= 4) {
        return 0.0f;
    }

    x = std::max(0.0f, std::min(x, static_cast<float>(width - 1)));
    y = std::max(0.0f, std::min(y, static_cast<float>(height - 1)));

    int x0 = static_cast<int>(floorf(x));
    int y0 = static_cast<int>(floorf(y));
    int x1 = std::min(x0 + 1, static_cast<int>(width - 1));
    int y1 = std::min(y0 + 1, static_cast<int>(height - 1));

    float dx = x - static_cast<float>(x0);
    float dy = y - static_cast<float>(y0);

    dx = std::max(0.0f, std::min(dx, 1.0f));
    dy = std::max(0.0f, std::min(dy, 1.0f));

    float p00 = image[(y0 * width + x0) * 4 + channel];
    float p10 = image[(y0 * width + x1) * 4 + channel];
    float p01 = image[(y1 * width + x0) * 4 + channel];
    float p11 = image[(y1 * width + x1) * 4 + channel];

    float top = Lerp(p00, p10, dx);
    float bottom = Lerp(p01, p11, dx);

    return Lerp(top, bottom, dy);
}

static float BicubicSample(const float* image, uint32_t width, uint32_t height,
                          float x, float y, int channel) {
    if (!image || width == 0 || height == 0 || channel < 0 || channel >= 4) {
        return 0.0f;
    }

    x = std::max(0.0f, std::min(x, static_cast<float>(width - 1)));
    y = std::max(0.0f, std::min(y, static_cast<float>(height - 1)));

    auto cubicWeight = [](float t) -> float {
        float absT = fabsf(t);
        if (absT <= 1.0f) {
            return 1.0f - 2.5f * absT * absT + 1.5f * absT * absT * absT;
        } else if (absT <= 2.0f) {
            return 2.0f - 4.0f * absT + 2.5f * absT * absT - 0.5f * absT * absT * absT;
        }
        return 0.0f;
    };

    int ix = static_cast<int>(floorf(x));
    int iy = static_cast<int>(floorf(y));
    float fx = x - static_cast<float>(ix);
    float fy = y - static_cast<float>(iy);

    float result = 0.0f;
    float weightSum = 0.0f;

    for (int j = -1; j <= 2; j++) {
        for (int i = -1; i <= 2; i++) {
            int sampleX = std::max(0, std::min(ix + i, static_cast<int>(width - 1)));
            int sampleY = std::max(0, std::min(iy + j, static_cast<int>(height - 1)));

            float weightX = cubicWeight(static_cast<float>(i) - fx);
            float weightY = cubicWeight(static_cast<float>(j) - fy);
            float weight = weightX * weightY;

            result += image[(sampleY * width + sampleX) * 4 + channel] * weight;
            weightSum += weight;
        }
    }

    return weightSum > 0.0f ? result / weightSum : 0.0f;
}

static void CleanupHistoryFrames(FSR2HistoryFrame* history, int count) {
    for (int j = 0; j < count; j++) {
        delete[] history[j].colorBuffer;
        delete[] history[j].depthBuffer;
        delete[] history[j].motionVectors;
        history[j].colorBuffer = nullptr;
        history[j].depthBuffer = nullptr;
        history[j].motionVectors = nullptr;
    }
}

static bool AllocateHistoryFrame(FSR2HistoryFrame& frame, size_t colorSize, size_t motionSize) {
    frame.colorBuffer = new (std::nothrow) float[colorSize];
    if (!frame.colorBuffer) {
        return false;
    }

    frame.depthBuffer = new (std::nothrow) float[colorSize];
    if (!frame.depthBuffer) {
        delete[] frame.colorBuffer;
        frame.colorBuffer = nullptr;
        return false;
    }

    frame.motionVectors = new (std::nothrow) float[motionSize];
    if (!frame.motionVectors) {
        delete[] frame.colorBuffer;
        delete[] frame.depthBuffer;
        frame.colorBuffer = nullptr;
        frame.depthBuffer = nullptr;
        return false;
    }
    return true;
}

FSR3Result FSR2_Initialize(const FSR3InitParams* params, FSR3Context* outContext) {
    if (!params || !outContext) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    printf("[FSR2] Initializing FSR2: %ux%u -> %ux%u\n",
           params->renderWidth, params->renderHeight,
           params->outputWidth, params->outputHeight);

    FSR2ContextInternal* ctx = new FSR2ContextInternal();
    // NOTE: Do NOT memset after new -- FSR2ContextInternal contains std::vector
    // and std::mutex members that would be corrupted by memset.
    // Default constructor already initializes POD members via = {} in struct def.

    ctx->renderWidth = params->renderWidth;
    ctx->renderHeight = params->renderHeight;
    ctx->outputWidth = params->outputWidth;
    ctx->outputHeight = params->outputHeight;
    ctx->sharpness = params->sharpness;
    ctx->device = params->device;
    ctx->qualityMode = FSR3_QUALITY_QUALITY;
    ctx->motionVectorScale[0] = FSR2_DEFAULT_MV_SCALE;
    ctx->motionVectorScale[1] = FSR2_DEFAULT_MV_SCALE;
    ctx->depthInverted = true;

    static constexpr float FSR2_DEFAULT_NEAR_PLANE = 0.05f;
    static constexpr float FSR2_DEFAULT_FAR_PLANE = 1000.0f;
    ctx->nearPlane = FSR2_DEFAULT_NEAR_PLANE;
    ctx->farPlane = FSR2_DEFAULT_FAR_PLANE;
    ctx->frameIndex = 0;
    ctx->historyCount = 0;
    ctx->currentHistoryIndex = 0;
    ctx->highVelocityGhostReduction = false;
    ctx->highVelocityGhostThreshold = 0.5f;
    ctx->highVelocityGhostScale = 1.0f;

    for (int i = 0; i < FSR2_MAX_HISTORY_FRAMES; i++) {
        ctx->history[i].colorBuffer = nullptr;
        ctx->history[i].depthBuffer = nullptr;
        ctx->history[i].motionVectors = nullptr;
        ctx->history[i].frameAge = -1;
        ctx->history[i].weight = 0.0f;
    }

    uint32_t inputSize = ctx->renderWidth * ctx->renderHeight * 4;
    uint32_t outputSize = ctx->outputWidth * ctx->outputHeight * 4;
    ctx->tempBuffer.resize(std::max(inputSize, outputSize));
    ctx->upsampledBuffer.resize(outputSize);
    ctx->motionVectorBuffer.resize(ctx->renderWidth * ctx->renderHeight * 2);
    ctx->rcasBuffer.resize(outputSize);

    size_t motionSize = static_cast<size_t>(ctx->renderWidth) * ctx->renderHeight * 2;

    for (int i = 0; i < FSR2_MAX_HISTORY_FRAMES; i++) {
        try {
            if (!AllocateHistoryFrame(ctx->history[i], outputSize, motionSize)) {
                fprintf(stderr, "[FSR2 ERROR]  %d \n", i);
                CleanupHistoryFrames(ctx->history, i);
                delete ctx;
                return FSR3_ERROR_OUT_OF_MEMORY;
            }

            memset(ctx->history[i].colorBuffer, 0, outputSize * sizeof(float));
            memset(ctx->history[i].depthBuffer, 0, outputSize * sizeof(float));
            memset(ctx->history[i].motionVectors, 0, motionSize * sizeof(float));
        } catch (const std::bad_alloc& e) {
            fprintf(stderr, "[FSR2 ERROR] : %s\n", e.what());
            CleanupHistoryFrames(ctx->history, i);
            delete ctx;
            return FSR3_ERROR_OUT_OF_MEMORY;
        }
    }

    ctx->initialized = true;
    *outContext = (FSR3Context)ctx;

    printf("[FSR2] FSR2 \n");
    return FSR3_OK;
}

void FSR2_Destroy(FSR3Context context) {
    if (!context) return;

    FSR2ContextInternal* ctx = (FSR2ContextInternal*)context;

    printf("[FSR2] Destroying FSR2, total frames: %llu\n", ctx->totalFrames);

    for (int i = 0; i < FSR2_MAX_HISTORY_FRAMES; i++) {
        if (ctx->history[i].colorBuffer) {
            delete[] ctx->history[i].colorBuffer;
        }
        if (ctx->history[i].depthBuffer) {
            delete[] ctx->history[i].depthBuffer;
        }
        if (ctx->history[i].motionVectors) {
            delete[] ctx->history[i].motionVectors;
        }
    }

    ctx->tempBuffer.clear();
    ctx->upsampledBuffer.clear();
    ctx->motionVectorBuffer.clear();
    ctx->rcasBuffer.clear();

    delete ctx;
}

FSR3Result FSR2_ReprojectMotionVectors(FSR3Context context, const FSR3DispatchParams* params) {
    if (!context || !params) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSR2ContextInternal* ctx = (FSR2ContextInternal*)context;

    float* mvBuffer = ctx->motionVectorBuffer.data();
    uint32_t width = ctx->renderWidth;
    uint32_t height = ctx->renderHeight;

    const float* depthInput = (const float*)params->depthTexture;
    const float* mvInput = (const float*)params->motionVectors;

    if (mvInput) {
        memcpy(mvBuffer, mvInput, width * height * 2 * sizeof(float));
    } else if (depthInput) {
        for (uint32_t y = 0; y < height; y++) {
            for (uint32_t x = 0; x < width; x++) {
                uint32_t idx = y * width + x;
                uint32_t mvIdx = idx * 2;

                float currentDepth = depthInput[idx * 4];

                if (ctx->historyCount > 0) {
                    float prevDepth = ctx->history[ctx->currentHistoryIndex].depthBuffer[idx];

                    float depthDiff = currentDepth - prevDepth;

                    float mvX = depthDiff * ctx->jitterX * 0.5f;
                    float mvY = depthDiff * ctx->jitterY * 0.5f;

                    mvBuffer[mvIdx] = mvX;
                    mvBuffer[mvIdx + 1] = mvY;
                } else {
                    mvBuffer[mvIdx] = 0.0f;
                    mvBuffer[mvIdx + 1] = 0.0f;
                }
            }
        }
    } else {
        memset(mvBuffer, 0, width * height * 2 * sizeof(float));
    }

    return FSR3_OK;
}

static float ComputeDepthClipFactor(
    float currentDepth,
    float prevDepth,
    float nearPlane, float farPlane,
    bool depthInverted, bool depthInfinite,
    uint32_t renderWidth, uint32_t renderHeight
) {
    float currentViewSpaceDepth = GetViewSpaceDepth(currentDepth, nearPlane, farPlane, depthInverted, depthInfinite);
    float prevViewSpaceDepth = GetViewSpaceDepth(prevDepth, nearPlane, farPlane, depthInverted, depthInfinite);

    float depthDiff = currentViewSpaceDepth - prevViewSpaceDepth;

    if (depthDiff <= 0.0f) {
        return 1.0f;
    }

    float planeDepth;
    if (depthInverted) {
        planeDepth = std::min(currentDepth, prevDepth);
    } else {
        planeDepth = std::max(currentDepth, prevDepth);
    }

    float halfViewportWidth = sqrtf(static_cast<float>(renderWidth * renderWidth + renderHeight * renderHeight));
    float depthThreshold = std::max(currentViewSpaceDepth, prevViewSpaceDepth);

    static constexpr float FSR2_KSEP = 1.37e-05f;
    float requiredDepthSeparation = FSR2_KSEP * halfViewportWidth * depthThreshold;

    static constexpr float FSR2_REFERENCE_DIAGONAL_1080P = fsr3::constants::FSR2_REFERENCE_DIAGONAL_1080P;
    float resolutionFactor = std::min(1.0f, halfViewportWidth / FSR2_REFERENCE_DIAGONAL_1080P);

    static constexpr float FSR2_DEPTH_POWER_MIN = 1.0f;
    static constexpr float FSR2_DEPTH_POWER_SCALE = 2.0f;
    float power = FSR2_DEPTH_POWER_MIN + FSR2_DEPTH_POWER_SCALE * resolutionFactor;

    float depthClip = std::pow(std::min(1.0f, requiredDepthSeparation / depthDiff), power);

    return std::min(1.0f, 1.0f - depthClip);
}

static bool IsMotionVectorValid(
    float mvX, float mvY,
    float currentDepth, float prevDepth,
    float nearPlane, float farPlane,
    bool depthInverted, bool depthInfinite,
    uint32_t renderWidth, uint32_t renderHeight
) {
    float motionLength = sqrtf(mvX * mvX + mvY * mvY);

    if (motionLength < 0.001f) {
        return true;
    }

    float depthClipFactor = ComputeDepthClipFactor(
        currentDepth, prevDepth,
        nearPlane, farPlane,
        depthInverted, depthInfinite,
        renderWidth, renderHeight
    );

    return depthClipFactor > 0.1f;
}

FSR3Result FSR2_TemporalAccumulate(FSR3Context context, const FSR3DispatchParams* params) {
    if (!context || !params) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSR2ContextInternal* ctx = (FSR2ContextInternal*)context;

    for (int i = 0; i < ctx->historyCount; i++) {
        ctx->history[i].frameAge++;
        ctx->history[i].weight = std::exp(-ctx->history[i].frameAge * 0.1f);
    }

    float* currentFrame = ctx->tempBuffer.data();
    float* outputFrame = ctx->upsampledBuffer.data();
    float* mvBuffer = ctx->motionVectorBuffer.data();

    uint32_t width = ctx->outputWidth;
    uint32_t height = ctx->outputHeight;

    if (ctx->historyCount > 0) {
        FSR2HistoryFrame& prevHistory = ctx->history[ctx->currentHistoryIndex];
        float* prevFrame = prevHistory.colorBuffer;

        float scaleX = static_cast<float>(ctx->renderWidth) / ctx->outputWidth;
        float scaleY = static_cast<float>(ctx->renderHeight) / ctx->outputHeight;

        for (uint32_t y = 0; y < height; y++) {
            for (uint32_t x = 0; x < width; x++) {
                uint32_t idx = (y * width + x) * 4;
                uint32_t mvIdx = (static_cast<uint32_t>(y * scaleY) * ctx->renderWidth + static_cast<uint32_t>(x * scaleX)) * 2;

                float mvX = mvBuffer[mvIdx] * width;
                float mvY = mvBuffer[mvIdx + 1] * height;

                float prevX = static_cast<float>(x) - mvX;
                float prevY = static_cast<float>(y) - mvY;

                float historical[4] = {0.0f, 0.0f, 0.0f, 0.0f};
                bool bIsExistingSample = false;

                if (prevX >= 0.0f && prevX < static_cast<float>(width) && prevY >= 0.0f && prevY < static_cast<float>(height)) {
                    bIsExistingSample = true;

                    int x0 = static_cast<int>(prevX);
                    int y0 = static_cast<int>(prevY);
                    int x1 = std::min(x0 + 1, static_cast<int>(width) - 1);
                    int y1 = std::min(y0 + 1, static_cast<int>(height) - 1);

                    float fx = prevX - static_cast<float>(x0);
                    float fy = prevY - static_cast<float>(y0);

                    for (int c = 0; c < 4; c++) {
                        float p00 = prevFrame[(y0 * width + x0) * 4 + c];
                        float p10 = prevFrame[(y0 * width + x1) * 4 + c];
                        float p01 = prevFrame[(y1 * width + x0) * 4 + c];
                        float p11 = prevFrame[(y1 * width + x1) * 4 + c];

                        float top = p00 * (1.0f - fx) + p10 * fx;
                        float bottom = p01 * (1.0f - fx) + p11 * fx;
                        historical[c] = top * (1.0f - fy) + bottom * fy;
                    }
                }

                float currentColor[3] = {currentFrame[idx], currentFrame[idx + 1], currentFrame[idx + 2]};

                float YCoCgCurrent[3];
                YCoCgCurrent[0] = 0.25f * currentColor[0] + 0.5f * currentColor[1] + 0.25f * currentColor[2];
                YCoCgCurrent[1] = 0.5f * currentColor[0] - 0.5f * currentColor[2];
                YCoCgCurrent[2] = -0.25f * currentColor[0] + 0.5f * currentColor[1] - 0.25f * currentColor[2];

                float YCoCgHistory[3];
                YCoCgHistory[0] = 0.25f * historical[0] + 0.5f * historical[1] + 0.25f * historical[2];
                YCoCgHistory[1] = 0.5f * historical[0] - 0.5f * historical[2];
                YCoCgHistory[2] = -0.25f * historical[0] + 0.5f * historical[1] - 0.25f * historical[2];

                float motionLength = sqrtf(mvX * mvX + mvY * mvY);
                float hrVelocity = motionLength;

                static constexpr float FSR2_MIN_ACCUMULATION = 0.1f;
                static constexpr float FSR2_MAX_ACCUMULATION = 0.9f;
                static constexpr float FSR2_VELOCITY_THRESHOLD = 20.0f;

                float baseAccumulation = FSR2_MIN_ACCUMULATION;
                float velocityThreshold = FSR2_VELOCITY_THRESHOLD;
                float velocityScale = 1.0f;

                if (ctx->highVelocityGhostReduction) {
                    velocityThreshold = FSR2_VELOCITY_THRESHOLD * ctx->highVelocityGhostThreshold;
                    velocityScale = ctx->highVelocityGhostScale;
                }

                if (bIsExistingSample) {
                    float velocityFactor = (hrVelocity * velocityScale) / velocityThreshold;
                    baseAccumulation = 1.0f - std::min(FSR2_MAX_ACCUMULATION, velocityFactor);
                    baseAccumulation = std::max(FSR2_MIN_ACCUMULATION, baseAccumulation);

                    if (ctx->highVelocityGhostReduction && hrVelocity > velocityThreshold) {
                        baseAccumulation = std::min(FSR2_MAX_ACCUMULATION, baseAccumulation * 1.5f);
                    }
                }

                float aabbMin[3], aabbMax[3];
                for (int c = 0; c < 3; c++) {
                    aabbMin[c] = std::min(YCoCgCurrent[c], YCoCgHistory[c]);
                    aabbMax[c] = std::max(YCoCgCurrent[c], YCoCgHistory[c]);
                }

                float boxCenter[3], boxVec[3];
                for (int c = 0; c < 3; c++) {
                    boxCenter[c] = (aabbMin[c] + aabbMax[c]) * 0.5f;
                    boxVec[c] = (aabbMax[c] - aabbMin[c]) * 0.5f;
                }

                float scaleFactorInfluence = std::min(20.0f, std::pow(1.0f / (scaleX * scaleY), 3.0f));
                float hrVelocityFactor = std::min(1.0f, hrVelocity / 20.0f);
                float boxScaleT = std::max(hrVelocityFactor, 0.0f);
                float boxScale = Lerp(scaleFactorInfluence, 1.0f, boxScaleT);

                float scaledBoxVec[3];
                for (int c = 0; c < 3; c++) {
                    scaledBoxVec[c] = boxVec[c] * boxScale;
                }

                float boxMin[3], boxMax[3];
                for (int c = 0; c < 3; c++) {
                    boxMin[c] = std::max(aabbMin[c], boxCenter[c] - scaledBoxVec[c]);
                    boxMax[c] = std::min(aabbMax[c], boxCenter[c] + scaledBoxVec[c]);
                }

                bool needsRectification = false;
                for (int c = 0; c < 3; c++) {
                    if (YCoCgHistory[c] < boxMin[c] || YCoCgHistory[c] > boxMax[c]) {
                        needsRectification = true;
                        break;
                    }
                }

                float YCoCgResult[3];
                if (needsRectification) {
                    for (int c = 0; c < 3; c++) {
                        YCoCgResult[c] = std::clamp(YCoCgHistory[c], boxMin[c], boxMax[c]);
                    }
                    baseAccumulation = std::max(baseAccumulation, 0.3f);
                } else {
                    for (int c = 0; c < 3; c++) {
                        YCoCgResult[c] = YCoCgHistory[c];
                    }
                }

                for (int c = 0; c < 3; c++) {
                    YCoCgResult[c] = Lerp(YCoCgResult[c], YCoCgCurrent[c], baseAccumulation);
                }

                float rgbResult[3];
                rgbResult[0] = YCoCgResult[0] + YCoCgResult[1] - YCoCgResult[2];
                rgbResult[1] = YCoCgResult[0] + YCoCgResult[2];
                rgbResult[2] = YCoCgResult[0] - YCoCgResult[1] - YCoCgResult[2];

                for (int c = 0; c < 3; c++) {
                    outputFrame[idx + c] = std::max(0.0f, std::min(1.0f, rgbResult[c]));
                }
                outputFrame[idx + 3] = currentFrame[idx + 3];
            }
        }
    } else {
        memcpy(outputFrame, currentFrame, width * height * 4 * sizeof(float));
    }

    return FSR3_OK;
}

static float Lanczos2(float x) {
    const float PI = 3.141592653589793f;
    float absX = fabsf(x);
    if (absX < 1e-6f) {
        return 1.0f;
    }
    if (absX >= 2.0f) {
        return 0.0f;
    }
    return (sinf(PI * x) / (PI * x)) * (sinf(0.5f * PI * x) / (0.5f * PI * x));
}

static float Lanczos2ApproxSq(float x2) {
    x2 = std::min(x2, 4.0f);
    float a = (2.0f / 5.0f) * x2 - 1.0f;
    float b = (1.0f / 4.0f) * x2 - 1.0f;
    return ((25.0f / 16.0f) * a * a - (25.0f / 16.0f - 1.0f)) * (b * b);
}

static float Lanczos2Approx(float x) {
    return Lanczos2ApproxSq(x * x);
}

FSR3Result FSR2_Upsample(FSR3Context context, const FSR3DispatchParams* params) {
    if (!context || !params) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSR2ContextInternal* ctx = (FSR2ContextInternal*)context;

    float* inputData = ctx->tempBuffer.data();
    float* outputData = ctx->upsampledBuffer.data();

    uint32_t inW = ctx->renderWidth;
    uint32_t inH = ctx->renderHeight;
    uint32_t outW = ctx->outputWidth;
    uint32_t outH = ctx->outputHeight;

    float scaleX = static_cast<float>(inW) / outW;
    float scaleY = static_cast<float>(inH) / outH;

    float downscaleFactorX = scaleX;
    float downscaleFactorY = scaleY;

    float kernelSizeBias = 1.0f;
    float kernelWeight = 1.0f + (1.0f / scaleX - 1.0f) * kernelSizeBias;
    kernelWeight = std::min(1.99f, kernelWeight);

    const float fUpsampleLanczosWeightScale = 1.0f / 12.0f;

    for (uint32_t y = 0; y < outH; y++) {
        for (uint32_t x = 0; x < outW; x++) {
            float dstOutputPosX = static_cast<float>(x) + 0.5f;
            float dstOutputPosY = static_cast<float>(y) + 0.5f;

            float srcOutputPosX = dstOutputPosX * scaleX;
            float srcOutputPosY = dstOutputPosY * scaleY;

            int iSrcInputPosX = static_cast<int>(floorf(srcOutputPosX));
            int iSrcInputPosY = static_cast<int>(floorf(srcOutputPosY));

            float srcUnjitteredPosX = (static_cast<float>(iSrcInputPosX) + 0.5f) - ctx->jitterX * inW;
            float srcUnjitteredPosY = (static_cast<float>(iSrcInputPosY) + 0.5f) - ctx->jitterY * inH;

            int offsetTLX = (srcUnjitteredPosX > srcOutputPosX) ? -2 : -1;
            int offsetTLY = (srcUnjitteredPosY > srcOutputPosY) ? -2 : -1;

            float baseSampleOffsetX = srcUnjitteredPosX - srcOutputPosX;
            float baseSampleOffsetY = srcUnjitteredPosY - srcOutputPosY;

            float colorWeighted[4] = {0.0f, 0.0f, 0.0f, 0.0f};
            float weightSum = 0.0f;

            float aabbMin[4] = {1e10f, 1e10f, 1e10f, 1e10f};
            float aabbMax[4] = {-1e10f, -1e10f, -1e10f, -1e10f};

            for (int row = 0; row < 4; row++) {
                for (int col = 0; col < 4; col++) {
                    float offsetX = static_cast<float>(offsetTLX + col);
                    float offsetY = static_cast<float>(offsetTLY + row);

                    float srcSampleOffsetX = baseSampleOffsetX + offsetX;
                    float srcSampleOffsetY = baseSampleOffsetY + offsetY;

                    int sampleX = iSrcInputPosX + offsetTLX + col;
                    int sampleY = iSrcInputPosY + offsetTLY + row;

                    bool onScreen = (sampleX >= 0 && sampleX < static_cast<int>(inW) && 
                                     sampleY >= 0 && sampleY < static_cast<int>(inH));

                    if (onScreen) {
                        float srcSampleOffsetBiasedX = srcSampleOffsetX * kernelWeight;
                        float srcSampleOffsetBiasedY = srcSampleOffsetY * kernelWeight;

                        float distSq = srcSampleOffsetBiasedX * srcSampleOffsetBiasedX + 
                                       srcSampleOffsetBiasedY * srcSampleOffsetBiasedY;

                        float sampleWeight = Lanczos2ApproxSq(distSq);

                        uint32_t sampleIdx = (sampleY * inW + sampleX) * 4;

                        for (int c = 0; c < 4; c++) {
                            float sampleValue = inputData[sampleIdx + c];
                            colorWeighted[c] += sampleValue * sampleWeight;

                            if (c < 3) {
                                aabbMin[c] = std::min(aabbMin[c], sampleValue);
                                aabbMax[c] = std::max(aabbMax[c], sampleValue);
                            }
                        }
                        weightSum += sampleWeight;
                    }
                }
            }

            uint32_t outIdx = (y * outW + x) * 4;

            if (weightSum > 1e-6f) {
                for (int c = 0; c < 4; c++) {
                    float color = colorWeighted[c] / weightSum;

                    if (c < 3) {
                        color = std::clamp(color, aabbMin[c], aabbMax[c]);
                    }

                    outputData[outIdx + c] = color;
                }
            } else {
                int clampedX = std::max(0, std::min(static_cast<int>(inW) - 1, iSrcInputPosX));
                int clampedY = std::max(0, std::min(static_cast<int>(inH) - 1, iSrcInputPosY));
                uint32_t srcIdx = (clampedY * inW + clampedX) * 4;

                for (int c = 0; c < 4; c++) {
                    outputData[outIdx + c] = inputData[srcIdx + c];
                }
            }
        }
    }

    return FSR3_OK;
}

FSR3Result FSR2_RCAS(FSR3Context context, const FSR3DispatchParams* params) {
    if (!context || !params) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSR2ContextInternal* ctx = (FSR2ContextInternal*)context;

    if (ctx->sharpness <= 0.0f) {
        return FSR3_OK;
    }

    float* data = ctx->upsampledBuffer.data();
    uint32_t width = ctx->outputWidth;
    uint32_t height = ctx->outputHeight;
    float sharpness = ctx->sharpness;

    float* temp = ctx->rcasBuffer.data();
    memcpy(temp, data, width * height * 4 * sizeof(float));

    float sharpnessScale = exp2f(-sharpness * 2.0f);

    for (uint32_t y = 1; y < height - 1; y++) {
        for (uint32_t x = 1; x < width - 1; x++) {
            uint32_t idx = (y * width + x) * 4;

            float b = temp[((y - 1) * width + x) * 4];
            float d = temp[(y * width + (x - 1)) * 4];
            float e = temp[idx];
            float f = temp[(y * width + (x + 1)) * 4];
            float h = temp[((y + 1) * width + x) * 4];

            float b1 = temp[((y - 1) * width + x) * 4 + 1];
            float d1 = temp[(y * width + (x - 1)) * 4 + 1];
            float e1 = temp[idx + 1];
            float f1 = temp[(y * width + (x + 1)) * 4 + 1];
            float h1 = temp[((y + 1) * width + x) * 4 + 1];

            float b2 = temp[((y - 1) * width + x) * 4 + 2];
            float d2 = temp[(y * width + (x - 1)) * 4 + 2];
            float e2 = temp[idx + 2];
            float f2 = temp[(y * width + (x + 1)) * 4 + 2];
            float h2 = temp[((y + 1) * width + x) * 4 + 2];

            float minR = fminf(fminf(b, d), fminf(f, h));
            float maxR = fmaxf(fmaxf(b, d), fmaxf(f, h));
            float minG = fminf(fminf(b1, d1), fminf(f1, h1));
            float maxG = fmaxf(fmaxf(b1, d1), fmaxf(f1, h1));
            float minB = fminf(fminf(b2, d2), fminf(f2, h2));
            float maxB = fmaxf(fmaxf(b2, d2), fmaxf(f2, h2));

            float rangeR = maxR - minR;
            float rangeG = maxG - minG;
            float rangeB = maxB - minB;
            float maxRange = fmaxf(fmaxf(rangeR, rangeG), rangeB);

            float blurR = (b + d + e + f + h) * 0.2f;
            float blurG = (b1 + d1 + e1 + f1 + h1) * 0.2f;
            float blurB = (b2 + d2 + e2 + f2 + h2) * 0.2f;

            float edgeStrength = maxRange * sharpnessScale;
            float weight = 1.0f - fminf(edgeStrength, 1.0f);
            weight = weight * weight;

            float sharpenAmount = weight * sharpness;

            data[idx] = e + (e - blurR) * sharpenAmount;
            data[idx + 1] = e1 + (e1 - blurG) * sharpenAmount;
            data[idx + 2] = e2 + (e2 - blurB) * sharpenAmount;

            data[idx] = fmaxf(0.0f, fminf(1.0f, data[idx]));
            data[idx + 1] = fmaxf(0.0f, fminf(1.0f, data[idx + 1]));
            data[idx + 2] = fmaxf(0.0f, fminf(1.0f, data[idx + 2]));
            data[idx + 3] = temp[idx + 3];
        }
    }

    return FSR3_OK;
}

FSR3Result FSR2_Dispatch(FSR3Context context, const FSR3DispatchParams* params) {
    if (!context || !params) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSR2ValidationResult validation = FSR2_ValidateDispatchParams(params, FSR2_VALIDATE_ALL);
    if (validation.errorLevel == FSR2_VALIDATION_CRITICAL) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }
    if (validation.errorLevel == FSR2_VALIDATION_ERROR) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    std::lock_guard<std::mutex> lock(((FSR2ContextInternal*)context)->contextMutex);

    FSR2ContextInternal* ctx = (FSR2ContextInternal*)context;

    if (params->enableHighVelocityGhostReduction) {
        ctx->highVelocityGhostReduction = true;
        ctx->highVelocityGhostThreshold = 0.5f;
        ctx->highVelocityGhostScale = 1.0f;
    }

    // Copy input color data into tempBuffer before processing.
    // FSR2_Upsample reads from tempBuffer as input, and FSR2_TemporalAccumulate
    // reads from it as the "current frame" for temporal blending.
    if (params->colorTexture) {
        uint32_t inputSize = ctx->renderWidth * ctx->renderHeight * 4;
        memcpy(ctx->tempBuffer.data(), params->colorTexture, inputSize * sizeof(float));
    }

    FSR2_CalculateJitter(context, ctx->frameIndex, &ctx->jitterX, &ctx->jitterY);

    FSR3Result result = FSR2_ReprojectMotionVectors(context, params);
    if (result != FSR3_OK) {
        return result;
    }

    result = FSR2_Upsample(context, params);
    if (result != FSR3_OK) {
        return result;
    }

    result = FSR2_TemporalAccumulate(context, params);
    if (result != FSR3_OK) {
        return result;
    }

    result = FSR2_RCAS(context, params);
    if (result != FSR3_OK) {
        return result;
    }

    // Update history with current frame data for next frame's temporal reprojection
    uint32_t outputSize = ctx->outputWidth * ctx->outputHeight * 4;
    uint32_t mvSize = ctx->renderWidth * ctx->renderHeight * 2;

    memcpy(ctx->history[ctx->currentHistoryIndex].colorBuffer,
           ctx->upsampledBuffer.data(),
           outputSize * sizeof(float));

    // Store depth for next frame's motion estimation when no motion vectors provided
    if (params->depthTexture) {
        uint32_t depthSize = ctx->renderWidth * ctx->renderHeight * 4;
        // depthBuffer is outputWidth-sized but depth input is renderWidth-sized;
        // copy what fits (they may differ; store at render resolution into the
        // output-resolution buffer starting at offset 0)
        uint32_t copySize = std::min(depthSize, outputSize);
        memcpy(ctx->history[ctx->currentHistoryIndex].depthBuffer,
               params->depthTexture, copySize * sizeof(float));
    }

    // Store motion vectors for next frame's reference
    if (ctx->motionVectorBuffer.data()) {
        memcpy(ctx->history[ctx->currentHistoryIndex].motionVectors,
               ctx->motionVectorBuffer.data(), mvSize * sizeof(float));
    }

    ctx->currentHistoryIndex = (ctx->currentHistoryIndex + 1) % FSR2_MAX_HISTORY_FRAMES;
    if (ctx->historyCount < FSR2_MAX_HISTORY_FRAMES) {
        ctx->historyCount++;
    }

    ctx->totalFrames++;
    ctx->frameIndex++;

    return FSR3_OK;
}

FSR3Result FSR2_SetSharpness(FSR3Context context, float sharpness) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSR2ContextInternal* ctx = (FSR2ContextInternal*)context;
    ctx->sharpness = std::clamp(sharpness, 0.0f, 2.0f);

    printf("[FSR2] SetSharpness: %.2f\n", ctx->sharpness);
    return FSR3_OK;
}

FSR3Result FSR2_SetQualityMode(FSR3Context context, FSR3QualityMode mode) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSR2ContextInternal* ctx = (FSR2ContextInternal*)context;
    ctx->qualityMode = mode;

    printf("[FSR2] SetQualityMode: %d\n", mode);
    return FSR3_OK;
}

FSR3Result FSR2_SetMotionVectorScale(FSR3Context context, float scaleX, float scaleY) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSR2ContextInternal* ctx = (FSR2ContextInternal*)context;
    ctx->motionVectorScale[0] = scaleX;
    ctx->motionVectorScale[1] = scaleY;

    printf("[FSR2] SetMotionVectorScale: %.2f, %.2f\n", scaleX, scaleY);
    return FSR3_OK;
}

FSR3Result FSR2_SetDepthConfig(
    FSR3Context context,
    bool inverted,
    bool infinite,
    float nearPlane,
    float farPlane
) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSR2ContextInternal* ctx = (FSR2ContextInternal*)context;
    ctx->depthInverted = inverted;
    ctx->depthInfinite = infinite;
    ctx->nearPlane = nearPlane;
    ctx->farPlane = farPlane;

    printf("[FSR2] SetDepthConfig: inverted=%s, infinite=%s, near=%.2f, far=%.2f\n",
           inverted ? "true" : "false", infinite ? "true" : "false", nearPlane, farPlane);
    return FSR3_OK;
}

FSR3Result FSR2_ResetHistory(FSR3Context context) {
    if (!context) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSR2ContextInternal* ctx = (FSR2ContextInternal*)context;

    for (int i = 0; i < FSR2_MAX_HISTORY_FRAMES; i++) {
        if (ctx->history[i].colorBuffer) {
            memset(ctx->history[i].colorBuffer, 0, 
                   ctx->outputWidth * ctx->outputHeight * 4 * sizeof(float));
        }
        ctx->history[i].frameAge = -1;
        ctx->history[i].weight = 0.0f;
    }

    ctx->historyCount = 0;
    ctx->currentHistoryIndex = 0;
    ctx->frameIndex = 0;

    printf("[FSR2] \n");
    return FSR3_OK;
}

void FSR2_CalculateJitter(FSR3Context context, int frameIndex, float* outJitterX, float* outJitterY) {
    if (!context || !outJitterX || !outJitterY) {
        return;
    }

    FSR2ContextInternal* ctx = (FSR2ContextInternal*)context;

    float halton2 = Halton(frameIndex, 2);
    float halton3 = Halton(frameIndex, 3);

    *outJitterX = (halton2 - 0.5f) / ctx->renderWidth;
    *outJitterY = (halton3 - 0.5f) / ctx->renderHeight;
}

uint32_t FSR2_GetVersion(void) {
    return FSR3_MAKE_VERSION(2, 0, 0);
}

FSR3Result FSR2_GetOptimalSettings(
    uint32_t outputWidth,
    uint32_t outputHeight,
    FSR3QualityMode qualityMode,
    uint32_t* outRenderWidth,
    uint32_t* outRenderHeight
) {
    if (!outRenderWidth || !outRenderHeight) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    float scale = GetRenderScale(qualityMode);
    *outRenderWidth = (uint32_t)(outputWidth * scale);
    *outRenderHeight = (uint32_t)(outputHeight * scale);

    *outRenderWidth = (*outRenderWidth + 15) & ~15;
    *outRenderHeight = (*outRenderHeight + 15) & ~15;

    return FSR3_OK;
}

int FSR2_IsFeatureSupported(int feature) {
    // Feature IDs: 0=TemporalUpscale, 1=RCAS, 2=AutoExposure,
    //              3=DepthInverted, 4=MotionVectorsJitterCancellation
    switch (feature) {
        case 0:  // Temporal upscale - core FSR2 feature
        case 1:  // RCAS sharpening - always available in this implementation
        case 3:  // Depth inverted - supported
            return 1;
        case 2:  // Auto-exposure - not implemented in this CPU fallback
            return 0;
        case 4:  // Motion vector jitter cancellation - not supported
            return 0;
        default:
            return 0;
    }
}

FSR3Result FSR2_GetStats(FSR3Context context, FSR3Stats* outStats) {
    if (!context || !outStats) {
        return FSR3_ERROR_INVALID_ARGUMENT;
    }

    FSR2ContextInternal* ctx = (FSR2ContextInternal*)context;

    outStats->totalFrames = ctx->totalFrames;
    outStats->averageExecutionTime = ctx->averageExecutionTime;
    outStats->reprojectionError = ctx->reprojectionError;
    outStats->historyFrameCount = ctx->historyCount;

    return FSR3_OK;
}
#endif // FSR2_STANDALONE
