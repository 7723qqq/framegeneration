#include "ffx_opengl_backend.h"
#include "fsr3_globals.h"
#include "gl_extensions_windows.h"


#include <FidelityFX/host/ffx_fsr3upscaler.h>

#include <jni.h>

// JNI entry points need C linkage for JVM name binding (see fsr_jni_base.h).
#undef JNIEXPORT
#if defined(__cplusplus)
#define JNIEXPORT extern "C" FSR_JNI_API
#else
#define JNIEXPORT FSR_JNI_API
#endif
#if defined(_WIN32)
#define FSR_JNI_API __declspec(dllexport)
#else
#define FSR_JNI_API __attribute__((visibility("default")))
#endif

#include <windows.h>
#include <GL/GL.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <vector>
#include <map>
#include <mutex>
#include <chrono>
#include <memory>

#define LOG_TAG "FSR3GL"
#include "fsr_logger.h"

static std::mutex g_shaderMutex;
static GLuint g_cachedFlowProgram = 0;
static GLuint g_cachedVizProgram = 0;
static GLint g_flowLocCurrentColor = -1;
static GLint g_flowLocPrevColor = -1;
static GLint g_flowLocSize = -1;
static GLint g_flowLocScale = -1;
static GLint g_flowLocOutput = -1;
static GLint g_vizLocMotion = -1;
static GLint g_vizLocScale = -1;
static GLint g_vizLocOutput = -1;

#define MIN_MODEL_FILE_SIZE 12

struct FSR3GLContext {
    uint32_t renderWidth;
    uint32_t renderHeight;
    uint32_t displayWidth;
    uint32_t displayHeight;

    GLuint outputTexture;
    GLuint historyTexture;
    GLuint luminanceTexture;
    GLuint opticalFlowTexture;

    GLuint easuProgram;
    GLuint rcasProgram;
    GLuint accumulateProgram;
    GLuint luminanceProgram;
    GLuint frameGenProgram;
    GLuint opticalFlowProgram;
    GLuint compositeProgram;
    GLuint fsr4Program;

    GLint easuLocColor;
    GLint easuLocDepth;
    GLint easuLocMotion;
    GLint easuLocRenderSize;
    GLint easuLocDisplaySize;
    GLint easuLocJitter;
    GLint easuLocSharpness;
    GLint easuLocOutput;

    GLint rcasLocInput;
    GLint rcasLocSharpness;
    GLint rcasLocOutput;

    GLint accumLocCurrentColor;
    GLint accumLocPrevColor;
    GLint accumLocDepth;
    GLint accumLocMotion;
    GLint accumLocReactive;
    GLint accumLocOutput;
    GLint accumLocHistory;
    GLint accumLocRenderSize;
    GLint accumLocJitter;
    GLint accumLocDeltaTime;
    GLint accumLocFrameIndex;
    GLint accumLocReset;

    GLuint fbo;

    float sharpness;
    float jitterX;
    float jitterY;
    int32_t jitterIndex;
    int32_t jitterPhaseCount;

    bool enableFrameGen;
    bool resetHistory;
    bool initialized;
    bool hasPrevFrame;

    GLuint prevColorTexture;
    GLuint prevDepthTexture;
    GLuint prevMotionTexture;

    bool fsr4ModelLoaded;
    size_t fsr4ModelSize;
    std::vector<uint8_t> fsr4ModelData;
    GLuint fsr4ModelSSBO;
    GLuint fsr4WeightTexture;
    GLuint fsr4IntermediateTexture;
    int fsr4LayerCount;
    int fsr4NodeCount;

    uint64_t frameCount;
    float lastFrameTime;
    float totalTime;
    float avgFrameTime;

    int qualityMode;
    bool enableDepthInverted;
    FfxFsr3UpscalerContext* fsr3Context;

    GLuint tempTexture;
    uint32_t tempTextureWidth;
    uint32_t tempTextureHeight;

    FSR3GLContext() : 
        renderWidth(0), renderHeight(0), displayWidth(0), displayHeight(0),
        outputTexture(0), historyTexture(0), luminanceTexture(0), opticalFlowTexture(0),
        easuProgram(0), rcasProgram(0), accumulateProgram(0), luminanceProgram(0),
        frameGenProgram(0), opticalFlowProgram(0), compositeProgram(0), fsr4Program(0),
        easuLocColor(-1), easuLocDepth(-1), easuLocMotion(-1),
        easuLocRenderSize(-1), easuLocDisplaySize(-1), easuLocJitter(-1), easuLocSharpness(-1), easuLocOutput(-1),
        rcasLocInput(-1), rcasLocSharpness(-1), rcasLocOutput(-1),
        accumLocCurrentColor(-1), accumLocPrevColor(-1), accumLocDepth(-1),
        accumLocMotion(-1), accumLocReactive(-1), accumLocOutput(-1), accumLocHistory(-1),
        accumLocRenderSize(-1), accumLocJitter(-1), accumLocDeltaTime(-1),
        accumLocFrameIndex(-1), accumLocReset(-1),
        fbo(0), sharpness(0.5f), jitterX(0), jitterY(0),
        jitterIndex(0), jitterPhaseCount(0), enableFrameGen(false),
        resetHistory(false), initialized(false), hasPrevFrame(false),
        prevColorTexture(0), prevDepthTexture(0), prevMotionTexture(0),
        fsr4ModelLoaded(false), fsr4ModelSize(0), fsr4ModelSSBO(0),
        fsr4WeightTexture(0), fsr4IntermediateTexture(0),
        fsr4LayerCount(0), fsr4NodeCount(0),
        frameCount(0), lastFrameTime(0), totalTime(0), avgFrameTime(0),
        qualityMode(1), enableDepthInverted(false), fsr3Context(nullptr),
        tempTexture(0), tempTextureWidth(0), tempTextureHeight(0) {}
};

static std::map<jlong, std::unique_ptr<FSR3GLContext>> g_contexts;
static jlong g_nextContextId = 1;
static bool g_backendInitialized = false;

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

static int32_t ComputeJitterPhaseCount(int32_t renderWidth, int32_t displayWidth) {
    return (displayWidth + renderWidth - 1) / renderWidth;
}

#pragma warning(suppress: 4505)
static void CheckGLError(const char* operation) {
    GLenum error = glGetError();
    if (error != GL_NO_ERROR) {
        LOGE("OpenGL error at %s: 0x%x", operation, error);
    }
}

#pragma warning(suppress: 4505)
static float GetQualityScale(int qualityMode) {
    switch (qualityMode) {
        case 0: return 1.0f;
        case 1: return 1.0f / 1.5f;
        case 2: return 1.0f / 1.7f;
        case 3: return 1.0f / 2.0f;
        case 4: return 1.0f / 3.0f;
        default: return 1.0f / 1.5f;
    }
}

#pragma warning(suppress: 4505)
static const char* GetQualityModeName(int qualityMode) {
    switch (qualityMode) {
        case 0: return "Native";
        case 1: return "Quality";
        case 2: return "Balanced";
        case 3: return "Performance";
        case 4: return "Ultra Performance";
        default: return "Unknown";
    }
}

static const char* s_easuComputeShader = R"(#version 430 core

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D uColor;
layout(binding = 1) uniform sampler2D uDepth;
layout(binding = 2) uniform sampler2D uMotion;

layout(binding = 0, rgba16f) writeonly uniform image2D uOutput;

uniform vec2 uRenderSize;
uniform vec2 uDisplaySize;
uniform vec2 uJitter;
uniform float uSharpness;

#define FSR_EASU_F 1

float FsrEasuR(float x) { return x; }
float FsrEasuG(float x) { return x; }
float FsrEasuB(float x) { return x; }

float ffxReciprocal(float x) { return 1.0 / x; }
float ffxApproximateReciprocal(float x) {
    float y = 1.0 / x;
    return y;
}
float ffxApproximateReciprocalSquareRoot(float x) {
    return inversesqrt(x);
}

void fsrEasuTapF(
    inout vec3 aC,
    inout float aW,
    vec2 pixelOffset,
    vec2 gradientDirection,
    vec2 length,
    float negativeLobeStrength,
    float clippingPoint,
    vec3 color)
{
    vec2 rotatedOffset;
    rotatedOffset.x = (pixelOffset.x * gradientDirection.x) + (pixelOffset.y * gradientDirection.y);
    rotatedOffset.y = (pixelOffset.x * (-gradientDirection.y)) + (pixelOffset.y * gradientDirection.x);
    rotatedOffset *= length;
    float distanceSquared = rotatedOffset.x * rotatedOffset.x + rotatedOffset.y * rotatedOffset.y;
    distanceSquared = min(distanceSquared, clippingPoint);
    float weightB = (2.0 / 5.0) * distanceSquared - 1.0;
    float weightA = negativeLobeStrength * distanceSquared - 1.0;
    weightB *= weightB;
    weightA *= weightA;
    weightB = (25.0 / 16.0) * weightB - (25.0 / 16.0 - 1.0);
    float weight = weightB * weightA;
    aC += color * weight;
    aW += weight;
}

void fsrEasuSetF(
    inout vec2 direction,
    inout float length,
    vec2 pp,
    bool biS,
    bool biT,
    bool biU,
    bool biV,
    float lA,
    float lB,
    float lC,
    float lD,
    float lE)
{
    float weight = 0.0;
    if (biS) weight = (1.0 - pp.x) * (1.0 - pp.y);
    if (biT) weight = pp.x * (1.0 - pp.y);
    if (biU) weight = (1.0 - pp.x) * pp.y;
    if (biV) weight = pp.x * pp.y;

    float dc = lD - lC;
    float cb = lC - lB;
    float lengthX = max(abs(dc), abs(cb));
    lengthX = ffxApproximateReciprocal(lengthX);
    float directionX = lD - lB;
    direction.x += directionX * weight;
    lengthX = clamp(abs(directionX) * lengthX, 0.0, 1.0);
    lengthX *= lengthX;
    length += lengthX * weight;

    float ec = lE - lC;
    float ca = lC - lA;
    float lengthY = max(abs(ec), abs(ca));
    lengthY = ffxApproximateReciprocal(lengthY);
    float directionY = lE - lA;
    direction.y += directionY * weight;
    lengthY = clamp(abs(directionY) * lengthY, 0.0, 1.0);
    lengthY *= lengthY;
    length += lengthY * weight;
}

void ffxFsrEasuFloat(
    out vec3 pix,
    ivec2 ip,
    vec4 con0,
    vec4 con1,
    vec4 con2,
    vec4 con3)
{
    vec2 pp = vec2(ip) * con0.xy + con0.zw;
    vec2 fp = floor(pp);
    pp -= fp;

    vec2 p0 = fp * con1.xy + con1.zw;
    vec2 p1 = p0 + con2.xy;
    vec2 p2 = p0 + con2.zw;
    vec2 p3 = p0 + con3.xy;

    vec4 bczzR = textureGather(uColor, p0, 0);
    vec4 bczzG = textureGather(uColor, p0, 1);
    vec4 bczzB = textureGather(uColor, p0, 2);

    vec4 ijfeR = textureGather(uColor, p1, 0);
    vec4 ijfeG = textureGather(uColor, p1, 1);
    vec4 ijfeB = textureGather(uColor, p1, 2);

    vec4 klhgR = textureGather(uColor, p2, 0);
    vec4 klhgG = textureGather(uColor, p2, 1);
    vec4 klhgB = textureGather(uColor, p2, 2);

    vec4 zzonR = textureGather(uColor, p3, 0);
    vec4 zzonG = textureGather(uColor, p3, 1);
    vec4 zzonB = textureGather(uColor, p3, 2);

    vec4 bczzL = bczzB * 0.5 + (bczzR * 0.5 + bczzG);
    vec4 ijfeL = ijfeB * 0.5 + (ijfeR * 0.5 + ijfeG);
    vec4 klhgL = klhgB * 0.5 + (klhgR * 0.5 + klhgG);
    vec4 zzonL = zzonB * 0.5 + (zzonR * 0.5 + zzonG);

    float bL = bczzL.x;
    float cL = bczzL.y;
    float iL = ijfeL.x;
    float jL = ijfeL.y;
    float fL = ijfeL.z;
    float eL = ijfeL.w;
    float kL = klhgL.x;
    float lL = klhgL.y;
    float hL = klhgL.z;
    float gL = klhgL.w;
    float oL = zzonL.z;
    float nL = zzonL.w;

    vec2 dir = vec2(0.0);
    float len = 0.0;
    fsrEasuSetF(dir, len, pp, true,  false, false, false, bL, eL, fL, gL, jL);
    fsrEasuSetF(dir, len, pp, false, true,  false, false, cL, fL, gL, hL, kL);
    fsrEasuSetF(dir, len, pp, false, false, true,  false, fL, iL, jL, kL, nL);
    fsrEasuSetF(dir, len, pp, false, false, false, true,  gL, jL, kL, lL, oL);

    vec2 dir2 = dir * dir;
    float dirR = dir2.x + dir2.y;
    bool zro = dirR < (1.0 / 32768.0);
    dirR = ffxApproximateReciprocalSquareRoot(dirR);
    dirR = zro ? 1.0 : dirR;
    dir.x = zro ? 1.0 : dir.x;
    dir *= dirR;

    len = len * 0.5;
    len *= len;

    float stretch = (dir.x * dir.x + dir.y * dir.y) * ffxApproximateReciprocal(max(abs(dir.x), abs(dir.y)));
    vec2 len2 = vec2(1.0 + (stretch - 1.0) * len, 1.0 + (-0.5) * len);
    float lob = 0.5 + ((1.0 / 4.0 - 0.04) - 0.5) * len;
    float clp = ffxApproximateReciprocal(lob);

    vec3 min4 = min(min(vec3(ijfeR.z, ijfeG.z, ijfeB.z), vec3(klhgR.w, klhgG.w, klhgB.w)),
                    min(vec3(ijfeR.y, ijfeG.y, ijfeB.y), vec3(klhgR.x, klhgG.x, klhgB.x)));
    vec3 max4 = max(max(vec3(ijfeR.z, ijfeG.z, ijfeB.z), vec3(klhgR.w, klhgG.w, klhgB.w)),
                    max(vec3(ijfeR.y, ijfeG.y, ijfeB.y), vec3(klhgR.x, klhgG.x, klhgB.x)));

    vec3 aC = vec3(0.0);
    float aW = 0.0;
    fsrEasuTapF(aC, aW, vec2( 0.0, -1.0) - pp, dir, len2, lob, clp, vec3(bczzR.x, bczzG.x, bczzB.x));
    fsrEasuTapF(aC, aW, vec2( 1.0, -1.0) - pp, dir, len2, lob, clp, vec3(bczzR.y, bczzG.y, bczzB.y));
    fsrEasuTapF(aC, aW, vec2(-1.0,  1.0) - pp, dir, len2, lob, clp, vec3(ijfeR.x, ijfeG.x, ijfeB.x));
    fsrEasuTapF(aC, aW, vec2( 0.0,  1.0) - pp, dir, len2, lob, clp, vec3(ijfeR.y, ijfeG.y, ijfeB.y));
    fsrEasuTapF(aC, aW, vec2( 0.0,  0.0) - pp, dir, len2, lob, clp, vec3(ijfeR.z, ijfeG.z, ijfeB.z));
    fsrEasuTapF(aC, aW, vec2(-1.0,  0.0) - pp, dir, len2, lob, clp, vec3(ijfeR.w, ijfeG.w, ijfeB.w));
    fsrEasuTapF(aC, aW, vec2( 1.0,  1.0) - pp, dir, len2, lob, clp, vec3(klhgR.x, klhgG.x, klhgB.x));
    fsrEasuTapF(aC, aW, vec2( 2.0,  1.0) - pp, dir, len2, lob, clp, vec3(klhgR.y, klhgG.y, klhgB.y));
    fsrEasuTapF(aC, aW, vec2( 2.0,  0.0) - pp, dir, len2, lob, clp, vec3(klhgR.z, klhgG.z, klhgB.z));
    fsrEasuTapF(aC, aW, vec2( 1.0,  0.0) - pp, dir, len2, lob, clp, vec3(klhgR.w, klhgG.w, klhgB.w));
    fsrEasuTapF(aC, aW, vec2( 1.0,  2.0) - pp, dir, len2, lob, clp, vec3(zzonR.z, zzonG.z, zzonB.z));
    fsrEasuTapF(aC, aW, vec2( 0.0,  2.0) - pp, dir, len2, lob, clp, vec3(zzonR.w, zzonG.w, zzonB.w));

    pix = min(max4, max(min4, aC / aW));
}

