#version 330 core

// FSR 3.0 - EASU (Edge Adaptive Spatial Upsampling)
// Simplified version for Minecraft OpenGL

uniform sampler2D u_InputTexture;
uniform vec2 u_InputSize;
uniform vec2 u_OutputSize;

in vec2 v_TexCoord;
out vec4 fragColor;

#define FSR_EASU_F 1

// Approximate reciprocal
float rcp(float x) {
    return 1.0 / x;
}

// Approximate reciprocal square root
float rsq(float x) {
    return inversesqrt(x);
}

// Bit manipulation for float
float f16ToF32(uint h) {
    return uintBitsToFloat(h << 16);
}

uint f32ToF16(float f) {
    return floatBitsToUint(f) >> 16;
}

// FSR EASU constants
vec4 con0, con1, con2, con3;

void setupEasuConstants(vec2 inputSize, vec2 outputSize) {
    con0[0] = inputSize.x / outputSize.x;
    con0[1] = inputSize.y / outputSize.y;
    con0[2] = 0.5 * inputSize.x / outputSize.x - 0.5;
    con0[3] = 0.5 * inputSize.y / outputSize.y - 0.5;
    
    con1[0] = 1.0 / inputSize.x;
    con1[1] = 1.0 / inputSize.y;
    con1[2] = 1.0 / inputSize.x;
    con1[3] = -1.0 / inputSize.y;
    
    con2[0] = -1.0 / inputSize.x;
    con2[1] = 2.0 / inputSize.y;
    con2[2] = 1.0 / inputSize.x;
    con2[3] = 2.0 / inputSize.y;
    
    con3[0] = 0.0;
    con3[1] = 4.0 / inputSize.y;
    con3[2] = 0.0;
    con3[3] = 0.0;
}

// Sample with gather emulation
vec4 sampleGather(vec2 uv, int component) {
    vec2 texelSize = 1.0 / u_InputSize;
    vec4 result;
    result.x = texture(u_InputTexture, uv + vec2(0.0, 0.0))[component];
    result.y = texture(u_InputTexture, uv + vec2(texelSize.x, 0.0))[component];
    result.z = texture(u_InputTexture, uv + vec2(texelSize.x, texelSize.y))[component];
    result.w = texture(u_InputTexture, uv + vec2(0.0, texelSize.y))[component];
    return result;
}

// FSR EASU tap function
void fsrEasuTap(inout vec3 aC, inout float aW, vec2 off, vec2 dir, vec2 len, float lob, float clp, vec3 c) {
    vec2 v;
    v.x = (off.x * dir.x) + (off.y * dir.y);
    v.y = (off.x * (-dir.y)) + (off.y * dir.x);
    v *= len;
    float d2 = v.x * v.x + v.y * v.y;
    d2 = min(d2, clp);
    float wB = 0.4 * d2 - 1.0;
    float wA = lob * d2 - 1.0;
    wB *= wB;
    wA *= wA;
    wB = 1.5625 * wB + -0.5625;
    float w = wB * wA;
    aC += c * w;
    aW += w;
}

// FSR EASU set function
void fsrEasuSet(inout vec2 dir, inout float len, vec2 pp, bool biS, bool biT, bool biU, bool biV, float lA, float lB, float lC, float lD, float lE) {
    float w = 0.0;
    if (biS) w = (1.0 - pp.x) * (1.0 - pp.y);
    if (biT) w = pp.x * (1.0 - pp.y);
    if (biU) w = (1.0 - pp.x) * pp.y;
    if (biV) w = pp.x * pp.y;
    
    float dc = lD - lC;
    float cb = lC - lB;
    float lenX = max(abs(dc), abs(cb));
    lenX = rcp(lenX);
    float dirX = lD - lB;
    dir.x += dirX * w;
    lenX = clamp(abs(dirX) * lenX, 0.0, 1.0);
    lenX *= lenX;
    len += lenX * w;
    
    float ec = lE - lC;
    float ca = lC - lA;
    float lenY = max(abs(ec), abs(ca));
    lenY = rcp(lenY);
    float dirY = lE - lA;
    dir.y += dirY * w;
    lenY = clamp(abs(dirY) * lenY, 0.0, 1.0);
    lenY *= lenY;
    len += lenY * w;
}

