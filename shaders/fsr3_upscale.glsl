#version 450
#extension GL_EXT_samplerless_texture_functions : require
#extension GL_GOOGLE_include_directive : enable

layout(local_size_x = 8, local_size_y = 8) in;

layout(set = 0, binding = 0) uniform sampler2D inputColor;
layout(set = 0, binding = 1) uniform sampler2D inputDepth;
layout(set = 0, binding = 2) uniform sampler2D inputMotionVectors;
layout(set = 0, binding = 3) uniform sampler2D reactiveTex;
layout(set = 0, binding = 4) uniform sampler2D historyColor;
layout(set = 0, binding = 5, rgba16f) uniform image2D outputColor;
layout(set = 0, binding = 6, rgba16f) uniform image2D internalUpscaled;
layout(set = 0, binding = 7) uniform FSR3Constants {
    vec4 con0;
    vec4 con1;
    vec4 con2;
    vec4 con3;
    vec4 rcasConfig;
    vec2 jitter;
    vec2 motionVectorScale;
    vec2 renderSize;
    vec2 displaySize;
    vec2 downscaleFactor;
    vec2 inverseDisplaySize;
    float sharpness;
    float frameIndex;
    float deltaTime;
    float nearPlane;
    float farPlane;
    float viewSpaceToMeters;
    float deviceToView[4];
    int depthInverted;
    int resetFrame;
    float _padding[2];
} params;

const float FSR2_FP16_MIN = 6.10e-05;
const float FSR2_FP16_MAX = 65504.0;
const float FSR2_EPSILON = 1e-03;
const float FSR2_TONEMAP_EPSILON = 1.0 / FSR2_FP16_MAX;
const float FSR2_FLT_MAX = 3.402823466e+38;
const float FSR2_FLT_MIN = 1.175494351e-38;

const float fUpsampleLanczosWeightScale = 1.0 / 12.0;
const float fMaxAccumulationLanczosWeight = 1.0;
const float fAverageLanczosWeightPerFrame = 0.74 * fUpsampleLanczosWeightScale;
const float fAccumulationMaxOnMotion = 3.0 * fUpsampleLanczosWeightScale;

const int LOCK_LIFETIME_REMAINING = 0;
const int LOCK_TEMPORAL_LUMA = 1;

vec4 loadInputColor(ivec2 pos) {
    pos = clamp(pos, ivec2(0), ivec2(params.renderSize) - 1);
    return texelFetch(inputColor, pos, 0);
}

float loadInputDepth(ivec2 pos) {
    pos = clamp(pos, ivec2(0), ivec2(params.renderSize) - 1);
    return texelFetch(inputDepth, pos, 0).r;
}

vec2 loadMotionVector(ivec2 pos) {
    pos = clamp(pos, ivec2(0), ivec2(params.renderSize) - 1);
    vec2 mv = texelFetch(inputMotionVectors, pos, 0).xy;
    return mv * params.motionVectorScale;
}

vec4 sampleHistoryColor(vec2 uv) {
    return texture(historyColor, uv);
}

vec4 gatherEasuR(vec2 p) {
    ivec2 pos = ivec2(floor(p));
    vec4 result;
    result.x = texelFetch(inputColor, pos + ivec2(0, 0), 0).r;
    result.y = texelFetch(inputColor, pos + ivec2(1, 0), 0).r;
    result.z = texelFetch(inputColor, pos + ivec2(1, 1), 0).r;
    result.w = texelFetch(inputColor, pos + ivec2(0, 1), 0).r;
    return result;
}

vec4 gatherEasuG(vec2 p) {
    ivec2 pos = ivec2(floor(p));
    vec4 result;
    result.x = texelFetch(inputColor, pos + ivec2(0, 0), 0).g;
    result.y = texelFetch(inputColor, pos + ivec2(1, 0), 0).g;
    result.z = texelFetch(inputColor, pos + ivec2(1, 1), 0).g;
    result.w = texelFetch(inputColor, pos + ivec2(0, 1), 0).g;
    return result;
}