void main() {
    ivec2 outPos = ivec2(gl_GlobalInvocationID.xy);
    if (outPos.x >= int(uDisplaySize.x) || outPos.y >= int(uDisplaySize.y)) return;

    vec2 inputViewportInPixels = uRenderSize;
    vec2 inputSizeInPixels = uRenderSize;
    vec2 outputSizeInPixels = uDisplaySize;

    vec4 con0, con1, con2, con3;

    con0.xy = inputViewportInPixels / outputSizeInPixels;
    con0.zw = vec2(0.5) * inputViewportInPixels / outputSizeInPixels - vec2(0.5);
    con1.xy = vec2(1.0) / inputSizeInPixels;
    con1.zw = vec2(1.0, -1.0) / inputSizeInPixels;
    con2.xy = vec2(-1.0, 2.0) / inputSizeInPixels;
    con2.zw = vec2(1.0, 2.0) / inputSizeInPixels;
    con3.xy = vec2(0.0, 4.0) / inputSizeInPixels;
    con3.zw = vec2(0.0);

    vec3 color;
    ffxFsrEasuFloat(color, outPos, con0, con1, con2, con3);

    imageStore(uOutput, outPos, vec4(color, 1.0));
}
)";

static const char* s_rcasComputeShader = R"(#version 430 core

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D uInput;
layout(binding = 0, rgba16f) writeonly uniform image2D uOutput;

uniform float uSharpness;

#define FSR_RCAS_F 1
#define FSR_RCAS_DENOISE 1
#define FSR_RCAS_LIMIT (0.25 - (1.0 / 16.0))

float ffxReciprocal(float x) { return 1.0 / x; }
float ffxApproximateReciprocalMedium(float x) {
    return 1.0 / x;
}

vec4 FsrRcasLoadF(ivec2 p) {
    return texelFetch(uInput, p, 0);
}

void FsrRcasInputF(inout float r, inout float g, inout float b) {

    float luminance = r * 0.2126 + g * 0.7152 + b * 0.0722;

    float toneMappedLuminance = luminance / (1.0 + luminance);

    float scale = (luminance > 0.0) ? (toneMappedLuminance / luminance) : 1.0;

    r *= scale;
    g *= scale;
    b *= scale;

    r = clamp(r, 0.0, 1.0);
    g = clamp(g, 0.0, 1.0);
    b = clamp(b, 0.0, 1.0);
}

void FsrRcasF(
    out float pixR,
    out float pixG,
    out float pixB,
    ivec2 ip,
    vec4 con)
{
    ivec2 sp = ip;
    vec3 b = FsrRcasLoadF(sp + ivec2(0, -1)).rgb;
    vec3 d = FsrRcasLoadF(sp + ivec2(-1, 0)).rgb;
    vec3 e = FsrRcasLoadF(sp).rgb;
    vec3 f = FsrRcasLoadF(sp + ivec2(1, 0)).rgb;
    vec3 h = FsrRcasLoadF(sp + ivec2(0, 1)).rgb;

    float bR = b.r;
    float bG = b.g;
    float bB = b.b;
    float dR = d.r;
    float dG = d.g;
    float dB = d.b;
    float eR = e.r;
    float eG = e.g;
    float eB = e.b;
    float fR = f.r;
    float fG = f.g;
    float fB = f.b;
    float hR = h.r;
    float hG = h.g;
    float hB = h.b;

    FsrRcasInputF(bR, bG, bB);
    FsrRcasInputF(dR, dG, dB);
    FsrRcasInputF(eR, eG, eB);
    FsrRcasInputF(fR, fG, fB);
    FsrRcasInputF(hR, hG, hB);

    float bL = bB * 0.5 + (bR * 0.5 + bG);
    float dL = dB * 0.5 + (dR * 0.5 + dG);
    float eL = eB * 0.5 + (eR * 0.5 + eG);
    float fL = fB * 0.5 + (fR * 0.5 + fG);
    float hL = hB * 0.5 + (hR * 0.5 + hG);

    float nz = 0.25 * bL + 0.25 * dL + 0.25 * fL + 0.25 * hL - eL;
    nz = clamp(abs(nz) * ffxApproximateReciprocalMedium(max(max(max(bL, dL), eL), max(fL, hL)) - min(min(min(bL, dL), eL), min(fL, hL))), 0.0, 1.0);
    nz = -0.5 * nz + 1.0;

    float mn4R = min(min(min(bR, dR), fR), hR);
    float mn4G = min(min(min(bG, dG), fG), hG);
    float mn4B = min(min(min(bB, dB), fB), hB);
    float mx4R = max(max(max(bR, dR), fR), hR);
    float mx4G = max(max(max(bG, dG), fG), hG);
    float mx4B = max(max(max(bB, dB), fB), hB);

    vec2 peakC = vec2(1.0, -1.0 * 4.0);

    float lowerLimiterMultiplier = clamp(eL / min(min(min(bL, dL), fL), hL), 0.0, 1.0);
    float hitMinR = mn4R * ffxReciprocal(4.0 * mx4R) * lowerLimiterMultiplier;
    float hitMinG = mn4G * ffxReciprocal(4.0 * mx4G) * lowerLimiterMultiplier;
    float hitMinB = mn4B * ffxReciprocal(4.0 * mx4B) * lowerLimiterMultiplier;
    float hitMaxR = (peakC.x - mx4R) * ffxReciprocal(4.0 * mn4R + peakC.y);
    float hitMaxG = (peakC.x - mx4G) * ffxReciprocal(4.0 * mn4G + peakC.y);
    float hitMaxB = (peakC.x - mx4B) * ffxReciprocal(4.0 * mn4B + peakC.y);

    float lobeR = max(-hitMinR, hitMaxR);
    float lobeG = max(-hitMinG, hitMaxG);
    float lobeB = max(-hitMinB, hitMaxB);
    float lobe = max(-FSR_RCAS_LIMIT, min(max(max(lobeR, lobeG), lobeB), 0.0)) * con.x;

    lobe *= nz;

    float rcpL = ffxApproximateReciprocalMedium(4.0 * lobe + 1.0);
    pixR = (lobe * bR + lobe * dR + lobe * hR + lobe * fR + eR) * rcpL;
    pixG = (lobe * bG + lobe * dG + lobe * hG + lobe * fG + eG) * rcpL;
    pixB = (lobe * bB + lobe * dB + lobe * hB + lobe * fB + eB) * rcpL;
}

void FsrRcasCon(out vec4 con, float sharpness) {
    sharpness = exp2(-sharpness);
    con = vec4(sharpness, sharpness, 0.0, 0.0);
}

void main() {
    ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size = textureSize(uInput, 0);
    if (pos.x >= size.x || pos.y >= size.y) return;

    vec4 con;
    FsrRcasCon(con, uSharpness);

    float r, g, b;
    FsrRcasF(r, g, b, pos, con);

    imageStore(uOutput, pos, vec4(r, g, b, 1.0));
}
)";

static const char* s_luminanceComputeShader = R"(#version 430 core

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D uInput;
layout(binding = 0, r16f) writeonly uniform image2D uOutput;

void main() {
    ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size = textureSize(uInput, 0);
    if (pos.x >= size.x || pos.y >= size.y) return;

    vec3 color = texelFetch(uInput, pos, 0).rgb;
    float luminance = dot(color, vec3(0.2126, 0.7152, 0.0722));

    imageStore(uOutput, pos, vec4(luminance, 0.0, 0.0, 1.0));
}
)";

static const char* s_accumulateComputeShader = R"(#version 430 core

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D uCurrentColor;
layout(binding = 1) uniform sampler2D uPrevColor;
layout(binding = 2) uniform sampler2D uDepth;
layout(binding = 3) uniform sampler2D uMotion;
layout(binding = 4) uniform sampler2D uReactive;

layout(binding = 0, rgba16f) writeonly uniform image2D uOutput;
layout(binding = 1, rgba16f) writeonly uniform image2D uHistory;

uniform vec2 uRenderSize;
uniform vec2 uJitter;
uniform float uDeltaTime;
uniform float uFrameIndex;
uniform int uReset;

#define LOCK_LIFETIME_REMAINING 0
#define LOCK_TEMPORAL_LUMA 1
#define FSR2_EPSILON 1e-03f
#define FSR2_FP16_MAX 65504.0f

float ffxMax3(float a, float b, float c) { return max(a, max(b, c)); }
float ffxMin3(float a, float b, float c) { return min(a, min(b, c)); }

vec3 RGBToYCoCg(vec3 rgb) {
    float Y = dot(rgb, vec3(0.25, 0.5, 0.25));
    float Co = dot(rgb, vec3(0.5, 0.0, -0.5));
    float Cg = dot(rgb, vec3(-0.25, 0.5, -0.25));
    return vec3(Y, Co, Cg);
}

vec3 YCoCgToRGB(vec3 ycocg) {
    float Y = ycocg.x;
    float Co = ycocg.y;
    float Cg = ycocg.z;
    float R = Y + Co - Cg;
    float G = Y + Cg;
    float B = Y - Co - Cg;
    return vec3(R, G, B);
}

float RGBToLuma(vec3 rgb) {
    return dot(rgb, vec3(0.2126, 0.7152, 0.0722));
}

vec3 Tonemap(vec3 rgb) {
    return rgb / (max(max(0.0, rgb.r), max(rgb.g, rgb.b)) + 1.0);
}

vec3 InverseTonemap(vec3 rgb) {
    return rgb / max(1e-03, 1.0 - max(max(rgb.r, max(rgb.g, rgb.b))));
}

float GetPxHrVelocity(vec2 motionVector, vec2 displaySize) {
    return length(motionVector * displaySize);
}

struct RectificationBox {
    vec3 boxCenter;
    vec3 boxVec;
    vec3 aabbMin;
    vec3 aabbMax;
    float fBoxCenterWeight;
};

void RectificationBoxReset(inout RectificationBox box) {
    box.fBoxCenterWeight = 0.0;
    box.boxCenter = vec3(0.0);
    box.boxVec = vec3(0.0);
    box.aabbMin = vec3(FSR2_FP16_MAX);
    box.aabbMax = vec3(-FSR2_FP16_MAX);
}

void RectificationBoxAddSample(inout RectificationBox box, vec3 colorSample, float fSampleWeight, bool bInitialSample) {
    if (bInitialSample) {
        box.aabbMin = colorSample;
        box.aabbMax = colorSample;
        box.boxCenter = colorSample * fSampleWeight;
        box.boxVec = colorSample * colorSample * fSampleWeight;
        box.fBoxCenterWeight = fSampleWeight;
    } else {
        box.aabbMin = min(box.aabbMin, colorSample);
        box.aabbMax = max(box.aabbMax, colorSample);
        box.boxCenter += colorSample * fSampleWeight;
        box.boxVec += colorSample * colorSample * fSampleWeight;
        box.fBoxCenterWeight += fSampleWeight;
    }
}

void RectificationBoxComputeVarianceBoxData(inout RectificationBox box) {
    box.fBoxCenterWeight = abs(box.fBoxCenterWeight) > FSR2_EPSILON ? box.fBoxCenterWeight : 1.0;
    box.boxCenter /= box.fBoxCenterWeight;
    box.boxVec /= box.fBoxCenterWeight;
    vec3 stdDev = sqrt(abs(box.boxVec - box.boxCenter * box.boxCenter));
    box.boxVec = stdDev;
}

vec3 ComputeUpsampledColorAndWeight(
    vec2 fLrUv,
    vec2 renderSize,
    sampler2D currentColor,
    inout RectificationBox clippingBox,
    float fThisFrameReactiveFactor)
{
    vec2 fPxSample = fLrUv * renderSize - vec2(0.5);
    ivec2 iBasePos = ivec2(floor(fPxSample));
    vec2 fPxFrac = fract(fPxSample);

    float lanczosWeight[4][4];
    float totalWeight = 0.0;
    vec3 upsampledColor = vec3(0.0);

    RectificationBoxReset(clippingBox);
    bool bInitialSample = true;

    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            ivec2 samplePos = iBasePos + ivec2(x - 1, y - 1);
            samplePos = clamp(samplePos, ivec2(0), ivec2(renderSize) - ivec2(1));

            vec3 color = texelFetch(currentColor, samplePos, 0).rgb;

            vec2 offset = vec2(x - 1, y - 1) - fPxFrac;
            float dist = length(offset);
            float weight = 0.0;

            if (dist < 2.0) {
                float lanczos = dist * 0.5 * 3.14159265;
                weight = sin(lanczos) / lanczos * sin(lanczos * 0.5) / (lanczos * 0.5);
                weight = weight * weight;
            }

            if (weight > 0.001) {
                upsampledColor += color * weight;
                totalWeight += weight;

                RectificationBoxAddSample(clippingBox, color, weight, bInitialSample);
                bInitialSample = false;
            }
        }
    }

    RectificationBoxComputeVarianceBoxData(clippingBox);

    if (totalWeight > 0.001) {
        upsampledColor /= totalWeight;
    }

    float upsampledWeight = totalWeight / 12.0;

    return vec3(upsampledColor, upsampledWeight);
}

void Accumulate(
    vec3 fHistoryColor,
    inout vec3 fAccumulation,
    vec4 fUpsampledColorAndWeight)
{
    fAccumulation = max(vec3(FSR2_EPSILON), fAccumulation + fUpsampledColorAndWeight.www);

    vec3 fAlpha = fUpsampledColorAndWeight.www / fAccumulation;
    fHistoryColor = mix(fHistoryColor, fUpsampledColorAndWeight.xyz, fAlpha);
}

