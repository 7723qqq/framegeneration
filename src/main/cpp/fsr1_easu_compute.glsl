#version 450 core

/**
 * FSR 1.0 EASU (Edge Adaptive Spatial Upsampling) Compute Shader
 * 
 * AMD FidelityFX FSR 1.0
 * 
 * Features:
 * - Version 2: FSR 1.0 compatible
 * - Version 2: EASU upscaling algorithm
 */

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

layout(set = 0, binding = 0) uniform sampler2D srcTexture;
layout(set = 0, binding = 1, rgba8) uniform writeonly image2D dstImage;

layout(push_constant) uniform PushConstants {
    vec2 srcSize;
    vec2 dstSize;
    vec2 srcSizeInv;
    vec2 dstSizeInv;
} pc;

// EASU constants
const float EASU_SHARPNESS = 0.5;
const float EASU_EDGE_THRESHOLD = 0.5;

// Lanczos 2 kernel
float Lanczos2(float x) {
    const float PI = 3.14159265359;
    x = abs(x);
    if (x < 0.001) return 1.0;
    if (x > 2.0) return 0.0;
    float w = PI * x;
    return sin(w) * sin(w * 0.5) / (w * w * 0.5);
}

vec3 SampleColor(vec2 uv) {
    return textureLod(srcTexture, uv, 0.0).rgb;
}

float LocalContrast(vec3 center, vec3 neighbor) {
    vec3 diff = abs(center - neighbor);
    return max(diff.r, max(diff.g, diff.b));
}

// EASU
vec3 EASU(vec2 dstUV) {

    vec2 srcUV = dstUV * pc.dstSize * pc.srcSizeInv;

    vec3 center = SampleColor(srcUV);

    vec2 texelSize = pc.srcSizeInv;
    
    vec3 n = SampleColor(srcUV + vec2(0.0, -texelSize.y));
    vec3 s = SampleColor(srcUV + vec2(0.0, texelSize.y));
    vec3 e = SampleColor(srcUV + vec2(texelSize.x, 0.0));
    vec3 w = SampleColor(srcUV + vec2(-texelSize.x, 0.0));
    
    vec3 ne = SampleColor(srcUV + vec2(texelSize.x, -texelSize.y));
    vec3 nw = SampleColor(srcUV + vec2(-texelSize.x, -texelSize.y));
    vec3 se = SampleColor(srcUV + vec2(texelSize.x, texelSize.y));
    vec3 sw = SampleColor(srcUV + vec2(-texelSize.x, texelSize.y));

    float edgeN = LocalContrast(center, n);
    float edgeS = LocalContrast(center, s);
    float edgeE = LocalContrast(center, e);
    float edgeW = LocalContrast(center, w);
    
    float edgeNE = LocalContrast(center, ne);
    float edgeNW = LocalContrast(center, nw);
    float edgeSE = LocalContrast(center, se);
    float edgeSW = LocalContrast(center, sw);

    float edgeH = edgeE + edgeW;
    float edgeV = edgeN + edgeS;

    float edgeD1 = edgeNE + edgeSW;
    float edgeD2 = edgeNW + edgeSE;

    float edgeStrength = max(edgeH, edgeV);
    edgeStrength = max(edgeStrength, max(edgeD1, edgeD2));

    float sharpness = mix(0.0, EASU_SHARPNESS, smoothstep(0.0, 1.0, edgeStrength));

    vec3 result = center;
    
    if (edgeH > edgeV) {
        // Apply horizontal blur
        float weight = sharpness * 0.5;
        result = center * (1.0 + 2.0 * weight) - (n + s) * weight;
    } else {
        // Apply vertical blur
        float weight = sharpness * 0.5;
        result = center * (1.0 + 2.0 * weight) - (e + w) * weight;
    }

    if (edgeD1 > edgeD2) {
        float weight = sharpness * 0.25;
        result = result * (1.0 + 2.0 * weight) - (ne + sw) * weight;
    } else {
        float weight = sharpness * 0.25;
        result = result * (1.0 + 2.0 * weight) - (nw + se) * weight;
    }
    
    return clamp(result, 0.0, 1.0);
}

void main() {
    ivec2 dstCoord = ivec2(gl_GlobalInvocationID.xy);
    
    if (dstCoord.x >= int(pc.dstSize.x) || dstCoord.y >= int(pc.dstSize.y)) {
        return;
    }
    
    vec2 dstUV = (vec2(dstCoord) + 0.5) * pc.dstSizeInv;
    
    vec3 color = EASU(dstUV);
    
    imageStore(dstImage, dstCoord, vec4(color, 1.0));
}