vec4 gatherEasuB(vec2 p) {
    ivec2 pos = ivec2(floor(p));
    vec4 result;
    result.x = texelFetch(inputColor, pos + ivec2(0, 0), 0).b;
    result.y = texelFetch(inputColor, pos + ivec2(1, 0), 0).b;
    result.z = texelFetch(inputColor, pos + ivec2(1, 1), 0).b;
    result.w = texelFetch(inputColor, pos + ivec2(0, 1), 0).b;
    return result;
}

float rcp(float x) { return 1.0 / x; }

float min3F(float a, float b, float c) { return min(a, min(b, c)); }
float max3F(float a, float b, float c) { return max(a, max(b, c)); }

vec3 min3V3(vec3 a, vec3 b, vec3 c) { return min(a, min(b, c)); }
vec3 max3V3(vec3 a, vec3 b, vec3 c) { return max(a, max(b, c)); }

float approximateReciprocal(float x) {
    return rcp(x);
}

float approximateReciprocalSquareRoot(float x) {
    return 1.0 / sqrt(x);
}

void easuTap(
    inout vec3 accumulatedColor,
    inout float accumulatedWeight,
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
    
    float weightB = 2.0 / 5.0 * distanceSquared - 1.0;
    float weightA = negativeLobeStrength * distanceSquared - 1.0;
    weightB *= weightB;
    weightA *= weightA;
    weightB = 25.0 / 16.0 * weightB - (25.0 / 16.0 - 1.0);
    float weight = weightB * weightA;
    
    accumulatedColor += color * weight;
    accumulatedWeight += weight;
}

void easuSet(
    inout vec2 direction,
    inout float len,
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
    lengthX = approximateReciprocal(lengthX);
    float directionX = lD - lB;
    direction.x += directionX * weight;
    lengthX = clamp(abs(directionX) * lengthX, 0.0, 1.0);
    lengthX *= lengthX;
    len += lengthX * weight;
    
    float ec = lE - lC;
    float ca = lC - lA;
    float lengthY = max(abs(ec), abs(ca));
    lengthY = approximateReciprocal(lengthY);
    float directionY = lE - lA;
    direction.y += directionY * weight;
    lengthY = clamp(abs(directionY) * lengthY, 0.0, 1.0);
    lengthY *= lengthY;
    len += lengthY * weight;
}