void RectifyHistory(
    RectificationBox clippingBox,
    inout vec3 fHistoryColor,
    inout vec3 fAccumulation,
    float fLockContributionThisFrame,
    float fTemporalReactiveFactor,
    float fLumaInstabilityFactor,
    float fHrVelocity,
    float fDepthClipFactor,
    float fAccumulationMask,
    vec2 downscaleFactor)
{
    float fScaleFactorInfluence = min(20.0, pow(1.0 / length(downscaleFactor.x * downscaleFactor.y), 3.0));

    float fVelocityFactor = clamp(fHrVelocity / 20.0, 0.0, 1.0);
    float fBoxScaleT = max(fDepthClipFactor, max(fAccumulationMask, fVelocityFactor));
    float fBoxScale = mix(fScaleFactorInfluence, 1.0, fBoxScaleT);

    vec3 fScaledBoxVec = clippingBox.boxVec * fBoxScale;
    vec3 boxMin = clippingBox.boxCenter - fScaledBoxVec;
    vec3 boxMax = clippingBox.boxCenter + fScaledBoxVec;

    boxMin = max(clippingBox.aabbMin, boxMin);
    boxMax = min(clippingBox.aabbMax, boxMax);

    if (any(greaterThan(boxMin, fHistoryColor)) || any(greaterThan(fHistoryColor, boxMax))) {
        vec3 fClampedHistoryColor = clamp(fHistoryColor, boxMin, boxMax);

        vec3 fHistoryContribution = max(vec3(fLumaInstabilityFactor), vec3(fLockContributionThisFrame));

        float fReactiveContribution = 1.0 - pow(fTemporalReactiveFactor, 1.0 / 2.0);
        fHistoryContribution *= fReactiveContribution;

        fHistoryColor = mix(fClampedHistoryColor, fHistoryColor, clamp(fHistoryContribution));

        vec3 fAccumulationMin = min(fAccumulation, vec3(0.1));
        fAccumulation = mix(fAccumulationMin, fAccumulation, clamp(fHistoryContribution));
    }
}

void KillLock(inout vec2 fLockStatus) {
    fLockStatus[LOCK_LIFETIME_REMAINING] = 0.0;
}

void FinalizeLockStatus(
    vec2 fHrUv,
    vec2 fMotionVector,
    inout vec2 fLockStatus,
    float fUpsampledWeight,
    int jitterSequenceLength,
    float fAverageLanczosWeightPerFrame)
{
    vec2 fEstimatedUvNextFrame = fHrUv - fMotionVector;
    bool bIsUvInside = all(greaterThanEqual(fEstimatedUvNextFrame, vec2(0.0))) && 
                       all(lessThanEqual(fEstimatedUvNextFrame, vec2(1.0)));

    if (!bIsUvInside) {
        KillLock(fLockStatus);
    } else {
        float fLifetimeDecreaseLanczosMax = float(jitterSequenceLength) * fAverageLanczosWeightPerFrame;
        float fLifetimeDecrease = fUpsampledWeight / fLifetimeDecreaseLanczosMax;
        fLockStatus[LOCK_LIFETIME_REMAINING] = max(0.0, fLockStatus[LOCK_LIFETIME_REMAINING] - fLifetimeDecrease);
    }
}

void main() {
    ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
    if (pos.x >= int(uRenderSize.x) || pos.y >= int(uRenderSize.y)) return;

    vec2 uv = (vec2(pos) + 0.5) / uRenderSize;
    vec2 fHrUv = uv;

    vec3 currentColor = texelFetch(uCurrentColor, pos, 0).rgb;

    vec3 neighborColors[9];
    int idx = 0;
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            ivec2 samplePos = pos + ivec2(x, y);
            samplePos = clamp(samplePos, ivec2(0), ivec2(uRenderSize) - ivec2(1));
            neighborColors[idx++] = texelFetch(uCurrentColor, samplePos, 0).rgb;
        }
    }

    vec3 neighborMin = neighborColors[0];
    vec3 neighborMax = neighborColors[0];
    for (int i = 1; i < 9; i++) {
        neighborMin = min(neighborMin, neighborColors[i]);
        neighborMax = max(neighborMax, neighborColors[i]);
    }

    vec3 neighborAvg = (neighborMin + neighborMax) * 0.5;
    vec3 neighborExt = (neighborMax - neighborMin) * 0.5;
    neighborMin = neighborAvg - neighborExt * 1.5;
    neighborMax = neighborAvg + neighborExt * 1.5;

    vec2 motion = vec2(0.0);
    if (textureSize(uMotion, 0).x > 0) {
        motion = texelFetch(uMotion, pos, 0).rg;
    }

    float reactive = 0.0;
    if (textureSize(uReactive, 0).x > 0) {
        reactive = texelFetch(uReactive, pos, 0).r;
    }

    vec2 prevUV = uv - motion;

    vec3 historyColor = vec3(0.0);
    float blendWeight = 0.0;

    bool validHistory = (uReset == 0) && 
                        all(greaterThanEqual(prevUV, vec2(0.0))) && 
                        all(lessThanEqual(prevUV, vec2(1.0)));

    vec2 fLockStatus = vec2(0.0);
    float fLockContributionThisFrame = 0.0;

    if (validHistory) {
        historyColor = texture(uPrevColor, prevUV).rgb;

        historyColor = clamp(historyColor, neighborMin, neighborMax);

        float currentLuma = RGBToLuma(currentColor);
        float historyLuma = RGBToLuma(historyColor);
        float lumaDiff = abs(currentLuma - historyLuma) / max(currentLuma + historyLuma, 0.001);

        float fHrVelocity = GetPxHrVelocity(motion, uRenderSize);
        float velocityFactor = clamp(fHrVelocity / 20.0, 0.0, 1.0);

        blendWeight = 0.9 * (1.0 - reactive) * (1.0 - lumaDiff * 2.0) * (1.0 - velocityFactor);
        blendWeight = clamp(blendWeight, 0.0, 0.95);

        fLockStatus[LOCK_LIFETIME_REMAINING] = blendWeight;
        fLockStatus[LOCK_TEMPORAL_LUMA] = currentLuma;
        fLockContributionThisFrame = blendWeight;
    }

    RectificationBox clippingBox;
    vec4 fUpsampledColorAndWeight = vec4(currentColor, 1.0);
    fUpsampledColorAndWeight.xyz = ComputeUpsampledColorAndWeight(uv, uRenderSize, uCurrentColor, clippingBox, reactive);
    fUpsampledColorAndWeight.w = 0.74;

    vec3 fAccumulation = vec3(1.0);

    if (validHistory) {
        RectifyHistory(
            clippingBox,
            historyColor,
            fAccumulation,
            fLockContributionThisFrame,
            reactive,
            0.0,
            GetPxHrVelocity(motion, uRenderSize),
            0.0,
            0.0,
            vec2(1.0));

        Accumulate(historyColor, fAccumulation, fUpsampledColorAndWeight);
    } else {
        historyColor = YCoCgToRGB(RGBToYCoCg(fUpsampledColorAndWeight.xyz));
    }

    FinalizeLockStatus(fHrUv, motion, fLockStatus, fUpsampledColorAndWeight.w, 8, 0.74 / 12.0);

    vec3 result = historyColor;

    imageStore(uOutput, pos, vec4(result, 1.0));
    imageStore(uHistory, pos, vec4(result, fLockStatus[LOCK_LIFETIME_REMAINING]));
}
)";

static const char* s_opticalFlowComputeShader = R"(#version 430 core

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D uCurrentColor;
layout(binding = 1) uniform sampler2D uPrevColor;

layout(binding = 0, rg16f) writeonly uniform image2D uOutputFlow;

uniform vec2 uSize;
uniform float uScale;

#define OPTICAL_FLOW_WINDOW_SIZE 5
#define OPTICAL_FLOW_MAX_ITERATIONS 10
#define OPTICAL_FLOW_EPSILON 0.001

float RGBToLuma(vec3 rgb) {
    return dot(rgb, vec3(0.2126, 0.7152, 0.0722));
}

float GetPixelLuma(sampler2D tex, ivec2 pos, ivec2 size) {
    pos = clamp(pos, ivec2(0), size - ivec2(1));
    return RGBToLuma(texelFetch(tex, pos, 0).rgb);
}

vec2 ComputeGradient(sampler2D tex, ivec2 pos, ivec2 size) {
    float left = GetPixelLuma(tex, pos + ivec2(-1, 0), size);
    float right = GetPixelLuma(tex, pos + ivec2(1, 0), size);
    float up = GetPixelLuma(tex, pos + ivec2(0, -1), size);
    float down = GetPixelLuma(tex, pos + ivec2(0, 1), size);

    float gx = (right - left) * 0.5;
    float gy = (down - up) * 0.5;

    return vec2(gx, gy);
}

struct StructureTensor {
    float Ixx;
    float Ixy;
    float Iyy;
    float Ixt;
    float Iyt;
};

StructureTensor ComputeStructureTensor(
    sampler2D currentTex,
    sampler2D prevTex,
    ivec2 pos,
    ivec2 size,
    vec2 flowHint)
{
    StructureTensor st;
    st.Ixx = 0.0;
    st.Ixy = 0.0;
    st.Iyy = 0.0;
    st.Ixt = 0.0;
    st.Iyt = 0.0;

    int halfWindow = OPTICAL_FLOW_WINDOW_SIZE / 2;
    float weightSum = 0.0;

    for (int dy = -halfWindow; dy <= halfWindow; dy++) {
        for (int dx = -halfWindow; dx <= halfWindow; dx++) {
            ivec2 samplePos = pos + ivec2(dx, dy);
            samplePos = clamp(samplePos, ivec2(0), size - ivec2(1));

            float weight = 1.0;
            float dist = length(vec2(dx, dy));
            if (dist > 0.0) {
                weight = exp(-dist * dist / (2.0 * float(halfWindow) * float(halfWindow)));
            }

            vec2 grad = ComputeGradient(currentTex, samplePos, size);

            float currentLuma = GetPixelLuma(currentTex, samplePos, size);

            vec2 prevSamplePos = vec2(samplePos) - flowHint;
            ivec2 prevPosI = ivec2(floor(prevSamplePos));
            vec2 prevFrac = fract(prevSamplePos);

            prevPosI = clamp(prevPosI, ivec2(0), size - ivec2(2));

            float prevLuma00 = GetPixelLuma(prevTex, prevPosI, size);
            float prevLuma10 = GetPixelLuma(prevTex, prevPosI + ivec2(1, 0), size);
            float prevLuma01 = GetPixelLuma(prevTex, prevPosI + ivec2(0, 1), size);
            float prevLuma11 = GetPixelLuma(prevTex, prevPosI + ivec2(1, 1), size);

            float prevLuma = mix(
                mix(prevLuma00, prevLuma10, prevFrac.x),
                mix(prevLuma01, prevLuma11, prevFrac.x),
                prevFrac.y
            );

            float dt = currentLuma - prevLuma;

            st.Ixx += grad.x * grad.x * weight;
            st.Ixy += grad.x * grad.y * weight;
            st.Iyy += grad.y * grad.y * weight;
            st.Ixt += grad.x * dt * weight;
            st.Iyt += grad.y * dt * weight;
            weightSum += weight;
        }
    }

    if (weightSum > 0.0) {
        st.Ixx /= weightSum;
        st.Ixy /= weightSum;
        st.Iyy /= weightSum;
        st.Ixt /= weightSum;
        st.Iyt /= weightSum;
    }

    return st;
}

vec2 SolveFlow(StructureTensor st, float lambda) {
    float det = st.Ixx * st.Iyy - st.Ixy * st.Ixy;

    if (abs(det) < 1e-8) {
        return vec2(0.0);
    }

    st.Ixx += lambda;
    st.Iyy += lambda;

    det = st.Ixx * st.Iyy - st.Ixy * st.Ixy;

    vec2 flow;
    flow.x = (st.Iyy * (-st.Ixt) - st.Ixy * (-st.Iyt)) / det;
    flow.y = (st.Ixx * (-st.Iyt) - st.Ixy * (-st.Ixt)) / det;

    return flow;
}

vec2 ComputeOpticalFlow(
    sampler2D currentTex,
    sampler2D prevTex,
    ivec2 pos,
    ivec2 size,
    vec2 initialFlow)
{
    vec2 flow = initialFlow;

    for (int iter = 0; iter < OPTICAL_FLOW_MAX_ITERATIONS; iter++) {
        StructureTensor st = ComputeStructureTensor(currentTex, prevTex, pos, size, flow);

        float lambda = 0.1 * (1.0 + float(iter) * 0.1);

        vec2 deltaFlow = SolveFlow(st, lambda);

        flow += deltaFlow;

        if (length(deltaFlow) < OPTICAL_FLOW_EPSILON) {
            break;
        }
    }

    return flow;
}

vec2 ComputePyramidalOpticalFlow(
    sampler2D currentTex,
    sampler2D prevTex,
    ivec2 pos,
    ivec2 size)
{
    vec2 flow = vec2(0.0);

    float pyramidScale = 0.5;
    int pyramidLevels = 3;

    for (int level = pyramidLevels - 1; level >= 0; level--) {
        float scale = pow(pyramidScale, float(level));
        ivec2 levelSize = ivec2(vec2(size) * scale);
        ivec2 levelPos = ivec2(vec2(pos) * scale);

        levelPos = clamp(levelPos, ivec2(0), levelSize - ivec2(1));

        vec2 levelFlow = flow / scale;

        levelFlow = ComputeOpticalFlow(currentTex, prevTex, levelPos, levelSize, levelFlow);

        flow = levelFlow * scale;
    }

    return flow;
}

void main() {
    ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
    if (pos.x >= int(uSize.x) || pos.y >= int(uSize.y)) return;

    ivec2 size = ivec2(uSize);

    vec2 initialFlow = vec2(0.0);

    vec2 flow = ComputePyramidalOpticalFlow(uCurrentColor, uPrevColor, pos, size);

    flow = ComputeOpticalFlow(uCurrentColor, uPrevColor, pos, size, flow);

    flow *= uScale;

    float maxFlow = 32.0;
    if (length(flow) > maxFlow) {
        flow = normalize(flow) * maxFlow;
    }

    float confidence = 1.0 - min(1.0, length(flow) / maxFlow);

    imageStore(uOutputFlow, pos, vec4(flow, confidence, 1.0));
}
)";

static const char* s_frameGenComputeShader = R"(#version 430 core

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D uCurrentColor;
layout(binding = 1) uniform sampler2D uPrevColor;
layout(binding = 2) uniform sampler2D uCurrentDepth;
layout(binding = 3) uniform sampler2D uPrevDepth;
layout(binding = 4) uniform sampler2D uMotion;
layout(binding = 5) uniform sampler2D uOpticalFlow;

layout(binding = 0, rgba16f) writeonly uniform image2D uOutput;

uniform vec2 uResolution;
uniform vec2 uRenderResolution;
uniform float uDeltaTime;
uniform float uInterpolationFactor;

#define FRAME_GEN_PATCH_SIZE 8
#define FRAME_GEN_SEARCH_RADIUS 2
#define FRAME_GEN_DISOCCLUSION_THRESHOLD 0.1
#define FRAME_GEN_MOTION_BLUR_THRESHOLD 0.02

float RGBToLuma(vec3 rgb) {
    return dot(rgb, vec3(0.2126, 0.7152, 0.0722));
}

vec3 RGBToYCoCg(vec3 rgb) {
    float Y = dot(rgb, vec3(0.25, 0.5, 0.25));
    float Co = dot(rgb, vec3(0.5, 0.0, -0.5));
    float Cg = dot(rgb, vec3(-0.25, 0.5, -0.25));
    return vec3(Y, Co, Cg);
}

vec3 YCoCgToRGB(vec3 ycocg) {
    float Y = ycocg.x;
    float Co = ycocg.y;
    float Cg = ycocg.z;
    float R = Y + Co - Cg;
    float G = Y + Cg;
    float B = Y - Co - Cg;
    return vec3(R, G, B);
}