// Main FSR EASU function
vec3 fsrEasu(ivec2 ip) {
    vec2 pp = vec2(ip) * con0.xy + con0.zw;
    vec2 fp = floor(pp);
    pp -= fp;
    
    vec2 p0 = fp * con1.xy + con1.zw;
    vec2 p1 = p0 + con2.xy;
    vec2 p2 = p0 + con2.zw;
    vec2 p3 = p0 + con3.xy;
    
    vec4 bczzR = sampleGather(p0, 0);
    vec4 bczzG = sampleGather(p0, 1);
    vec4 bczzB = sampleGather(p0, 2);
    
    vec4 ijfeR = sampleGather(p1, 0);
    vec4 ijfeG = sampleGather(p1, 1);
    vec4 ijfeB = sampleGather(p1, 2);
    
    vec4 klhgR = sampleGather(p2, 0);
    vec4 klhgG = sampleGather(p2, 1);
    vec4 klhgB = sampleGather(p2, 2);
    
    vec4 zzonR = sampleGather(p3, 0);
    vec4 zzonG = sampleGather(p3, 1);
    vec4 zzonB = sampleGather(p3, 2);
    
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
    
    fsrEasuSet(dir, len, pp, true, false, false, false, bL, eL, fL, gL, jL);
    fsrEasuSet(dir, len, pp, false, true, false, false, cL, fL, gL, hL, kL);
    fsrEasuSet(dir, len, pp, false, false, true, false, fL, iL, jL, kL, nL);
    fsrEasuSet(dir, len, pp, false, false, false, true, gL, jL, kL, lL, oL);
    
    vec2 dir2 = dir * dir;
    float dirR = dir2.x + dir2.y;
    bool zro = dirR < (1.0 / 32768.0);
    dirR = rsq(dirR);
    dirR = zro ? 1.0 : dirR;
    dir.x = zro ? 1.0 : dir.x;
    dir *= dirR;
    
    len = len * 0.5;
    len *= len;
    
    float stretch = (dir.x * dir.x + dir.y * dir.y) * rcp(max(abs(dir.x), abs(dir.y)));
    vec2 len2 = vec2(1.0 + (stretch - 1.0) * len, 1.0 + -0.5 * len);
    float lob = 0.5 + -0.04 * len;
    float clp = rcp(lob);
    
    vec3 min4 = min(min(vec3(ijfeR.z, ijfeG.z, ijfeB.z), vec3(klhgR.w, klhgG.w, klhgB.w)), 
                    min(vec3(ijfeR.y, ijfeG.y, ijfeB.y), vec3(klhgR.x, klhgG.x, klhgB.x)));
    vec3 max4 = max(max(vec3(ijfeR.z, ijfeG.z, ijfeB.z), vec3(klhgR.w, klhgG.w, klhgB.w)), 
                    max(vec3(ijfeR.y, ijfeG.y, ijfeB.y), vec3(klhgR.x, klhgG.x, klhgB.x)));
    
    vec3 aC = vec3(0.0);
    float aW = 0.0;
    
    fsrEasuTap(aC, aW, vec2(0.0, -1.0) - pp, dir, len2, lob, clp, vec3(bczzR.x, bczzG.x, bczzB.x));
    fsrEasuTap(aC, aW, vec2(1.0, -1.0) - pp, dir, len2, lob, clp, vec3(bczzR.y, bczzG.y, bczzB.y));
    fsrEasuTap(aC, aW, vec2(-1.0, 1.0) - pp, dir, len2, lob, clp, vec3(ijfeR.x, ijfeG.x, ijfeB.x));
    fsrEasuTap(aC, aW, vec2(0.0, 1.0) - pp, dir, len2, lob, clp, vec3(ijfeR.y, ijfeG.y, ijfeB.y));
    fsrEasuTap(aC, aW, vec2(0.0, 0.0) - pp, dir, len2, lob, clp, vec3(ijfeR.z, ijfeG.z, ijfeB.z));
    fsrEasuTap(aC, aW, vec2(-1.0, 0.0) - pp, dir, len2, lob, clp, vec3(ijfeR.w, ijfeG.w, ijfeB.w));
    fsrEasuTap(aC, aW, vec2(1.0, 1.0) - pp, dir, len2, lob, clp, vec3(klhgR.x, klhgG.x, klhgB.x));
    fsrEasuTap(aC, aW, vec2(2.0, 1.0) - pp, dir, len2, lob, clp, vec3(klhgR.y, klhgG.y, klhgB.y));
    fsrEasuTap(aC, aW, vec2(2.0, 0.0) - pp, dir, len2, lob, clp, vec3(klhgR.z, klhgG.z, klhgB.z));
    fsrEasuTap(aC, aW, vec2(1.0, 0.0) - pp, dir, len2, lob, clp, vec3(klhgR.w, klhgG.w, klhgB.w));
    fsrEasuTap(aC, aW, vec2(1.0, 2.0) - pp, dir, len2, lob, clp, vec3(zzonR.z, zzonG.z, zzonB.z));
    fsrEasuTap(aC, aW, vec2(0.0, 2.0) - pp, dir, len2, lob, clp, vec3(zzonR.w, zzonG.w, zzonB.w));
    
    return min(max4, max(min4, aC * rcp(aW)));
}

void main() {
    setupEasuConstants(u_InputSize, u_OutputSize);
    
    ivec2 ip = ivec2(v_TexCoord * u_OutputSize);
    vec3 color = fsrEasu(ip);
    
    fragColor = vec4(color, 1.0);
}