void easuProcess(
    out vec3 pix,
    uvec2 ip)
{
    vec2 pp = vec2(ip) * params.con0.xy + params.con0.zw;
    vec2 fp = floor(pp);
    pp -= fp;
    
    vec2 p0 = fp * params.con1.xy + params.con1.zw;
    vec2 p1 = p0 + params.con2.xy;
    vec2 p2 = p0 + params.con2.zw;
    vec2 p3 = p0 + params.con3.xy;
    
    vec4 bczzR = gatherEasuR(p0);
    vec4 bczzG = gatherEasuG(p0);
    vec4 bczzB = gatherEasuB(p0);
    vec4 ijfeR = gatherEasuR(p1);
    vec4 ijfeG = gatherEasuG(p1);
    vec4 ijfeB = gatherEasuB(p1);
    vec4 klhgR = gatherEasuR(p2);
    vec4 klhgG = gatherEasuG(p2);
    vec4 klhgB = gatherEasuB(p2);
    vec4 zzonR = gatherEasuR(p3);
    vec4 zzonG = gatherEasuG(p3);
    vec4 zzonB = gatherEasuB(p3);
    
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
    easuSet(dir, len, pp, true,  false, false, false, bL, eL, fL, gL, jL);
    easuSet(dir, len, pp, false, true,  false, false, cL, fL, gL, hL, kL);
    easuSet(dir, len, pp, false, false, true,  false, fL, iL, jL, kL, nL);
    easuSet(dir, len, pp, false, false, false, true,  gL, jL, kL, lL, oL);
    
    vec2 dir2 = dir * dir;
    float dirR = dir2.x + dir2.y;
    bool zro = dirR < 1.0 / 32768.0;
    dirR = approximateReciprocalSquareRoot(dirR);
    dirR = zro ? 1.0 : dirR;
    dir.x = zro ? 1.0 : dir.x;
    dir *= dirR;
    
    len = len * 0.5;
    len *= len;
    
    float stretch = (dir.x * dir.x + dir.y * dir.y) * approximateReciprocal(max(abs(dir.x), abs(dir.y)));
    
    vec2 len2 = vec2(1.0 + (stretch - 1.0) * len, 1.0 - 0.5 * len);
    
    float lob = 0.5 + (0.25 - 0.04 - 0.5) * len;
    
    float clp = approximateReciprocal(lob);
    
    vec3 min4 = min(min3V3(vec3(ijfeR.z, ijfeG.z, ijfeB.z),
                         vec3(klhgR.w, klhgG.w, klhgB.w),
                         vec3(ijfeR.y, ijfeG.y, ijfeB.y)),
                    vec3(klhgR.x, klhgG.x, klhgB.x));
    vec3 max4 = max(max3V3(vec3(ijfeR.z, ijfeG.z, ijfeB.z),
                         vec3(klhgR.w, klhgG.w, klhgB.w),
                         vec3(ijfeR.y, ijfeG.y, ijfeB.y)),
                    vec3(klhgR.x, klhgG.x, klhgB.x));
    
    vec3 aC = vec3(0.0);
    float aW = 0.0;
    easuTap(aC, aW, vec2( 0.0, -1.0) - pp, dir, len2, lob, clp, vec3(bczzR.x, bczzG.x, bczzB.x));
    easuTap(aC, aW, vec2( 1.0, -1.0) - pp, dir, len2, lob, clp, vec3(bczzR.y, bczzG.y, bczzB.y));
    easuTap(aC, aW, vec2(-1.0,  1.0) - pp, dir, len2, lob, clp, vec3(ijfeR.x, ijfeG.x, ijfeB.x));
    easuTap(aC, aW, vec2( 0.0,  1.0) - pp, dir, len2, lob, clp, vec3(ijfeR.y, ijfeG.y, ijfeB.y));
    easuTap(aC, aW, vec2( 0.0,  0.0) - pp, dir, len2, lob, clp, vec3(ijfeR.z, ijfeG.z, ijfeB.z));
    easuTap(aC, aW, vec2(-1.0,  0.0) - pp, dir, len2, lob, clp, vec3(ijfeR.w, ijfeG.w, ijfeB.w));
    easuTap(aC, aW, vec2( 1.0,  1.0) - pp, dir, len2, lob, clp, vec3(klhgR.x, klhgG.x, klhgB.x));
    easuTap(aC, aW, vec2( 2.0,  1.0) - pp, dir, len2, lob, clp, vec3(klhgR.y, klhgG.y, klhgB.y));
    easuTap(aC, aW, vec2( 2.0,  0.0) - pp, dir, len2, lob, clp, vec3(klhgR.z, klhgG.z, klhgB.z));
    easuTap(aC, aW, vec2( 1.0,  0.0) - pp, dir, len2, lob, clp, vec3(klhgR.w, klhgG.w, klhgB.w));
    easuTap(aC, aW, vec2( 1.0,  2.0) - pp, dir, len2, lob, clp, vec3(zzonR.z, zzonG.z, zzonB.z));
    easuTap(aC, aW, vec2( 0.0,  2.0) - pp, dir, len2, lob, clp, vec3(zzonR.w, zzonG.w, zzonB.w));
    
    pix = min(max4, max(min4, aC * rcp(aW)));
}

vec4 rcasLoad(ivec2 p) {
    p = clamp(p, ivec2(0), ivec2(params.displaySize) - 1);
    return imageLoad(internalUpscaled, p);
}

void rcasInput(inout float r, inout float g, inout float b) {
}