float ComputeDisocclusionWeight(
    vec2 uv,
    vec2 motion,
    sampler2D currentDepth,
    sampler2D prevDepth,
    vec2 resolution)
{
    float currentDepth = texture(currentDepth, uv).r;

    vec2 prevUV = uv - motion;
    if (any(lessThan(prevUV, vec2(0.0))) || any(greaterThan(prevUV, vec2(1.0)))) {
        return 1.0;
    }

    float prevDepth = texture(prevDepth, prevUV).r;

    float depthDiff = abs(currentDepth - prevDepth);

    float disocclusionWeight = smoothstep(0.0, FRAME_GEN_DISOCCLUSION_THRESHOLD, depthDiff);

    return disocclusionWeight;
}

vec3 WarpColor(
    sampler2D colorTex,
    vec2 uv,
    vec2 motion,
    float factor)
{
    vec2 warpedUV = uv - motion * factor;

    if (any(lessThan(warpedUV, vec2(0.0))) || any(greaterThan(warpedUV, vec2(1.0)))) {
        return vec3(0.0);
    }

    return texture(colorTex, warpedUV).rgb;
}

vec3 BicubicSample(sampler2D tex, vec2 uv, vec2 texelSize) {
    vec2 texel = uv * texelSize - 0.5;
    ivec2 texelI = ivec2(floor(texel));
    vec2 f = fract(texel);

    vec3 sum = vec3(0.0);
    float weightSum = 0.0;

    for (int y = -1; y <= 2; y++) {
        for (int x = -1; x <= 2; x++) {
            ivec2 samplePos = texelI + ivec2(x, y);
            samplePos = clamp(samplePos, ivec2(0), ivec2(texelSize) - ivec2(1));

            vec2 offset = vec2(x, y) - f;
            float dist = length(offset);

            float weight = 1.0;
            if (dist < 2.0) {
                float a = 2.0 - dist;
                weight = (a * a * a) / 6.0;
                if (dist < 1.0) {
                    weight = (dist * dist * (dist - 2.0) * 3.0 + 4.0) / 6.0;
                }
            }

            sum += texelFetch(tex, samplePos, 0).rgb * weight;
            weightSum += weight;
        }
    }

    return sum / max(weightSum, 0.001);
}

vec3 ComputeMotionCompensatedColor(
    vec2 uv,
    vec2 motion,
    vec2 opticalFlow,
    sampler2D currentColor,
    sampler2D prevColor,
    sampler2D currentDepth,
    sampler2D prevDepth,
    float factor,
    vec2 resolution,
    vec2 renderResolution)
{
    vec2 adjustedMotion = motion + opticalFlow * 0.5;

    vec3 currentWarped = WarpColor(currentColor, uv, adjustedMotion, factor);
    vec3 prevWarped = WarpColor(prevColor, uv, adjustedMotion, factor - 1.0);

    float disocclusionCurrent = ComputeDisocclusionWeight(uv, adjustedMotion * factor, currentDepth, prevDepth, resolution);
    float disocclusionPrev = ComputeDisocclusionWeight(uv, adjustedMotion * (factor - 1.0), currentDepth, prevDepth, resolution);

    float currentWeight = 1.0 - disocclusionCurrent;
    float prevWeight = 1.0 - disocclusionPrev;

    currentWeight = max(currentWeight, 0.1);
    prevWeight = max(prevWeight, 0.1);

    float totalWeight = currentWeight + prevWeight;

    vec3 blendedColor = (currentWarped * currentWeight + prevWarped * prevWeight) / totalWeight;

    return blendedColor;
}

vec3 ComputePatchBasedInterpolation(
    vec2 uv,
    vec2 motion,
    sampler2D currentColor,
    sampler2D prevColor,
    float factor,
    vec2 resolution)
{
    vec2 texelSize = resolution;
    vec3 currentColorSample = texture(currentColor, uv).rgb;

    vec2 prevUV = uv - motion;
    vec3 prevColorSample = texture(prevColor, prevUV).rgb;

    vec3 currentYCoCg = RGBToYCoCg(currentColorSample);
    vec3 prevYCoCg = RGBToYCoCg(prevColorSample);

    vec3 interpolatedYCoCg = mix(prevYCoCg, currentYCoCg, factor);

    return YCoCgToRGB(interpolatedYCoCg);
}

void main() {
    ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
    if (pos.x >= int(uResolution.x) || pos.y >= int(uResolution.y)) return;

    vec2 uv = (vec2(pos) + 0.5) / uResolution;

    vec2 motion = texture(uMotion, uv).rg;
    vec2 opticalFlow = texture(uOpticalFlow, uv).rg;

    float motionMagnitude = length(motion);

    vec3 result;

    if (motionMagnitude < FRAME_GEN_MOTION_BLUR_THRESHOLD) {
        result = texture(uCurrentColor, uv).rgb;
    } else {
        result = ComputeMotionCompensatedColor(
            uv,
            motion,
            opticalFlow,
            uCurrentColor,
            uPrevColor,
            uCurrentDepth,
            uPrevDepth,
            uInterpolationFactor,
            uResolution,
            uRenderResolution
        );

        vec3 patchResult = ComputePatchBasedInterpolation(
            uv,
            motion,
            uCurrentColor,
            uPrevColor,
            uInterpolationFactor,
            uResolution
        );

        float disocclusion = ComputeDisocclusionWeight(uv, motion * uInterpolationFactor, uCurrentDepth, uPrevDepth, uResolution);
        result = mix(result, patchResult, disocclusion * 0.5);
    }

    imageStore(uOutput, pos, vec4(result, 1.0));
}
)";

static const char* s_motionVectorVisualizeShader = R"(#version 430 core

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D uMotion;
layout(binding = 0, rgba8) writeonly uniform image2D uOutput;

uniform vec2 uScale;

vec3 AngleToColor(float angle) {
    vec3 color;
    float hue = (angle + 3.14159) / (2.0 * 3.14159);

    float h = hue * 6.0;
    float c = 1.0;
    float x = c * (1.0 - abs(mod(h, 2.0) - 1.0));

    if (h < 1.0) color = vec3(c, x, 0.0);
    else if (h < 2.0) color = vec3(x, c, 0.0);
    else if (h < 3.0) color = vec3(0.0, c, x);
    else if (h < 4.0) color = vec3(0.0, x, c);
    else if (h < 5.0) color = vec3(x, 0.0, c);
    else color = vec3(c, 0.0, x);

    return color;
}

void main() {
    ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size = textureSize(uMotion, 0);
    if (pos.x >= size.x || pos.y >= size.y) return;

    vec2 motion = texelFetch(uMotion, pos, 0).rg;

    float magnitude = length(motion) / length(uScale);
    float angle = atan(motion.y, motion.x);

    vec3 color = AngleToColor(angle);
    color *= clamp(magnitude * 2.0, 0.2, 1.0);

    if (magnitude < 0.01) {
        color = vec3(0.5);
    }

    imageStore(uOutput, pos, vec4(color, 1.0));
}
)";

static GLuint CompileComputeShader(const char* source) {
    GLuint shader = FSR3OpenGL::GLExtensions::glCreateShader(GL_COMPUTE_SHADER);
    FSR3OpenGL::GLExtensions::glShaderSource(shader, 1, &source, nullptr);
    FSR3OpenGL::GLExtensions::glCompileShader(shader);

    GLint success;
    FSR3OpenGL::GLExtensions::glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        char log[2048];
        FSR3OpenGL::GLExtensions::glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
        LOG_ERROR("Compute shader compilation failed: %s", log);
        FSR3OpenGL::GLExtensions::glDeleteShader(shader);
        return 0;
    }

    GLuint program = FSR3OpenGL::GLExtensions::glCreateProgram();
    FSR3OpenGL::GLExtensions::glAttachShader(program, shader);
    FSR3OpenGL::GLExtensions::glLinkProgram(program);

    FSR3OpenGL::GLExtensions::glGetProgramiv(program, GL_LINK_STATUS, &success);
    if (!success) {
        char log[2048];
        FSR3OpenGL::GLExtensions::glGetProgramInfoLog(program, sizeof(log), nullptr, log);
        LOG_ERROR("Program linking failed: %s", log);
        FSR3OpenGL::GLExtensions::glDeleteProgram(program);
        FSR3OpenGL::GLExtensions::glDeleteShader(shader);
        return 0;
    }

    FSR3OpenGL::GLExtensions::glDeleteShader(shader);
    return program;
}

static GLuint CreateTexture2D(uint32_t width, uint32_t height, GLenum internalFormat, GLenum format, GLenum type) {
    GLuint tex;
    GLenum err;

    FSR3OpenGL::GLExtensions::glGenTextures(1, &tex);
    err = glGetError();
    if (err != GL_NO_ERROR || tex == 0) {
        LOG_ERROR("CreateTexture2D: glGenTextures failed, error=0x%x, tex=%u", err, tex);
        return 0;
    }

    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, tex);
    err = glGetError();
    if (err != GL_NO_ERROR) {
        LOG_ERROR("CreateTexture2D: glBindTexture failed, error=0x%x", err);
        FSR3OpenGL::GLExtensions::glDeleteTextures(1, &tex);
        return 0;
    }

    FSR3OpenGL::GLExtensions::glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0, format, type, nullptr);
    err = glGetError();
    if (err != GL_NO_ERROR) {
        LOG_ERROR("CreateTexture2D: glTexImage2D failed, error=0x%x, size=%ux%u, format=0x%x", err, width, height, internalFormat);
        FSR3OpenGL::GLExtensions::glDeleteTextures(1, &tex);
        return 0;
    }

    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    FSR3OpenGL::GLExtensions::glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, 0);
    return tex;
}

extern "C" {

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeInitializeOpenGLBackend__(JNIEnv* env, jclass cls) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (g_backendInitialized) return JNI_TRUE;

    if (!FSR3OpenGL::GLExtensions::Initialize()) {
        LOG_ERROR("OpenGL extension initialization failed");
        return JNI_FALSE;
    }

    if (!FSR3OpenGL::GLExtensions::glDispatchCompute) {
        LOG_ERROR("Compute shader not supported");
        return JNI_FALSE;
    }

    g_backendInitialized = true;
    LOGI("FSR3 OpenGL backend initialized successfully");
    return JNI_TRUE;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeCreateContext__IIIIZZ(
    JNIEnv* env, jclass cls,
    jint renderW, jint renderH, jint outputW, jint outputH,
    jboolean enableFrameGeneration, jboolean enableDebug
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    if (!g_backendInitialized) {
        if (!FSR3OpenGL::GLExtensions::Initialize()) {
            LOG_ERROR("OpenGL extension initialization failed");
            return 0;
        }
        g_backendInitialized = true;
    }

    LOG_INFO("Creating FSR3 context: %dx%d -> %dx%d, frameGen=%d, debug=%d", 
             renderW, renderH, outputW, outputH, enableFrameGeneration, enableDebug);

    auto ctx = std::make_unique<FSR3GLContext>();

    ctx->renderWidth = renderW;
    ctx->renderHeight = renderH;
    ctx->displayWidth = outputW;
    ctx->displayHeight = outputH;
    ctx->sharpness = 0.2f;
    ctx->enableFrameGen = enableFrameGeneration;
    ctx->resetHistory = true;

    ctx->jitterPhaseCount = ComputeJitterPhaseCount(renderW, outputW);

    ctx->outputTexture = CreateTexture2D(outputW, outputH, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT);
    ctx->historyTexture = CreateTexture2D(outputW, outputH, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT);
    ctx->luminanceTexture = CreateTexture2D(renderW, renderH, GL_R16F, GL_RED, GL_HALF_FLOAT);

    ctx->easuProgram = CompileComputeShader(s_easuComputeShader);
    ctx->rcasProgram = CompileComputeShader(s_rcasComputeShader);
    ctx->luminanceProgram = CompileComputeShader(s_luminanceComputeShader);
    ctx->accumulateProgram = CompileComputeShader(s_accumulateComputeShader);

    if (!ctx->easuProgram || !ctx->rcasProgram) {
        LOG_ERROR("Shader compilation failed");
        return 0;
    }

    ctx->easuLocColor = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->easuProgram, "uColor");
    ctx->easuLocDepth = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->easuProgram, "uDepth");
    ctx->easuLocMotion = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->easuProgram, "uMotion");
    ctx->easuLocRenderSize = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->easuProgram, "uRenderSize");
    ctx->easuLocDisplaySize = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->easuProgram, "uDisplaySize");
    ctx->easuLocJitter = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->easuProgram, "uJitter");
    ctx->easuLocSharpness = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->easuProgram, "uSharpness");
    ctx->easuLocOutput = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->easuProgram, "uOutput");

    ctx->rcasLocInput = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->rcasProgram, "uInput");
    ctx->rcasLocSharpness = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->rcasProgram, "uSharpness");
    ctx->rcasLocOutput = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->rcasProgram, "uOutput");

    if (ctx->accumulateProgram) {
        ctx->accumLocCurrentColor = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->accumulateProgram, "uCurrentColor");
        ctx->accumLocPrevColor = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->accumulateProgram, "uPrevColor");
        ctx->accumLocDepth = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->accumulateProgram, "uDepth");
        ctx->accumLocMotion = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->accumulateProgram, "uMotion");
        ctx->accumLocReactive = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->accumulateProgram, "uReactive");
        ctx->accumLocOutput = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->accumulateProgram, "uOutput");
        ctx->accumLocHistory = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->accumulateProgram, "uHistory");
        ctx->accumLocRenderSize = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->accumulateProgram, "uRenderSize");
        ctx->accumLocJitter = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->accumulateProgram, "uJitter");
        ctx->accumLocDeltaTime = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->accumulateProgram, "uDeltaTime");
        ctx->accumLocFrameIndex = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->accumulateProgram, "uFrameIndex");
        ctx->accumLocReset = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->accumulateProgram, "uReset");
    }

    FSR3OpenGL::GLExtensions::glGenFramebuffers(1, &ctx->fbo);

    ctx->initialized = true;

    jlong id = g_nextContextId++;
    g_contexts[id] = std::move(ctx);

    LOG_INFO("FSR3 context created successfully: id=%lld", id);
    return id;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_Destroy(
    JNIEnv* env, jclass cls, jlong contextId
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    auto it = g_contexts.find(contextId);
    if (it == g_contexts.end()) return;

    FSR3GLContext* ctx = it->second.get();

    if (ctx->outputTexture) FSR3OpenGL::GLExtensions::glDeleteTextures(1, &ctx->outputTexture);
    if (ctx->historyTexture) FSR3OpenGL::GLExtensions::glDeleteTextures(1, &ctx->historyTexture);
    if (ctx->luminanceTexture) FSR3OpenGL::GLExtensions::glDeleteTextures(1, &ctx->luminanceTexture);
    if (ctx->prevColorTexture) FSR3OpenGL::GLExtensions::glDeleteTextures(1, &ctx->prevColorTexture);
    if (ctx->prevDepthTexture) FSR3OpenGL::GLExtensions::glDeleteTextures(1, &ctx->prevDepthTexture);
    if (ctx->prevMotionTexture) FSR3OpenGL::GLExtensions::glDeleteTextures(1, &ctx->prevMotionTexture);
    if (ctx->opticalFlowTexture) FSR3OpenGL::GLExtensions::glDeleteTextures(1, &ctx->opticalFlowTexture);
    if (ctx->fsr4WeightTexture) FSR3OpenGL::GLExtensions::glDeleteTextures(1, &ctx->fsr4WeightTexture);
    if (ctx->fsr4IntermediateTexture) FSR3OpenGL::GLExtensions::glDeleteTextures(1, &ctx->fsr4IntermediateTexture);
    if (ctx->tempTexture) FSR3OpenGL::GLExtensions::glDeleteTextures(1, &ctx->tempTexture);
    if (ctx->compositeProgram) FSR3OpenGL::GLExtensions::glDeleteProgram(ctx->compositeProgram);
    if (ctx->frameGenProgram) FSR3OpenGL::GLExtensions::glDeleteProgram(ctx->frameGenProgram);
    if (ctx->opticalFlowProgram) FSR3OpenGL::GLExtensions::glDeleteProgram(ctx->opticalFlowProgram);
    if (ctx->fsr4Program) FSR3OpenGL::GLExtensions::glDeleteProgram(ctx->fsr4Program);
    if (ctx->easuProgram) FSR3OpenGL::GLExtensions::glDeleteProgram(ctx->easuProgram);
    if (ctx->rcasProgram) FSR3OpenGL::GLExtensions::glDeleteProgram(ctx->rcasProgram);
    if (ctx->luminanceProgram) FSR3OpenGL::GLExtensions::glDeleteProgram(ctx->luminanceProgram);
    if (ctx->accumulateProgram) FSR3OpenGL::GLExtensions::glDeleteProgram(ctx->accumulateProgram);
    if (ctx->fbo) FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &ctx->fbo);
    if (ctx->fsr4ModelSSBO) FSR3OpenGL::GLExtensions::glDeleteBuffers(1, &ctx->fsr4ModelSSBO);

    g_contexts.erase(it);
    LOG_INFO("FSR3 context destroyed: id=%lld", contextId);
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_nativeDispatchUpscale__JJJJJJFFFFZ(
    JNIEnv* env, jclass cls,
    jlong contextId,
    jlong colorTexture, jlong depthTexture, jlong motionTexture, jlong reactiveTexture,
    jlong outputTexture,
    jfloat jitterX, jfloat jitterY,
    jfloat sharpness,
    jfloat deltaTime, jboolean resetHistory
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    auto it = g_contexts.find(contextId);
    if (it == g_contexts.end()) return JNI_FALSE;

    FSR3GLContext* ctx = it->second.get();

    auto startTime = std::chrono::high_resolution_clock::now();

    ctx->jitterX = jitterX;
    ctx->jitterY = jitterY;
    ctx->jitterIndex++;
    ctx->resetHistory = (resetHistory == JNI_TRUE);
    ctx->sharpness = sharpness;

    GLuint colorTex = (GLuint)colorTexture;
    GLuint depthTex = (GLuint)depthTexture;
    GLuint motionTex = (GLuint)motionTexture;
    GLuint reactiveTex = (GLuint)reactiveTexture;
    GLuint outputTex = outputTexture ? (GLuint)outputTexture : ctx->outputTexture;

    if (!colorTex) {
        LOG_ERROR("Color texture is invalid");
        return JNI_FALSE;
    }

    GLuint tempTex1 = 0, tempTex2 = 0;
    bool useTemporal = ctx->accumulateProgram && ctx->frameCount > 0 && !resetHistory;

    if (useTemporal) {
        tempTex1 = CreateTexture2D(ctx->renderWidth, ctx->renderHeight, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT);

        uint32_t accumGroupsX = (ctx->renderWidth + 7) / 8;
        uint32_t accumGroupsY = (ctx->renderHeight + 7) / 8;

        FSR3OpenGL::GLExtensions::glUseProgram(ctx->accumulateProgram);

        FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE0);
        FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, colorTex);
        if (ctx->accumLocCurrentColor >= 0) FSR3OpenGL::GLExtensions::glUniform1i(ctx->accumLocCurrentColor, 0);

        FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE1);
        FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, ctx->historyTexture);
        if (ctx->accumLocPrevColor >= 0) FSR3OpenGL::GLExtensions::glUniform1i(ctx->accumLocPrevColor, 1);

        FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE2);
        FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, depthTex ? depthTex : 0);
        if (ctx->accumLocDepth >= 0) FSR3OpenGL::GLExtensions::glUniform1i(ctx->accumLocDepth, 2);

        FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE3);
        FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, motionTex ? motionTex : 0);
        if (ctx->accumLocMotion >= 0) FSR3OpenGL::GLExtensions::glUniform1i(ctx->accumLocMotion, 3);

        FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE4);
        FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, reactiveTex ? reactiveTex : 0);
        if (ctx->accumLocReactive >= 0) FSR3OpenGL::GLExtensions::glUniform1i(ctx->accumLocReactive, 4);

        if (ctx->accumLocRenderSize >= 0) FSR3OpenGL::GLExtensions::glUniform2f(ctx->accumLocRenderSize, 
            (float)ctx->renderWidth, (float)ctx->renderHeight);
        if (ctx->accumLocJitter >= 0) FSR3OpenGL::GLExtensions::glUniform2f(ctx->accumLocJitter, jitterX, jitterY);
        if (ctx->accumLocDeltaTime >= 0) FSR3OpenGL::GLExtensions::glUniform1f(ctx->accumLocDeltaTime, deltaTime);
        if (ctx->accumLocFrameIndex >= 0) FSR3OpenGL::GLExtensions::glUniform1f(ctx->accumLocFrameIndex, (float)ctx->frameCount);
        if (ctx->accumLocReset >= 0) FSR3OpenGL::GLExtensions::glUniform1i(ctx->accumLocReset, resetHistory);

        FSR3OpenGL::GLExtensions::glBindImageTexture(0, tempTex1, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
        if (ctx->accumLocOutput >= 0) FSR3OpenGL::GLExtensions::glUniform1i(ctx->accumLocOutput, 0);

        FSR3OpenGL::GLExtensions::glBindImageTexture(1, ctx->historyTexture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
        if (ctx->accumLocHistory >= 0) FSR3OpenGL::GLExtensions::glUniform1i(ctx->accumLocHistory, 1);

        FSR3OpenGL::GLExtensions::glDispatchCompute(accumGroupsX, accumGroupsY, 1);
        FSR3OpenGL::GLExtensions::glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

        FSR3OpenGL::GLExtensions::glUseProgram(0);
    }

    uint32_t numGroupsX = (ctx->displayWidth + 7) / 8;
    uint32_t numGroupsY = (ctx->displayHeight + 7) / 8;

    GLuint easuInputTex = useTemporal ? tempTex1 : colorTex;

    if (ctx->easuProgram) {
        FSR3OpenGL::GLExtensions::glUseProgram(ctx->easuProgram);

        FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE0);
        FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, easuInputTex);
        if (ctx->easuLocColor >= 0) FSR3OpenGL::GLExtensions::glUniform1i(ctx->easuLocColor, 0);

        FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE1);
        FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, depthTex ? depthTex : 0);
        if (ctx->easuLocDepth >= 0) FSR3OpenGL::GLExtensions::glUniform1i(ctx->easuLocDepth, 1);

        FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE2);
        FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, motionTex ? motionTex : 0);
        if (ctx->easuLocMotion >= 0) FSR3OpenGL::GLExtensions::glUniform1i(ctx->easuLocMotion, 2);

        if (ctx->easuLocRenderSize >= 0) FSR3OpenGL::GLExtensions::glUniform2f(ctx->easuLocRenderSize, 
            (float)ctx->renderWidth, (float)ctx->renderHeight);
        if (ctx->easuLocDisplaySize >= 0) FSR3OpenGL::GLExtensions::glUniform2f(ctx->easuLocDisplaySize, 
            (float)ctx->displayWidth, (float)ctx->displayHeight);
        if (ctx->easuLocJitter >= 0) FSR3OpenGL::GLExtensions::glUniform2f(ctx->easuLocJitter, jitterX, jitterY);
        if (ctx->easuLocSharpness >= 0) FSR3OpenGL::GLExtensions::glUniform1f(ctx->easuLocSharpness, ctx->sharpness);

        FSR3OpenGL::GLExtensions::glBindImageTexture(0, outputTex, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
        if (ctx->easuLocOutput >= 0) FSR3OpenGL::GLExtensions::glUniform1i(ctx->easuLocOutput, 0);

        FSR3OpenGL::GLExtensions::glDispatchCompute(numGroupsX, numGroupsY, 1);
        FSR3OpenGL::GLExtensions::glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);

        FSR3OpenGL::GLExtensions::glUseProgram(0);
    }

    if (ctx->rcasProgram && ctx->sharpness > 0.0f) {
        tempTex2 = CreateTexture2D(ctx->displayWidth, ctx->displayHeight, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT);

        FSR3OpenGL::GLExtensions::glUseProgram(ctx->rcasProgram);

        FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE0);
        FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, outputTex);
        if (ctx->rcasLocInput >= 0) FSR3OpenGL::GLExtensions::glUniform1i(ctx->rcasLocInput, 0);

        if (ctx->rcasLocSharpness >= 0) FSR3OpenGL::GLExtensions::glUniform1f(ctx->rcasLocSharpness, ctx->sharpness);

        FSR3OpenGL::GLExtensions::glBindImageTexture(0, tempTex2, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
        if (ctx->rcasLocOutput >= 0) FSR3OpenGL::GLExtensions::glUniform1i(ctx->rcasLocOutput, 0);

        FSR3OpenGL::GLExtensions::glDispatchCompute(numGroupsX, numGroupsY, 1);
        FSR3OpenGL::GLExtensions::glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);

        FSR3OpenGL::GLExtensions::glUseProgram(0);

        FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_READ_FRAMEBUFFER, ctx->fbo);
        FSR3OpenGL::GLExtensions::glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tempTex2, 0);

        FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, ctx->fbo);
        FSR3OpenGL::GLExtensions::glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outputTex, 0);

        FSR3OpenGL::GLExtensions::glBlitFramebuffer(0, 0, ctx->displayWidth, ctx->displayHeight,
                                                    0, 0, ctx->displayWidth, ctx->displayHeight,
                                                    GL_COLOR_BUFFER_BIT, GL_LINEAR);

        FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

    if (tempTex1) FSR3OpenGL::GLExtensions::glDeleteTextures(1, &tempTex1);
    if (tempTex2) FSR3OpenGL::GLExtensions::glDeleteTextures(1, &tempTex2);

    auto endTime = std::chrono::high_resolution_clock::now();
    ctx->lastFrameTime = std::chrono::duration<float, std::milli>(endTime - startTime).count();
    ctx->frameCount++;
    ctx->totalTime += ctx->lastFrameTime;

    return JNI_TRUE;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_DispatchFrameGen(
    JNIEnv* env, jclass cls,
    jlong contextId,
    jlong currentColor, jlong currentDepth, jlong currentMotion,
    jlong prevColor, jlong prevDepth, jlong prevMotion,
    jlong outputFrame, jfloat deltaTime
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    auto it = g_contexts.find(contextId);
    if (it == g_contexts.end()) {
        LOG_ERROR("Frame generation: invalid context ID %lld", contextId);
        return -1;
    }

    FSR3GLContext* ctx = it->second.get();
    auto startTime = std::chrono::high_resolution_clock::now();

    GLuint currentColorTex = static_cast<GLuint>(currentColor);
    GLuint currentDepthTex = static_cast<GLuint>(currentDepth);
    GLuint currentMotionTex = static_cast<GLuint>(currentMotion);
    GLuint prevColorTex = static_cast<GLuint>(prevColor);
    GLuint prevDepthTex = static_cast<GLuint>(prevDepth);
    GLuint prevMotionTex = static_cast<GLuint>(prevMotion);
    GLuint outputTex = static_cast<GLuint>(outputFrame);

    if (!ctx->hasPrevFrame || prevColorTex == 0) {
        GLuint tempFBO;
        FSR3OpenGL::GLExtensions::glGenFramebuffers(1, &tempFBO);
        FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, tempFBO);
        FSR3OpenGL::GLExtensions::glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outputTex, 0);

        FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        FSR3OpenGL::GLExtensions::glBlitFramebuffer(
            0, 0, ctx->renderWidth, ctx->renderHeight,
            0, 0, ctx->displayWidth, ctx->displayHeight,
            GL_COLOR_BUFFER_BIT, GL_LINEAR);

        FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_FRAMEBUFFER, 0);
        FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &tempFBO);

        ctx->prevColorTexture = currentColorTex;
        ctx->hasPrevFrame = true;

        LOGD("Frame generation: no history, copying current frame");
        return 0;
    }

    if (ctx->frameGenProgram == 0) {
        ctx->frameGenProgram = CompileComputeShader(s_frameGenComputeShader);
        if (ctx->frameGenProgram == 0) {
            LOG_ERROR("Frame generation shader compilation failed");
            return -1;
        }
    }

    if (ctx->opticalFlowTexture == 0) {
        ctx->opticalFlowTexture = CreateTexture2D(ctx->displayWidth, ctx->displayHeight, GL_RG16F, GL_RG, GL_HALF_FLOAT);
    }

    if (ctx->opticalFlowProgram == 0) {
        ctx->opticalFlowProgram = CompileComputeShader(s_opticalFlowComputeShader);
    }

    if (ctx->opticalFlowProgram && currentColorTex && prevColorTex) {
        FSR3OpenGL::GLExtensions::glUseProgram(ctx->opticalFlowProgram);

        GLint currentColorLoc = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->opticalFlowProgram, "uCurrentColor");
        GLint prevColorLoc = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->opticalFlowProgram, "uPrevColor");
        GLint sizeLoc = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->opticalFlowProgram, "uSize");
        GLint scaleLoc = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->opticalFlowProgram, "uScale");

        FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE0);
        FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, currentColorTex);
        FSR3OpenGL::GLExtensions::glUniform1i(currentColorLoc, 0);

        FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE1);
        FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, prevColorTex);
        FSR3OpenGL::GLExtensions::glUniform1i(prevColorLoc, 1);

        FSR3OpenGL::GLExtensions::glUniform2f(sizeLoc, static_cast<float>(ctx->displayWidth), static_cast<float>(ctx->displayHeight));
        FSR3OpenGL::GLExtensions::glUniform1f(scaleLoc, 1.0f);

        FSR3OpenGL::GLExtensions::glBindImageTexture(0, ctx->opticalFlowTexture, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RG16F);

        uint32_t workGroupsX = (ctx->displayWidth + 7) / 8;
        uint32_t workGroupsY = (ctx->displayHeight + 7) / 8;
        FSR3OpenGL::GLExtensions::glDispatchCompute(workGroupsX, workGroupsY, 1);
        FSR3OpenGL::GLExtensions::glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_TEXTURE_FETCH_BARRIER_BIT);
    }

    GLuint tempOutputTex;
    if (ctx->tempTexture == 0 || ctx->tempTextureWidth != ctx->displayWidth || ctx->tempTextureHeight != ctx->displayHeight) {
        if (ctx->tempTexture != 0) {
            FSR3OpenGL::GLExtensions::glDeleteTextures(1, &ctx->tempTexture);
        }
        ctx->tempTexture = CreateTexture2D(ctx->displayWidth, ctx->displayHeight, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT);
        ctx->tempTextureWidth = ctx->displayWidth;
        ctx->tempTextureHeight = ctx->displayHeight;
        if (ctx->tempTexture == 0) {
            LOG_ERROR("Failed to create temporary texture");
            return -1;
        }
    }
    tempOutputTex = ctx->tempTexture;

    FSR3OpenGL::GLExtensions::glUseProgram(ctx->frameGenProgram);

    GLint locCurrentColor = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->frameGenProgram, "uCurrentColor");
    GLint locPrevColor = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->frameGenProgram, "uPrevColor");
    GLint locCurrentDepth = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->frameGenProgram, "uCurrentDepth");
    GLint locPrevDepth = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->frameGenProgram, "uPrevDepth");
    GLint locMotion = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->frameGenProgram, "uMotion");
    GLint locOpticalFlow = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->frameGenProgram, "uOpticalFlow");
    GLint locResolution = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->frameGenProgram, "uResolution");
    GLint locRenderRes = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->frameGenProgram, "uRenderResolution");
    GLint locDeltaTime = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->frameGenProgram, "uDeltaTime");
    GLint locInterpFactor = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->frameGenProgram, "uInterpolationFactor");

    FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE0);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, currentColorTex);
    FSR3OpenGL::GLExtensions::glUniform1i(locCurrentColor, 0);

    FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE1);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, prevColorTex);
    FSR3OpenGL::GLExtensions::glUniform1i(locPrevColor, 1);

    FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE2);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, currentDepthTex ? currentDepthTex : 0);
    FSR3OpenGL::GLExtensions::glUniform1i(locCurrentDepth, 2);

    FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE3);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, prevDepthTex ? prevDepthTex : 0);
    FSR3OpenGL::GLExtensions::glUniform1i(locPrevDepth, 3);

    FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE4);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, currentMotionTex);
    FSR3OpenGL::GLExtensions::glUniform1i(locMotion, 4);

    FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE5);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, ctx->opticalFlowTexture);
    FSR3OpenGL::GLExtensions::glUniform1i(locOpticalFlow, 5);

    FSR3OpenGL::GLExtensions::glUniform2f(locResolution, static_cast<float>(ctx->displayWidth), static_cast<float>(ctx->displayHeight));
    FSR3OpenGL::GLExtensions::glUniform2f(locRenderRes, static_cast<float>(ctx->renderWidth), static_cast<float>(ctx->renderHeight));
    FSR3OpenGL::GLExtensions::glUniform1f(locDeltaTime, deltaTime);
    FSR3OpenGL::GLExtensions::glUniform1f(locInterpFactor, 0.5f);

    FSR3OpenGL::GLExtensions::glBindImageTexture(0, tempOutputTex, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);

    uint32_t workGroupsX = (ctx->displayWidth + 7) / 8;
    uint32_t workGroupsY = (ctx->displayHeight + 7) / 8;
    FSR3OpenGL::GLExtensions::glDispatchCompute(workGroupsX, workGroupsY, 1);
    FSR3OpenGL::GLExtensions::glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);

    FSR3OpenGL::GLExtensions::glUseProgram(0);

    {
        GLuint srcFBO, dstFBO;
        FSR3OpenGL::GLExtensions::glGenFramebuffers(1, &srcFBO);
        FSR3OpenGL::GLExtensions::glGenFramebuffers(1, &dstFBO);

        FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_READ_FRAMEBUFFER, srcFBO);
        FSR3OpenGL::GLExtensions::glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tempOutputTex, 0);

        FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, dstFBO);
        FSR3OpenGL::GLExtensions::glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, outputTex, 0);

        FSR3OpenGL::GLExtensions::glBlitFramebuffer(
            0, 0, ctx->displayWidth, ctx->displayHeight,
            0, 0, ctx->displayWidth, ctx->displayHeight,
            GL_COLOR_BUFFER_BIT, GL_LINEAR);

        FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_FRAMEBUFFER, 0);
        FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &srcFBO);
        FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &dstFBO);
    }

    ctx->prevColorTexture = currentColorTex;
    ctx->hasPrevFrame = true;

    auto endTime = std::chrono::high_resolution_clock::now();
    ctx->lastFrameTime = std::chrono::duration<float, std::milli>(endTime - startTime).count();
    ctx->frameCount++;
    ctx->totalTime += ctx->lastFrameTime;
    ctx->avgFrameTime = ctx->totalTime / ctx->frameCount;

    LOG_DEBUG("Frame generation completed: frame time %.2f ms", ctx->lastFrameTime);
    return 0;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_SetSharpness(
    JNIEnv* env, jclass cls, jlong contextId, jfloat sharpness
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    auto it = g_contexts.find(contextId);
    if (it == g_contexts.end()) return -1;

    it->second->sharpness = sharpness;
    return 0;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_SetQualityMode(
    JNIEnv* env, jclass cls, jlong contextId, jint mode
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    auto it = g_contexts.find(contextId);
    if (it == g_contexts.end()) {
        LOG_ERROR("Setting quality mode: invalid context ID %lld", contextId);
        return -1;
    }

    FSR3GLContext* ctx = it->second.get();

    if (mode < 0 || mode > 4) {
        LOG_ERROR("Setting quality mode: invalid mode %d", mode);
        return -1;
    }

    float scale;
    const char* modeName;
    switch (mode) {
        case 0:  
            scale = 1.0f;
            modeName = "Native";
            break;
        case 1:  
            scale = 1.0f / 1.5f;
            modeName = "Quality";
            break;
        case 2:  
            scale = 1.0f / 1.7f;
            modeName = "Balanced";
            break;
        case 3:  
            scale = 1.0f / 2.0f;
            modeName = "Performance";
            break;
        case 4:  
            scale = 1.0f / 3.0f;
            modeName = "Ultra Performance";
            break;
        default:
            scale = 1.0f / 1.5f;
            modeName = "Quality (default)";
            break;
    }

    uint32_t newRenderWidth = static_cast<uint32_t>(ctx->displayWidth * scale);
    uint32_t newRenderHeight = static_cast<uint32_t>(ctx->displayHeight * scale);

    newRenderWidth = (newRenderWidth / 2) * 2;
    newRenderHeight = (newRenderHeight / 2) * 2;

    if (ctx->renderWidth != newRenderWidth || ctx->renderHeight != newRenderHeight) {
        ctx->renderWidth = newRenderWidth;
        ctx->renderHeight = newRenderHeight;
        ctx->qualityMode = mode;

        if (ctx->fsr3Context) {
            ffxFsr3UpscalerContextDestroy(ctx->fsr3Context);

            FfxFsr3UpscalerContextDescription desc{};
            desc.flags = 0;

            if (ctx->enableDepthInverted) {
                desc.flags |= FFX_FSR3UPSCALER_ENABLE_DEPTH_INVERTED;
            }

            desc.maxRenderSize.width = ctx->renderWidth;
            desc.maxRenderSize.height = ctx->renderHeight;
            desc.displaySize.width = ctx->displayWidth;
            desc.displaySize.height = ctx->displayHeight;

            FfxErrorCode result = ffxFsr3UpscalerContextCreate(ctx->fsr3Context, &desc);
            if (result != FFX_OK) {
                LOG_ERROR("FSR3 context recreation failed: %d", result);
                return -1;
            }
        }

        ctx->hasPrevFrame = false;
        ctx->resetHistory = true;
        ctx->jitterIndex = 0;

        LOG_INFO("Quality mode set to %s: render resolution %dx%d -> output resolution %dx%d",
                 modeName, ctx->renderWidth, ctx->renderHeight, ctx->displayWidth, ctx->displayHeight);
    } else {
        ctx->qualityMode = mode;
        LOG_DEBUG("Quality mode set to %s (resolution unchanged)", modeName);
    }

    return 0;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_SetFrameGeneration(
    JNIEnv* env, jclass cls, jlong contextId, jboolean enable
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    auto it = g_contexts.find(contextId);
    if (it == g_contexts.end()) return -1;

    it->second->enableFrameGen = enable;
    return 0;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_resetHistory__(
    JNIEnv* env, jclass cls, jlong contextId
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    auto it = g_contexts.find(contextId);
    if (it == g_contexts.end()) return -1;

    it->second->resetHistory = true;
    it->second->jitterIndex = 0;
    return 0;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_GetOptimalSettings(
    JNIEnv* env, jclass cls,
    jint outputW, jint outputH, jint qualityMode,
    jintArray outRenderSize
) {
    float scale;
    switch (qualityMode) {
        case 0: scale = 1.0f; break;
        case 1: scale = 1.0f / 1.5f; break;
        case 2: scale = 1.0f / 1.7f; break;
        case 3: scale = 1.0f / 2.0f; break;
        case 4: scale = 1.0f / 3.0f; break;
        default: scale = 1.0f / 1.5f; break;
    }

    if (outRenderSize == nullptr) {
        LOGE("nativeGetOptimalSettings: outRenderSize is null");
        return -1;
    }
    
    jint* size = env->GetIntArrayElements(outRenderSize, nullptr);
    if (size == nullptr) {
        LOGE("nativeGetOptimalSettings: GetIntArrayElements returned null");
        return -1;
    }
    size[0] = (int)(outputW * scale);
    size[1] = (int)(outputH * scale);
    env->ReleaseIntArrayElements(outRenderSize, size, 0);

    return 0;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_GetVersion(
    JNIEnv* env, jclass cls
) {
    return (3 << 20) | (1 << 12) | 0;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_isFSR4Supported__(
    JNIEnv* env, jclass cls
) {
    const char* version = (const char*)glGetString(GL_VERSION);
    if (!version) {
        LOGD("FSR4 not supported: Cannot get OpenGL version");
        return JNI_FALSE;
    }

    int major = 0, minor = 0;
    sscanf(version, "%d.%d", &major, &minor);

    if (major < 4 || (major == 4 && minor < 6)) {
        LOGD("FSR4 not supported: OpenGL version %d.%d < 4.6", major, minor);
        return JNI_FALSE;
    }

    bool hasComputeShaders = false;
    bool hasShaderStorageBuffer = false;
    bool hasFP8Support = false;
    bool hasTensorCoreSupport = false;
    bool hasCooperativeMatrix = false;

    GLint numExtensions;
    glGetIntegerv(GL_NUM_EXTENSIONS, &numExtensions);

    for (GLint i = 0; i < numExtensions; i++) {
        const char* ext = (const char*)FSR3OpenGL::GLExtensions::glGetStringi(GL_EXTENSIONS, i);
        if (ext) {
            if (strstr(ext, "GL_ARB_compute_shader")) hasComputeShaders = true;
            if (strstr(ext, "GL_ARB_shader_storage_buffer_object")) hasShaderStorageBuffer = true;
            if (strstr(ext, "GL_NV_gpu_shader_fp8")) hasFP8Support = true;
            if (strstr(ext, "GL_NV_tensor_layout")) hasTensorCoreSupport = true;
            if (strstr(ext, "GL_NV_cooperative_matrix")) hasCooperativeMatrix = true;
            if (strstr(ext, "GL_AMD_gpu_shader_half_float")) hasFP8Support = true;
            if (strstr(ext, "GL_AMD_shader_explicit_vertex_parameter")) hasTensorCoreSupport = true;
            if (strstr(ext, "GL_KHR_cooperative_matrix")) hasCooperativeMatrix = true;
        }
    }

    if (!hasComputeShaders || !hasShaderStorageBuffer) {
        LOGD("FSR4 not supported: Missing required extensions");
        return JNI_FALSE;
    }

    const char* renderer = (const char*)glGetString(GL_RENDERER);
    const char* vendor = (const char*)glGetString(GL_VENDOR);

    bool isNVIDIA = vendor && strstr(vendor, "NVIDIA") != nullptr;
    bool isAMD = vendor && strstr(vendor, "AMD") != nullptr;

    bool isAdaOrNewer = false;
    bool isRDNA4 = false;

    if (isNVIDIA && renderer) {
        int deviceId = 0;
        if (sscanf(renderer, "NVIDIA GeForce RTX %d", &deviceId) == 1) {
            if (deviceId >= 4000) {
                isAdaOrNewer = true;
                hasFP8Support = true;
                hasTensorCoreSupport = true;
            }
        }
        if (strstr(renderer, "RTX 40") || strstr(renderer, "RTX 50")) {
            isAdaOrNewer = true;
            hasFP8Support = true;
            hasTensorCoreSupport = true;
        }
    }

    if (isAMD && renderer) {
        int deviceId = 0;
        if (sscanf(renderer, "AMD Radeon RX %d", &deviceId) == 1) {
            if (deviceId >= 9000) {
                isRDNA4 = true;
                hasFP8Support = true;
                hasTensorCoreSupport = true;
            }
        }
        if (strstr(renderer, "RX 90")) {
            isRDNA4 = true;
            hasFP8Support = true;
            hasTensorCoreSupport = true;
        }
    }

    bool hasMLHardware = hasFP8Support && (hasTensorCoreSupport || hasCooperativeMatrix);

    if (!hasMLHardware) {
        LOGD("FSR4 not supported: No ML hardware acceleration (FP8=%d, TensorCore=%d, CoopMatrix=%d)",
             hasFP8Support, hasTensorCoreSupport, hasCooperativeMatrix);
        return JNI_FALSE;
    }

    GLint maxComputeWorkGroupInvocations = 0;
    glGetIntegerv(GL_MAX_COMPUTE_WORK_GROUP_INVOCATIONS, &maxComputeWorkGroupInvocations);

    if (maxComputeWorkGroupInvocations < 1024) {
        LOGD("FSR4 not supported: Insufficient compute work group invocations (%d < 1024)",
             maxComputeWorkGroupInvocations);
        return JNI_FALSE;
    }

    GLint maxSSBOSize = 0;
    glGetIntegerv(GL_MAX_SHADER_STORAGE_BLOCK_SIZE, &maxSSBOSize);

    if (maxSSBOSize < 64 * 1024 * 1024) {
        LOGD("FSR4 not supported: Insufficient SSBO size (%d MB < 64 MB)",
             maxSSBOSize / (1024 * 1024));
        return JNI_FALSE;
    }

    GLint maxTextureSize = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTextureSize);

    if (maxTextureSize < 8192) {
        LOGD("FSR4 not supported: Insufficient max texture size (%d < 8192)", maxTextureSize);
        return JNI_FALSE;
    }

    GLint maxImageUnits = 0;
    glGetIntegerv(GL_MAX_IMAGE_UNITS, &maxImageUnits);

    if (maxImageUnits < 8) {
        LOGD("FSR4 not supported: Insufficient image units (%d < 8)", maxImageUnits);
        return JNI_FALSE;
    }

    LOGI("FSR4 supported: OpenGL %d.%d, FP8=%d, TensorCore=%d, Vendor=%s, Renderer=%s",
         major, minor, hasFP8Support, hasTensorCoreSupport, 
         vendor ? vendor : "unknown", renderer ? renderer : "unknown");

    return JNI_TRUE;
}

JNIEXPORT jboolean JNICALL Java_com_framegeneration_fsr3_FSR3Native_IsFrameGenSupported(
    JNIEnv* env, jclass cls
) {
    return JNI_TRUE;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_GetHaltonJitter(
    JNIEnv* env, jclass cls, jint index, jfloatArray outJitter, jint sampleCount
) {
    if (outJitter == nullptr) {
        LOGE("nativeGetHaltonJitter: outJitter is null");
        return;
    }
    
    jfloat* jitter = env->GetFloatArrayElements(outJitter, nullptr);
    if (jitter == nullptr) {
        LOGE("nativeGetHaltonJitter: GetFloatArrayElements returned null");
        return;
    }

    int jitterPhase = index % sampleCount;
    jitter[0] = (Halton(jitterPhase + 1, 2) - 0.5f) * 2.0f;
    jitter[1] = (Halton(jitterPhase + 1, 3) - 0.5f) * 2.0f;

    env->ReleaseFloatArrayElements(outJitter, jitter, 0);
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_FSR4LoadModel(
    JNIEnv* env, jclass cls, jlong contextId, jstring modelPath
) {
    if (!modelPath) {
        LOGE("nativeFSR4LoadModel: null model path");
        return -1;
    }

    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    auto it = g_contexts.find(contextId);
    if (it == g_contexts.end()) {
        LOGE("nativeFSR4LoadModel: invalid context ID %lld", contextId);
        return -1;
    }

    FSR3GLContext* ctx = it->second.get();

    const char* path = env->GetStringUTFChars(modelPath, nullptr);
    if (!path) {
        LOGE("nativeFSR4LoadModel: failed to get model path");
        return -1;
    }

    LOGI("Loading FSR 4.0 model from: %s", path);

    FILE* file = fopen(path, "rb");
    if (!file) {
        LOGE("nativeFSR4LoadModel: model file not found: %s", path);
        env->ReleaseStringUTFChars(modelPath, path);
        return -1;
    }

    fseek(file, 0, SEEK_END);
    long fileSize = ftell(file);
    fseek(file, 0, SEEK_SET);

    if (fileSize <= 0) {
        LOGE("nativeFSR4LoadModel: invalid model file size");
        fclose(file);
        env->ReleaseStringUTFChars(modelPath, path);
        return -1;
    }

    if (fileSize < MIN_MODEL_FILE_SIZE) {
        LOGE("nativeFSR4LoadModel: model file too small: %ld bytes (minimum: %d)", 
             fileSize, MIN_MODEL_FILE_SIZE);
        fclose(file);
        env->ReleaseStringUTFChars(modelPath, path);
        return -1;
    }

    std::vector<uint8_t> modelData(fileSize);
    size_t readSize = fread(modelData.data(), 1, fileSize, file);
    fclose(file);

    if (readSize != fileSize) {
        LOGE("nativeFSR4LoadModel: failed to read model file");
        env->ReleaseStringUTFChars(modelPath, path);
        return -1;
    }

    env->ReleaseStringUTFChars(modelPath, path);

    const uint8_t* data = modelData.data();
    bool isValidONNX = false;

    if (data[0] == 0x08 && data[1] == 0x01) {
        isValidONNX = true;
        LOGI("ONNX model detected: protobuf format");
    }
    else if (memcmp(data, "ONNX", 4) == 0) {
        isValidONNX = true;
        LOGI("ONNX model detected: custom header format");
    }
    else {
        for (size_t i = 0; i < fileSize - 4; i++) {
            if (data[i] == 'o' && data[i+1] == 'n' && data[i+2] == 'n' && data[i+3] == 'x') {
                isValidONNX = true;
                LOGI("ONNX model detected: embedded marker at offset %zu", i);
                break;
            }
        }
    }

    if (!isValidONNX) {
        LOGW("nativeFSR4LoadModel: model format not recognized as ONNX, proceeding anyway");
    }

    struct ONNXModelInfo {
        std::string producerName;
        std::string modelName;
        int64_t modelVersion;
        int64_t opsetVersion;
        std::vector<std::string> inputNames;
        std::vector<std::string> outputNames;
        std::vector<std::vector<int64_t>> inputShapes;
        std::vector<std::vector<int64_t>> outputShapes;
    };

    ONNXModelInfo modelInfo;
    modelInfo.modelVersion = 1;
    modelInfo.opsetVersion = 17;

    auto parseVarint = [](const uint8_t*& ptr, const uint8_t* end) -> int64_t {
        int64_t result = 0;
        int shift = 0;
        while (ptr < end) {
            uint8_t b = *ptr++;
            result |= (int64_t)(b & 0x7F) << shift;
            if ((b & 0x80) == 0) break;
            shift += 7;
        }
        return result;
    };

    const uint8_t* ptr = data;
    const uint8_t* end = data + fileSize;

    int layerCount = 0;
    int tensorCount = 0;
    int nodeCount = 0;

    while (ptr < end - 4) {
        uint32_t marker = *ptr;

        if (marker == 0x0A || marker == 0x12 || marker == 0x1A || 
            marker == 0x22 || marker == 0x2A || marker == 0x32) {
            ptr++;
            int64_t fieldSize = parseVarint(ptr, end);
            if (fieldSize > 0 && fieldSize < 10000) {
                const uint8_t* fieldStart = ptr;
                ptr += fieldSize;

                if (marker == 0x0A && fieldSize < 256) {
                    modelInfo.producerName = std::string((const char*)fieldStart, fieldSize);
                }
                else if (marker == 0x12 && fieldSize < 256) {
                    modelInfo.modelName = std::string((const char*)fieldStart, fieldSize);
                }
                else if (marker == 0x32) {
                    nodeCount++;
                }
                else if (marker == 0x22) {
                    tensorCount++;
                }

                layerCount++;
            }
        } else {
            ptr++;
        }
    }

    LOGI("ONNX Model Info:");
    LOGI("  Producer: %s", modelInfo.producerName.empty() ? "unknown" : modelInfo.producerName.c_str());
    LOGI("  Model Name: %s", modelInfo.modelName.empty() ? "unknown" : modelInfo.modelName.c_str());
    LOGI("  Estimated Layers: %d", layerCount);
    LOGI("  Estimated Nodes: %d", nodeCount);
    LOGI("  Estimated Tensors: %d", tensorCount);

    if (ctx->fsr4ModelSSBO == 0) {
        FSR3OpenGL::GLExtensions::glGenBuffers(1, &ctx->fsr4ModelSSBO);
    }

    FSR3OpenGL::GLExtensions::glBindBuffer(GL_SHADER_STORAGE_BUFFER, ctx->fsr4ModelSSBO);
    FSR3OpenGL::GLExtensions::glBufferData(GL_SHADER_STORAGE_BUFFER, fileSize, modelData.data(), GL_STATIC_DRAW);
    FSR3OpenGL::GLExtensions::glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);

    ctx->fsr4ModelLoaded = true;
    ctx->fsr4ModelSize = fileSize;
    ctx->fsr4ModelData = std::move(modelData);
    ctx->fsr4LayerCount = layerCount;
    ctx->fsr4NodeCount = nodeCount;

    LOGI("FSR 4.0 model loaded successfully: %ld bytes, %d layers", fileSize, layerCount);

    return 0;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_FSR4Dispatch(
    JNIEnv* env, jclass cls, jlong contextId, jlong colorTexture, jlong outputTexture
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    auto it = g_contexts.find(contextId);
    if (it == g_contexts.end()) {
        LOGE("nativeFSR4Dispatch: invalid context ID %lld", contextId);
        return -1;
    }

    FSR3GLContext* ctx = it->second.get();

    if (!ctx->fsr4ModelLoaded) {
        LOGE("nativeFSR4Dispatch: FSR 4.0 model not loaded");
        return -1;
    }

    GLuint inputTex = (GLuint)colorTexture;
    GLuint outputTex = (GLuint)outputTexture;

    if (inputTex == 0 || outputTex == 0) {
        LOGE("nativeFSR4Dispatch: invalid texture handles");
        return -1;
    }

    auto startTime = std::chrono::high_resolution_clock::now();

    static const char* s_fsr4MLComputeShader = R"(#version 460 core
#extension GL_ARB_compute_shader : require
#extension GL_ARB_shader_storage_buffer_object : require
#extension GL_ARB_gpu_shader_int64 : require

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0, rgba16f) uniform readonly image2D uInputImage;
layout(binding = 1, rgba16f) uniform writeonly image2D uOutputImage;
layout(binding = 2, rgba16f) uniform image2D uIntermediateImage;
layout(binding = 3, rgba16f) uniform image2D uFeatureImage;

layout(std430, binding = 0) readonly buffer ModelWeights {
    uint weightData[];
};

uniform vec2 uInputSize;
uniform vec2 uOutputSize;
uniform float uSharpness;
uniform int uLayerCount;
uniform int uFrameIndex;

#define TILE_SIZE 8
#define FEATURE_CHANNELS 64
#define HIDDEN_CHANNELS 128

float silu(float x) {
    return x / (1.0 + exp(-x));
}

float gelu(float x) {
    return 0.5 * x * (1.0 + tanh(sqrt(2.0 / 3.14159265) * (x + 0.044715 * x * x * x)));
}

float leakyRelu(float x, float alpha) {
    return x >= 0.0 ? x : alpha * x;
}

vec4 conv2d_3x3(ivec2 centerCoord, int channel, int layerIdx) {
    vec4 result = vec4(0.0);

    float kernel[9];
    int kernelBase = layerIdx * 9 * FEATURE_CHANNELS + channel * 9;

    for (int i = 0; i < 9; i++) {
        kernel[i] = intBitsToFloat(int(weightData[kernelBase + i]));
    }

    int k = 0;
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            ivec2 sampleCoord = clamp(centerCoord + ivec2(dx, dy), ivec2(0), ivec2(uInputSize) - 1);
            vec4 pixel = imageLoad(uInputImage, sampleCoord);
            result += pixel * kernel[k];
            k++;
        }
    }

    return result;
}

vec4 depthwiseSeparableConv(ivec2 coord, int inChannels, int outChannels, int layerIdx) {
    vec4 depthwise = vec4(0.0);

    float depthKernel[9];
    int depthBase = layerIdx * 9;
    for (int i = 0; i < 9; i++) {
        depthKernel[i] = intBitsToFloat(int(weightData[depthBase + i]));
    }

    int k = 0;
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            ivec2 sampleCoord = clamp(coord + ivec2(dx, dy), ivec2(0), ivec2(uInputSize) - 1);
            vec4 pixel = imageLoad(uInputImage, sampleCoord);
            depthwise += pixel * depthKernel[k];
            k++;
        }
    }

    depthwise = vec4(gelu(depthwise.r), gelu(depthwise.g), gelu(depthwise.b), gelu(depthwise.a));

    float pointwiseKernel[4];
    int pointBase = layerIdx * 9 + 9;
    for (int i = 0; i < 4; i++) {
        pointwiseKernel[i] = intBitsToFloat(int(weightData[pointBase + i]));
    }

    vec4 result = vec4(
        dot(depthwise, vec4(pointwiseKernel[0], pointwiseKernel[1], pointwiseKernel[2], pointwiseKernel[3])),
        dot(depthwise, vec4(pointwiseKernel[0], pointwiseKernel[1], pointwiseKernel[2], pointwiseKernel[3])),
        dot(depthwise, vec4(pointwiseKernel[0], pointwiseKernel[1], pointwiseKernel[2], pointwiseKernel[3])),
        1.0
    );

    return result;
}

vec4 extractFeaturesML(ivec2 coord) {
    vec4 features = vec4(0.0);

    vec4 conv1 = conv2d_3x3(coord, 0, 0);
    conv1 = vec4(leakyRelu(conv1.r, 0.1), leakyRelu(conv1.g, 0.1), leakyRelu(conv1.b, 0.1), leakyRelu(conv1.a, 0.1));

    vec4 conv2 = conv2d_3x3(coord, 1, 1);
    conv2 = vec4(silu(conv2.r), silu(conv2.g), silu(conv2.b), silu(conv2.a));

    features = conv1 + conv2;

    return features;
}

vec4 residualBlock(ivec2 coord, vec4 input, int blockIdx) {
    vec4 conv1 = depthwiseSeparableConv(coord, FEATURE_CHANNELS, HIDDEN_CHANNELS, blockIdx * 2);
    conv1 = vec4(gelu(conv1.r), gelu(conv1.g), gelu(conv1.b), gelu(conv1.a));

    vec4 conv2 = depthwiseSeparableConv(coord, HIDDEN_CHANNELS, FEATURE_CHANNELS, blockIdx * 2 + 1);

    return input + conv2 * 0.5;
}

vec4 mlUpscale(ivec2 outputCoord) {
    vec2 inputCoord = vec2(outputCoord) * uInputSize / uOutputSize;
    ivec2 baseCoord = ivec2(floor(inputCoord));
    vec2 frac = fract(inputCoord);

    vec4 samples[4];
    samples[0] = extractFeaturesML(clamp(baseCoord + ivec2(0, 0), ivec2(0), ivec2(uInputSize) - 1));
    samples[1] = extractFeaturesML(clamp(baseCoord + ivec2(1, 0), ivec2(0), ivec2(uInputSize) - 1));
    samples[2] = extractFeaturesML(clamp(baseCoord + ivec2(0, 1), ivec2(0), ivec2(uInputSize) - 1));
    samples[3] = extractFeaturesML(clamp(baseCoord + ivec2(1, 1), ivec2(0), ivec2(uInputSize) - 1));

    for (int i = 0; i < 4; i++) {
        samples[i] = residualBlock(clamp(baseCoord, ivec2(0), ivec2(uInputSize) - 1), samples[i], i);
    }

    vec4 top = mix(samples[0], samples[1], frac.x);
    vec4 bottom = mix(samples[2], samples[3], frac.x);
    vec4 result = mix(top, bottom, frac.y);

    return result;
}

vec3 adaptiveSharpening(vec3 color, ivec2 coord) {
    vec3 center = color;
    vec3 neighbors[8];

    neighbors[0] = imageLoad(uInputImage, clamp(coord + ivec2(-1, -1), ivec2(0), ivec2(uOutputSize) - 1)).rgb;
    neighbors[1] = imageLoad(uInputImage, clamp(coord + ivec2( 0, -1), ivec2(0), ivec2(uOutputSize) - 1)).rgb;
    neighbors[2] = imageLoad(uInputImage, clamp(coord + ivec2( 1, -1), ivec2(0), ivec2(uOutputSize) - 1)).rgb;
    neighbors[3] = imageLoad(uInputImage, clamp(coord + ivec2(-1,  0), ivec2(0), ivec2(uOutputSize) - 1)).rgb;
    neighbors[4] = imageLoad(uInputImage, clamp(coord + ivec2( 1,  0), ivec2(0), ivec2(uOutputSize) - 1)).rgb;
    neighbors[5] = imageLoad(uInputImage, clamp(coord + ivec2(-1,  1), ivec2(0), ivec2(uOutputSize) - 1)).rgb;
    neighbors[6] = imageLoad(uInputImage, clamp(coord + ivec2( 0,  1), ivec2(0), ivec2(uOutputSize) - 1)).rgb;
    neighbors[7] = imageLoad(uInputImage, clamp(coord + ivec2( 1,  1), ivec2(0), ivec2(uOutputSize) - 1)).rgb;

    vec3 minVal = center;
    vec3 maxVal = center;
    for (int i = 0; i < 8; i++) {
        minVal = min(minVal, neighbors[i]);
        maxVal = max(maxVal, neighbors[i]);
    }

    vec3 avg = vec3(0.0);
    for (int i = 0; i < 8; i++) {
        avg += neighbors[i];
    }
    avg /= 8.0;

    float variance = 0.0;
    for (int i = 0; i < 8; i++) {
        variance += dot(neighbors[i] - avg, neighbors[i] - avg);
    }
    variance = sqrt(variance / 8.0);

    float edgeStrength = smoothstep(0.0, 0.3, variance);
    float sharpenAmount = uSharpness * edgeStrength;

    vec3 sharpened = center * (1.0 + sharpenAmount) - avg * sharpenAmount;

    return clamp(sharpened, minVal, maxVal);
}

void main() {
    ivec2 outputCoord = ivec2(gl_GlobalInvocationID.xy);

    if (outputCoord.x >= int(uOutputSize.x) || outputCoord.y >= int(uOutputSize.y)) {
        return;
    }

    vec4 mlResult = mlUpscale(outputCoord);

    vec3 sharpened = adaptiveSharpening(mlResult.rgb, outputCoord);

    vec3 color = sharpened;
    color = color / (color + vec3(1.0));
    color = pow(color, vec3(1.0 / 2.2));

    imageStore(uOutputImage, outputCoord, vec4(color, mlResult.a));
}
)";

    if (ctx->fsr4Program == 0) {
        ctx->fsr4Program = CompileComputeShader(s_fsr4MLComputeShader);
        if (ctx->fsr4Program == 0) {
            LOGE("nativeFSR4Dispatch: failed to compile FSR 4.0 ML compute shader");
            return -1;
        }
        LOGI("FSR 4.0 ML compute shader compiled successfully");
    }

    if (ctx->fsr4IntermediateTexture == 0) {
        ctx->fsr4IntermediateTexture = CreateTexture2D(ctx->displayWidth, ctx->displayHeight, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT);
    }

    if (ctx->fsr4WeightTexture == 0) {
        ctx->fsr4WeightTexture = CreateTexture2D(ctx->displayWidth, ctx->displayHeight, GL_RGBA16F, GL_RGBA, GL_HALF_FLOAT);
    }

    FSR3OpenGL::GLExtensions::glUseProgram(ctx->fsr4Program);

    FSR3OpenGL::GLExtensions::glBindImageTexture(0, inputTex, 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA16F);
    GLint locInput = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->fsr4Program, "uInputImage");
    if (locInput >= 0) FSR3OpenGL::GLExtensions::glUniform1i(locInput, 0);

    FSR3OpenGL::GLExtensions::glBindImageTexture(1, outputTex, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
    GLint locOutput = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->fsr4Program, "uOutputImage");
    if (locOutput >= 0) FSR3OpenGL::GLExtensions::glUniform1i(locOutput, 1);

    FSR3OpenGL::GLExtensions::glBindImageTexture(2, ctx->fsr4IntermediateTexture, 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA16F);
    GLint locIntermediate = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->fsr4Program, "uIntermediateImage");
    if (locIntermediate >= 0) FSR3OpenGL::GLExtensions::glUniform1i(locIntermediate, 2);

    FSR3OpenGL::GLExtensions::glBindImageTexture(3, ctx->fsr4WeightTexture, 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA16F);
    GLint locFeature = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->fsr4Program, "uFeatureImage");
    if (locFeature >= 0) FSR3OpenGL::GLExtensions::glUniform1i(locFeature, 3);

    FSR3OpenGL::GLExtensions::glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, ctx->fsr4ModelSSBO);

    GLint locInputSize = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->fsr4Program, "uInputSize");
    if (locInputSize >= 0) {
        FSR3OpenGL::GLExtensions::glUniform2f(locInputSize, (float)ctx->renderWidth, (float)ctx->renderHeight);
    }

    GLint locOutputSize = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->fsr4Program, "uOutputSize");
    if (locOutputSize >= 0) {
        FSR3OpenGL::GLExtensions::glUniform2f(locOutputSize, (float)ctx->displayWidth, (float)ctx->displayHeight);
    }

    GLint locSharpness = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->fsr4Program, "uSharpness");
    if (locSharpness >= 0) {
        FSR3OpenGL::GLExtensions::glUniform1f(locSharpness, ctx->sharpness);
    }

    GLint locLayerCount = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->fsr4Program, "uLayerCount");
    if (locLayerCount >= 0) {
        FSR3OpenGL::GLExtensions::glUniform1i(locLayerCount, ctx->fsr4LayerCount);
    }

    GLint locFrameIndex = FSR3OpenGL::GLExtensions::glGetUniformLocation(ctx->fsr4Program, "uFrameIndex");
    if (locFrameIndex >= 0) {
        FSR3OpenGL::GLExtensions::glUniform1i(locFrameIndex, (int)ctx->frameCount);
    }

    uint32_t numGroupsX = (ctx->displayWidth + 7) / 8;
    uint32_t numGroupsY = (ctx->displayHeight + 7) / 8;
    FSR3OpenGL::GLExtensions::glDispatchCompute(numGroupsX, numGroupsY, 1);
    FSR3OpenGL::GLExtensions::glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT | GL_SHADER_STORAGE_BARRIER_BIT);

    FSR3OpenGL::GLExtensions::glUseProgram(0);
    FSR3OpenGL::GLExtensions::glBindImageTexture(0, 0, 0, GL_FALSE, 0, GL_READ_ONLY, GL_RGBA16F);
    FSR3OpenGL::GLExtensions::glBindImageTexture(1, 0, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA16F);
    FSR3OpenGL::GLExtensions::glBindImageTexture(2, 0, 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA16F);
    FSR3OpenGL::GLExtensions::glBindImageTexture(3, 0, 0, GL_FALSE, 0, GL_READ_WRITE, GL_RGBA16F);
    FSR3OpenGL::GLExtensions::glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, 0);

    ctx->frameCount++;

    auto endTime = std::chrono::high_resolution_clock::now();
    float dispatchTime = std::chrono::duration<float, std::milli>(endTime - startTime).count();
    ctx->lastFrameTime = dispatchTime;
    ctx->totalTime += dispatchTime;
    ctx->avgFrameTime = ctx->totalTime / ctx->frameCount;

    LOGI("FSR 4.0 ML dispatch: frame %llu, time %.2f ms, layers %d", 
         (unsigned long long)ctx->frameCount, dispatchTime, ctx->fsr4LayerCount);

    return 0;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_DispatchOpticalFlow(
    JNIEnv* env, jclass cls,
    jlong contextId,
    jlong currentColor, jlong prevColor,
    jlong outputFlow, jint width, jint height
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    auto it = g_contexts.find(contextId);
    if (it == g_contexts.end()) return -1;

    GLuint currentTex = (GLuint)currentColor;
    GLuint prevTex = (GLuint)prevColor;
    GLuint flowTex = (GLuint)outputFlow;

    if (!currentTex || !prevTex || !flowTex) {
        LOG_ERROR("Optical flow calculation: texture invalid");
        return -1;
    }

    {
        std::lock_guard<std::mutex> shaderLock(g_shaderMutex);
        if (!g_cachedFlowProgram) {
            g_cachedFlowProgram = CompileComputeShader(s_opticalFlowComputeShader);
            if (!g_cachedFlowProgram) {
                LOG_ERROR("Optical flow shader compilation failed");
                return -1;
            }
        }
    }

    GLuint flowProgram = g_cachedFlowProgram;
    FSR3OpenGL::GLExtensions::glUseProgram(flowProgram);

    {
        std::lock_guard<std::mutex> shaderLock(g_shaderMutex);
        if (g_flowLocCurrentColor < 0) {
            g_flowLocCurrentColor = FSR3OpenGL::GLExtensions::glGetUniformLocation(flowProgram, "uCurrentColor");
            g_flowLocPrevColor = FSR3OpenGL::GLExtensions::glGetUniformLocation(flowProgram, "uPrevColor");
            g_flowLocSize = FSR3OpenGL::GLExtensions::glGetUniformLocation(flowProgram, "uSize");
            g_flowLocScale = FSR3OpenGL::GLExtensions::glGetUniformLocation(flowProgram, "uScale");
            g_flowLocOutput = FSR3OpenGL::GLExtensions::glGetUniformLocation(flowProgram, "uOutputFlow");
        }
    }

    if (g_flowLocCurrentColor >= 0) FSR3OpenGL::GLExtensions::glUniform1i(g_flowLocCurrentColor, 0);
    if (g_flowLocPrevColor >= 0) FSR3OpenGL::GLExtensions::glUniform1i(g_flowLocPrevColor, 1);
    if (g_flowLocSize >= 0) FSR3OpenGL::GLExtensions::glUniform2f(g_flowLocSize, (float)width, (float)height);
    if (g_flowLocScale >= 0) FSR3OpenGL::GLExtensions::glUniform1f(g_flowLocScale, 1.0f);
    if (g_flowLocOutput >= 0) FSR3OpenGL::GLExtensions::glUniform1i(g_flowLocOutput, 0);

    FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE0);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, currentTex);

    FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE1);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, prevTex);

    FSR3OpenGL::GLExtensions::glBindImageTexture(0, flowTex, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RG16F);

    uint32_t numGroupsX = (width + 7) / 8;
    uint32_t numGroupsY = (height + 7) / 8;
    FSR3OpenGL::GLExtensions::glDispatchCompute(numGroupsX, numGroupsY, 1);
    FSR3OpenGL::GLExtensions::glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);

    FSR3OpenGL::GLExtensions::glUseProgram(0);

    return 0;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_VisualizeMotionVectors(
    JNIEnv* env, jclass cls,
    jlong motionTexture,
    jlong outputTexture, jint width, jint height
) {
    GLuint motionTex = (GLuint)motionTexture;
    GLuint outputTex = (GLuint)outputTexture;

    if (!motionTex || !outputTex) {
        LOG_ERROR("Motion vector visualization: texture invalid");
        return -1;
    }

    {
        std::lock_guard<std::mutex> shaderLock(g_shaderMutex);
        if (!g_cachedVizProgram) {
            g_cachedVizProgram = CompileComputeShader(s_motionVectorVisualizeShader);
            if (!g_cachedVizProgram) {
                LOG_ERROR("Motion vector visualization shader compilation failed");
                return -1;
            }
        }
    }

    GLuint vizProgram = g_cachedVizProgram;
    FSR3OpenGL::GLExtensions::glUseProgram(vizProgram);

    {
        std::lock_guard<std::mutex> shaderLock(g_shaderMutex);
        if (g_vizLocMotion < 0) {
            g_vizLocMotion = FSR3OpenGL::GLExtensions::glGetUniformLocation(vizProgram, "uMotion");
            g_vizLocScale = FSR3OpenGL::GLExtensions::glGetUniformLocation(vizProgram, "uScale");
            g_vizLocOutput = FSR3OpenGL::GLExtensions::glGetUniformLocation(vizProgram, "uOutput");
        }
    }

    if (g_vizLocMotion >= 0) FSR3OpenGL::GLExtensions::glUniform1i(g_vizLocMotion, 0);
    if (g_vizLocScale >= 0) FSR3OpenGL::GLExtensions::glUniform2f(g_vizLocScale, (float)width, (float)height);
    if (g_vizLocOutput >= 0) FSR3OpenGL::GLExtensions::glUniform1i(g_vizLocOutput, 0);

    FSR3OpenGL::GLExtensions::glActiveTexture(GL_TEXTURE0);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, motionTex);

    FSR3OpenGL::GLExtensions::glBindImageTexture(0, outputTex, 0, GL_FALSE, 0, GL_WRITE_ONLY, GL_RGBA8);

    uint32_t numGroupsX = (width + 7) / 8;
    uint32_t numGroupsY = (height + 7) / 8;
    FSR3OpenGL::GLExtensions::glDispatchCompute(numGroupsX, numGroupsY, 1);
    FSR3OpenGL::GLExtensions::glMemoryBarrier(GL_SHADER_IMAGE_ACCESS_BARRIER_BIT);

    FSR3OpenGL::GLExtensions::glUseProgram(0);

    return 0;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_CreateResource(
    JNIEnv* env, jclass cls, jlong contextId, jint width, jint height, jint format
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    auto it = g_contexts.find(contextId);
    if (it == g_contexts.end()) return 0;

    GLenum glFormat = GL_RGBA16F;
    switch (format) {
        case 0: glFormat = GL_RGBA8; break;
        case 1: glFormat = GL_RGBA16F; break;
        case 2: glFormat = GL_RGBA32F; break;
        case 3: glFormat = GL_R16F; break;
        case 4: glFormat = GL_R32F; break;
        case 5: glFormat = GL_RG16F; break;
        case 6: glFormat = GL_RG32F; break;
        default: break;
    }

    GLuint tex = CreateTexture2D(width, height, glFormat, GL_RGBA, GL_HALF_FLOAT);
    return (jlong)tex;
}