const float FSR_RCAS_LIMIT = 0.25 - (1.0 / 16.0);

void rcasProcess(
    out float pixR,
    out float pixG,
    out float pixB,
    uvec2 ip)
{
    ivec2 sp = ivec2(ip);
    vec3 b = rcasLoad(sp + ivec2(0, -1)).rgb;
    vec3 d = rcasLoad(sp + ivec2(-1, 0)).rgb;
    vec3 e = rcasLoad(sp).rgb;
    vec3 f = rcasLoad(sp + ivec2(1, 0)).rgb;
    vec3 h = rcasLoad(sp + ivec2(0, 1)).rgb;
    
    float bR = b.r, bG = b.g, bB = b.b;
    float dR = d.r, dG = d.g, dB = d.b;
    float eR = e.r, eG = e.g, eB = e.b;
    float fR = f.r, fG = f.g, fB = f.b;
    float hR = h.r, hG = h.g, hB = h.b;
    
    rcasInput(bR, bG, bB);
    rcasInput(dR, dG, dB);
    rcasInput(eR, eG, eB);
    rcasInput(fR, fG, fB);
    rcasInput(hR, hG, hB);
    
    float bL = bB * 0.5 + (bR * 0.5 + bG);
    float dL = dB * 0.5 + (dR * 0.5 + dG);
    float eL = eB * 0.5 + (eR * 0.5 + eG);
    float fL = fB * 0.5 + (fR * 0.5 + fG);
    float hL = hB * 0.5 + (hR * 0.5 + hG);
    
    float nz = 0.25 * bL + 0.25 * dL + 0.25 * fL + 0.25 * hL - eL;
    nz = clamp(abs(nz) * approximateReciprocal(max3F(max3F(bL, dL, eL), fL, hL) - min3F(min3F(bL, dL, eL), fL, hL)), 0.0, 1.0);
    nz = -0.5 * nz + 1.0;
    
    float mn4R = min(min3F(bR, dR, fR), hR);
    float mn4G = min(min3F(bG, dG, fG), hG);
    float mn4B = min(min3F(bB, dB, fB), hB);
    float mx4R = max(max3F(bR, dR, fR), hR);
    float mx4G = max(max3F(bG, dG, fG), hG);
    float mx4B = max(max3F(bB, dB, fB), hB);
    
    vec2 peakC = vec2(1.0, -4.0);
    
    float hitMinR = mn4R * rcp(4.0 * mx4R);
    float hitMinG = mn4G * rcp(4.0 * mx4G);
    float hitMinB = mn4B * rcp(4.0 * mx4B);
    float hitMaxR = (peakC.x - mx4R) * rcp(4.0 * mn4R + peakC.y);
    float hitMaxG = (peakC.x - mx4G) * rcp(4.0 * mn4G + peakC.y);
    float hitMaxB = (peakC.x - mx4B) * rcp(4.0 * mn4B + peakC.y);
    
    float lobeR = max(-hitMinR, hitMaxR);
    float lobeG = max(-hitMinG, hitMaxG);
    float lobeB = max(-hitMinB, hitMaxB);
    float lobe = max(-FSR_RCAS_LIMIT, min(max3F(lobeR, lobeG, lobeB), 0.0)) * params.rcasConfig.x;
    
    lobe *= nz;
    
    float rcpL = approximateReciprocal(4.0 * lobe + 1.0);
    pixR = (lobe * bR + lobe * dR + lobe * hR + lobe * fR + eR) * rcpL;
    pixG = (lobe * bG + lobe * dG + lobe * hG + lobe * fG + eG) * rcpL;
    pixB = (lobe * bB + lobe * dB + lobe * hB + lobe * fB + eB) * rcpL;
}

float lanczos2(float x) {
    const float PI = 3.141592653589793;
    if (abs(x) >= 2.0) return 0.0;
    if (abs(x) < FSR2_EPSILON) return 1.0;
    return (2.0 * sin(PI * x) * sin(PI * x * 0.5)) / (PI * PI * x * x);
}

float lanczos2ApproxSq(float x2) {
    float x = sqrt(x2);
    return lanczos2(x);
}

struct RectificationBox {
    vec3 boxCenter;
    vec3 boxVec;
    vec3 aabbMin;
    vec3 aabbMax;
    float fBoxCenterWeight;
};

void rectificationBoxReset(inout RectificationBox box) {
    box.fBoxCenterWeight = 0.0;
    box.boxCenter = vec3(0.0);
    box.boxVec = vec3(0.0);
    box.aabbMin = vec3(FSR2_FLT_MAX);
    box.aabbMax = vec3(-FSR2_FLT_MAX);
}

void rectificationBoxAddInitialSample(inout RectificationBox box, vec3 colorSample, float fSampleWeight) {
    box.aabbMin = colorSample;
    box.aabbMax = colorSample;
    vec3 weightedSample = colorSample * fSampleWeight;
    box.boxCenter = weightedSample;
    box.boxVec = colorSample * weightedSample;
    box.fBoxCenterWeight = fSampleWeight;
}

void rectificationBoxAddSample(inout RectificationBox box, vec3 colorSample, float fSampleWeight) {
    box.aabbMin = min(box.aabbMin, colorSample);
    box.aabbMax = max(box.aabbMax, colorSample);
    vec3 weightedSample = colorSample * fSampleWeight;
    box.boxCenter += weightedSample;
    box.boxVec += colorSample * weightedSample;
    box.fBoxCenterWeight += fSampleWeight;
}

void rectificationBoxComputeVarianceBoxData(inout RectificationBox box) {
    box.fBoxCenterWeight = abs(box.fBoxCenterWeight) > FSR2_EPSILON ? box.fBoxCenterWeight : 1.0;
    box.boxCenter /= box.fBoxCenterWeight;
    box.boxVec /= box.fBoxCenterWeight;
    vec3 stdDev = sqrt(abs(box.boxVec - box.boxCenter * box.boxCenter));
    box.boxVec = stdDev;
}

float rgbToLuma(vec3 rgb) {
    return dot(rgb, vec3(0.2126, 0.7152, 0.0722));
}

vec3 rgbToYCoCg(vec3 rgb) {
    return vec3(
        0.25 * rgb.r + 0.5 * rgb.g + 0.25 * rgb.b,
        0.5 * rgb.r - 0.5 * rgb.b,
        -0.25 * rgb.r + 0.5 * rgb.g - 0.25 * rgb.b
    );
}

vec3 yCoCgToRGB(vec3 yCoCg) {
    return vec3(
        yCoCg.x + yCoCg.y - yCoCg.z,
        yCoCg.x + yCoCg.z,
        yCoCg.x - yCoCg.y - yCoCg.z
    );
}

vec3 tonemap(vec3 rgb) {
    return rgb / (max(max(0.0, rgb.r), max(rgb.g, rgb.b)) + 1.0);
}

vec3 inverseTonemap(vec3 rgb) {
    return rgb / max(FSR2_TONEMAP_EPSILON, 1.0 - max(rgb.r, max(rgb.g, rgb.b)));
}

float getViewSpaceDepth(float deviceDepth) {
    return params.deviceToView[1] / (deviceDepth - params.deviceToView[0]);
}

vec3 getViewSpacePosition(ivec2 viewportPos, ivec2 viewportSize, float deviceDepth) {
    float Z = getViewSpaceDepth(deviceDepth);
    vec2 ndcPos = vec2(viewportPos) / vec2(viewportSize) * vec2(2.0, -2.0) + vec2(-1.0, 1.0);
    float X = params.deviceToView[2] * ndcPos.x * Z;
    float Y = params.deviceToView[3] * ndcPos.y * Z;
    return vec3(X, Y, Z);
}

vec2 clampUv(vec2 uv, ivec2 textureSize, ivec2 resourceSize) {
    vec2 sampleLocation = uv * vec2(textureSize);
    vec2 clampedLocation = max(vec2(0.5), min(sampleLocation, vec2(textureSize) - 0.5));
    return clampedLocation / vec2(resourceSize);
}