JNIEXPORT void JNICALL Java_com_framegeneration_fsr3_FSR3Native_DestroyResource(
    JNIEnv* env, jclass cls, jlong contextId, jlong resource
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    GLuint tex = (GLuint)resource;
    if (tex) {
        FSR3OpenGL::GLExtensions::glDeleteTextures(1, &tex);
    }
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_UploadResource(
    JNIEnv* env, jclass cls, jlong contextId, jlong resource, jobject data, jint width, jint height, jint format
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    GLuint tex = (GLuint)resource;
    if (!tex) return -1;

    void* dataPtr = env->GetDirectBufferAddress(data);
    if (!dataPtr) return -1;

    GLenum glFormat = GL_RGBA;
    GLenum glType = GL_UNSIGNED_BYTE;

    switch (format) {
        case 0: 
            glFormat = GL_RGBA;
            glType = GL_UNSIGNED_BYTE;
            break;
        case 1: 
        case 2: 
            glFormat = GL_RGBA;
            glType = GL_FLOAT;
            break;
        case 3: 
        case 4: 
            glFormat = GL_RED;
            glType = GL_FLOAT;
            break;
        case 5: 
        case 6: 
            glFormat = GL_RG;
            glType = GL_FLOAT;
            break;
        default:
            glFormat = GL_RGBA;
            glType = GL_UNSIGNED_BYTE;
            break;
    }

    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, tex);
    FSR3OpenGL::GLExtensions::glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, glFormat, glType, dataPtr);
    FSR3OpenGL::GLExtensions::glBindTexture(GL_TEXTURE_2D, 0);

    return 0;
}