bool isUvInside(vec2 uv) {
    return all(greaterThanEqual(uv, vec2(0.0))) && all(lessThanEqual(uv, vec2(1.0)));
}

float computeMaxKernelWeight() {
    const float fKernelSizeBias = 1.0;
    float fKernelWeight = 1.0 + (params.downscaleFactor.x - 1.0) * fKernelSizeBias;
    return min(1.99, fKernelWeight);
}

float getUpsampleLanczosWeight(vec2 fSrcSampleOffset, float fKernelWeight) {
    vec2 fSrcSampleOffsetBiased = fSrcSampleOffset * fKernelWeight;
    return lanczos2ApproxSq(dot(fSrcSampleOffsetBiased, fSrcSampleOffsetBiased));
}

vec4 computeUpsampledColorAndWeight(
    ivec2 iPxHrPos,
    inout RectificationBox clippingBox,
    float fReactiveFactor,
    bool bIsNewSample)
{
    vec2 fDstOutputPos = vec2(iPxHrPos) + 0.5;
    vec2 fSrcOutputPos = fDstOutputPos * params.downscaleFactor;
    ivec2 iSrcInputPos = ivec2(floor(fSrcOutputPos));
    
    vec2 fSrcUnjitteredPos = (vec2(iSrcInputPos) + 0.5) - params.jitter;
    
    ivec2 offsetTL;
    offsetTL.x = (fSrcUnjitteredPos.x > fSrcOutputPos.x) ? -2 : -1;
    offsetTL.y = (fSrcUnjitteredPos.y > fSrcOutputPos.y) ? -2 : -1;
    
    bool bFlipRow = fSrcUnjitteredPos.y > fSrcOutputPos.y;
    bool bFlipCol = fSrcUnjitteredPos.x > fSrcOutputPos.x;
    
    vec3 fSamples[16];
    
    for (int row = 0; row < 4; row++) {
        for (int col = 0; col < 4; col++) {
            int iSampleIndex = col + (row << 2);
            ivec2 sampleColRow = ivec2(
                bFlipCol ? (3 - col) : col,
                bFlipRow ? (3 - row) : row
            );
            ivec2 iSrcSamplePos = iSrcInputPos + offsetTL + sampleColRow;
            iSrcSamplePos = clamp(iSrcSamplePos, ivec2(0), ivec2(params.renderSize) - 1);
            fSamples[iSampleIndex] = loadInputColor(iSrcSamplePos).rgb;
        }
    }
    
    vec4 fColorAndWeight = vec4(0.0);
    
    vec2 fBaseSampleOffset = fSrcUnjitteredPos - fSrcOutputPos;
    
    const float fKernelReactiveFactor = max(fReactiveFactor, float(bIsNewSample));
    const float fKernelBiasMax = computeMaxKernelWeight() * (1.0 - fKernelReactiveFactor);
    const float fKernelBiasMin = max(1.0, ((1.0 + fKernelBiasMax) * 0.3));
    const float fKernelBiasFactor = max(0.0, max(0.25 * 0.0, fKernelReactiveFactor));
    const float fKernelBias = mix(fKernelBiasMax, fKernelBiasMin, fKernelBiasFactor);
    
    const float fRectificationCurveBias = mix(-2.0, -3.0, clamp(0.0 / 50.0, 0.0, 1.0));
    
    vec2 fOffsetTL = vec2(offsetTL);
    
    for (int row = 0; row < 4; row++) {
        for (int col = 0; col < 4; col++) {
            int iSampleIndex = col + (row << 2);
            
            ivec2 sampleColRow = ivec2(
                bFlipCol ? (3 - col) : col,
                bFlipRow ? (3 - row) : row
            );
            vec2 fOffset = fOffsetTL + vec2(sampleColRow);
            vec2 fSrcSampleOffset = fBaseSampleOffset + fOffset;
            
            ivec2 iSrcSamplePos = iSrcInputPos + offsetTL + sampleColRow;
            float fOnScreenFactor = float(all(greaterThanEqual(iSrcSamplePos, ivec2(0))) && 
                                          all(lessThan(iSrcSamplePos, ivec2(params.renderSize))));
            float fSampleWeight = fOnScreenFactor * getUpsampleLanczosWeight(fSrcSampleOffset, fKernelBias);
            
            fColorAndWeight += vec4(fSamples[iSampleIndex] * fSampleWeight, fSampleWeight);
            
            {
                float fSrcSampleOffsetSq = dot(fSrcSampleOffset, fSrcSampleOffset);
                float fBoxSampleWeight = exp(fRectificationCurveBias * fSrcSampleOffsetSq);
                
                bool bInitialSample = (row == 0) && (col == 0);
                if (bInitialSample) {
                    rectificationBoxAddInitialSample(clippingBox, fSamples[iSampleIndex], fBoxSampleWeight);
                } else {
                    rectificationBoxAddSample(clippingBox, fSamples[iSampleIndex], fBoxSampleWeight);
                }
            }
        }
    }
    
    rectificationBoxComputeVarianceBoxData(clippingBox);
    
    fColorAndWeight.w *= float(fColorAndWeight.w > FSR2_EPSILON);
    
    if (fColorAndWeight.w > FSR2_EPSILON) {
        fColorAndWeight.xyz = fColorAndWeight.xyz / fColorAndWeight.w;
        fColorAndWeight.w *= fUpsampleLanczosWeightScale;
        
        fColorAndWeight.xyz = clamp(fColorAndWeight.xyz, clippingBox.aabbMin, clippingBox.aabbMax);
    }
    
    return fColorAndWeight;
}

void accumulate(
    vec3 fUpsampledColorAndWeight,
    inout vec3 fHistoryColor,
    inout vec3 fAccumulation,
    float fUpsampledWeight)
{
    fAccumulation = max(vec3(FSR2_EPSILON), fAccumulation + vec3(fUpsampledWeight));
    
    vec3 fAlpha = vec3(fUpsampledWeight) / fAccumulation;
    fHistoryColor = mix(fHistoryColor, fUpsampledColorAndWeight, fAlpha);
}

void rectifyHistory(
    RectificationBox clippingBox,
    inout vec3 fHistoryColor,
    inout vec3 fAccumulation,
    float fLockContributionThisFrame,
    float fTemporalReactiveFactor,
    float fLumaInstabilityFactor)
{
    float fScaleFactorInfluence = min(20.0, pow(1.0 / (params.downscaleFactor.x * params.downscaleFactor.y), 3.0));
    
    float fBoxScale = mix(fScaleFactorInfluence, 1.0, 0.0);
    
    vec3 fScaledBoxVec = clippingBox.boxVec * fBoxScale;
    vec3 boxMin = clippingBox.boxCenter - fScaledBoxVec;
    vec3 boxMax = clippingBox.boxCenter + fScaledBoxVec;
    
    boxMin = max(clippingBox.aabbMin, boxMin);
    boxMax = min(clippingBox.aabbMax, boxMax);
    
    if (any(greaterThan(boxMin, fHistoryColor)) || any(greaterThan(fHistoryColor, boxMax))) {
        vec3 fClampedHistoryColor = clamp(fHistoryColor, boxMin, boxMax);
        
        vec3 fHistoryContribution = vec3(max(fLumaInstabilityFactor, fLockContributionThisFrame));
        
        const float fReactiveFactor = fTemporalReactiveFactor;
        const float fReactiveContribution = 1.0 - pow(fReactiveFactor, 1.0 / 2.0);
        fHistoryContribution *= fReactiveContribution;
        
        fHistoryColor = mix(fClampedHistoryColor, fHistoryColor, clamp(fHistoryContribution, 0.0, 1.0));
        
        vec3 fAccumulationMin = min(fAccumulation, vec3(0.1));
        fAccumulation = mix(fAccumulationMin, fAccumulation, clamp(fHistoryContribution, 0.0, 1.0));
    }
}