JNIEXPORT jlong JNICALL Java_com_framegeneration_fsr3_FSR3Native_CreateResourceFromGL(
    JNIEnv* env, jclass cls, jlong contextId, jint glTexture
) {
    return (jlong)glTexture;
}

JNIEXPORT jint JNICALL Java_com_framegeneration_fsr3_FSR3Native_CopyToGLTexture(
    JNIEnv* env, jclass cls, jlong contextId, jlong fsr3Resource, jint glTexture, jint width, jint height
) {
    std::lock_guard<std::mutex> lock(getFsr3GlobalMutex());

    auto it = g_contexts.find(contextId);
    if (it == g_contexts.end()) return -1;

    FSR3GLContext* ctx = it->second.get();
    GLuint srcTex = (GLuint)fsr3Resource;
    GLuint dstTex = (GLuint)glTexture;

    if (!srcTex || !dstTex) return -1;

    GLuint fbo;
    FSR3OpenGL::GLExtensions::glGenFramebuffers(1, &fbo);

    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    FSR3OpenGL::GLExtensions::glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, srcTex, 0);

    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    FSR3OpenGL::GLExtensions::glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, dstTex, 0);

    FSR3OpenGL::GLExtensions::glDrawBuffer(GL_COLOR_ATTACHMENT1);
    FSR3OpenGL::GLExtensions::glBlitFramebuffer(0, 0, width, height,
                                                    0, 0, width, height,
                                                    GL_COLOR_BUFFER_BIT, GL_LINEAR);

    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    FSR3OpenGL::GLExtensions::glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    FSR3OpenGL::GLExtensions::glDeleteFramebuffers(1, &fbo);

    return 0;
}

}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID reserved) {
    switch (reason) {
        case DLL_PROCESS_ATTACH:
            DisableThreadLibraryCalls(hModule);
            LOG_INFO("FSR3 JNI library loaded (OpenGL backend)");
            break;
        case DLL_PROCESS_DETACH:
            LOG_INFO("FSR3 JNI library unloaded");
            break;
    }
    return TRUE;
}