void easuPass(uvec2 dispatchThreadId) {
    if (dispatchThreadId.x >= uint(params.displaySize.x) || 
        dispatchThreadId.y >= uint(params.displaySize.y)) {
        return;
    }
    
    vec3 color;
    easuProcess(color, dispatchThreadId);
    
    imageStore(internalUpscaled, ivec2(dispatchThreadId), vec4(color, 1.0));
}

void rcasPass(uvec2 dispatchThreadId) {
    if (dispatchThreadId.x >= uint(params.displaySize.x) || 
        dispatchThreadId.y >= uint(params.displaySize.y)) {
        return;
    }
    
    float r, g, b;
    rcasProcess(r, g, b, dispatchThreadId);
    
    imageStore(outputColor, ivec2(dispatchThreadId), vec4(r, g, b, 1.0));
}

// Temporal accumulation pass - currently disabled, can be enabled for TAA support
// To enable: uncomment the call in main() between easuPass and rcasPass
void temporalAccumulatePass(ivec2 iPxHrPos) {
    if (iPxHrPos.x >= int(params.displaySize.x) || iPxHrPos.y >= int(params.displaySize.y)) {
        return;
    }
    
    vec2 fHrUv = (vec2(iPxHrPos) + 0.5) / params.displaySize;
    
    vec2 fLrUvJittered = fHrUv + params.jitter / params.renderSize;
    fLrUvJittered = clampUv(fLrUvJittered, ivec2(params.renderSize), ivec2(params.renderSize));
    
    vec2 fMotionVector = loadMotionVector(iPxHrPos);
    float fHrVelocity = length(fMotionVector * params.displaySize);
    
    vec2 fReprojectedHrUv = fHrUv - fMotionVector;
    bool bIsExistingSample = isUvInside(fReprojectedHrUv) && (params.resetFrame == 0);
    
    vec3 fHistoryColor = vec3(0.0);
    float fTemporalReactiveFactor = 0.0;
    
    if (bIsExistingSample) {
        vec4 historySample = sampleHistoryColor(fReprojectedHrUv);
        fHistoryColor = historySample.rgb;
        fTemporalReactiveFactor = historySample.a;
    }
    
    bool bIsNewSample = !bIsExistingSample || (params.resetFrame != 0);
    
    RectificationBox clippingBox;
    rectificationBoxReset(clippingBox);
    
    float fThisFrameReactiveFactor = fTemporalReactiveFactor;
    
    vec4 fUpsampledColorAndWeight = computeUpsampledColorAndWeight(
        iPxHrPos, clippingBox, fThisFrameReactiveFactor, bIsNewSample);
    
    vec3 fAccumulation = vec3(fMaxAccumulationLanczosWeight) * 
                         float(bIsExistingSample) * 
                         (1.0 - fThisFrameReactiveFactor);
    
    if (bIsNewSample) {
        fHistoryColor = fUpsampledColorAndWeight.xyz;
    } else {
        rectifyHistory(clippingBox, fHistoryColor, fAccumulation, 0.0, fThisFrameReactiveFactor, 0.0);
        accumulate(fUpsampledColorAndWeight.xyz, fHistoryColor, fAccumulation, fUpsampledColorAndWeight.w);
    }
    
    fTemporalReactiveFactor = min(0.99, fTemporalReactiveFactor);
    fTemporalReactiveFactor = bIsNewSample ? 1.0 : fTemporalReactiveFactor;
    
    imageStore(outputColor, iPxHrPos, vec4(fHistoryColor, fTemporalReactiveFactor));
}

void main() {
    uvec2 dispatchThreadId = gl_GlobalInvocationID.xy;
    
    easuPass(dispatchThreadId);
    
    barrier();
    memoryBarrier();
    groupMemoryBarrier();
    
    rcasPass(dispatchThreadId);
}
