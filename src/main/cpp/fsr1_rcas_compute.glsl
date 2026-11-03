#version 450 core

/**
 * FSR 1.0 RCAS (Robust Contrast Adaptive Sharpening) Compute Shader
 * 
 * AMD FidelityFX FSR 1.0
 * 
 * Features:
 * - Version 2: RCAS algorithm
 * - Version 2: FSR 1.0 compatible
 */

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

layout(set = 0, binding = 0) uniform sampler2D srcTexture;
layout(set = 0, binding = 1, rgba8) uniform writeonly image2D dstImage;

layout(push_constant) uniform PushConstants {
    vec2 size;
    vec2 sizeInv;
    float sharpness;  // 0.0 - 1.0,  0.5
} pc;

// RCAS constants
const float RCAS_SHARPNESS_DEFAULT = 0.5;
const float RCAS_SHARPNESS_MIN = 0.0;
const float RCAS_SHARPNESS_MAX = 1.0;

vec3 SampleColor(vec2 uv) {
    return textureLod(srcTexture, uv, 0.0).rgb;
}

float Luminance(vec3 color) {
    return dot(color, vec3(0.299, 0.587, 0.114));
}

// RCAS
vec3 RCAS(vec2 uv) {
    vec2 texelSize = pc.sizeInv;

    vec3 c = SampleColor(uv);

    vec3 n = SampleColor(uv + vec2(0.0, -texelSize.y));
    vec3 s = SampleColor(uv + vec2(0.0, texelSize.y));
    vec3 e = SampleColor(uv + vec2(texelSize.x, 0.0));
    vec3 w = SampleColor(uv + vec2(-texelSize.x, 0.0));

    float lC = Luminance(c);
    float lN = Luminance(n);
    float lS = Luminance(s);
    float lE = Luminance(e);
    float lW = Luminance(w);

    float minL = min(lC, min(min(lN, lS), min(lE, lW)));
    float maxL = max(lC, max(max(lN, lS), max(lE, lW)));
    float contrast = maxL - minL;

    float sharpness = clamp(pc.sharpness, RCAS_SHARPNESS_MIN, RCAS_SHARPNESS_MAX);
    
    // Apply contrast-adaptive sharpening
    float adaptiveSharpness = sharpness * (1.0 - smoothstep(0.0, 0.5, contrast));

    vec3 laplacian = (n + s + e + w) * 0.25 - c;

    vec3 sharpened = c - laplacian * adaptiveSharpness * 2.0;

    return clamp(sharpened, 0.0, 1.0);
}

// Robust RCAS implementation
vec3 RCAS_Robust(vec2 uv) {
    vec2 texelSize = pc.sizeInv;
    
    // 3x3
    vec3 c = SampleColor(uv);
    vec3 n = SampleColor(uv + vec2(0.0, -texelSize.y));
    vec3 s = SampleColor(uv + vec2(0.0, texelSize.y));
    vec3 e = SampleColor(uv + vec2(texelSize.x, 0.0));
    vec3 w = SampleColor(uv + vec2(-texelSize.x, 0.0));
    vec3 ne = SampleColor(uv + vec2(texelSize.x, -texelSize.y));
    vec3 nw = SampleColor(uv + vec2(-texelSize.x, -texelSize.y));
    vec3 se = SampleColor(uv + vec2(texelSize.x, texelSize.y));
    vec3 sw = SampleColor(uv + vec2(-texelSize.x, texelSize.y));

    float gn = length(c - n);
    float gs = length(c - s);
    float ge = length(c - e);
    float gw = length(c - w);
    float gne = length(c - ne);
    float gnw = length(c - nw);
    float gse = length(c - se);
    float gsw = length(c - sw);

    float minGrad = min(min(gn, gs), min(ge, gw));
    minGrad = min(minGrad, min(min(gne, gnw), min(gse, gsw)));

    float sharpness = clamp(pc.sharpness, 0.0, 1.0);
    float sharpenStrength = sharpness * 0.5;
    
    // Reduce sharpening in flat areas
    if (minGrad < 0.01) {
        sharpenStrength *= 0.5;
    }

    vec3 avg = (n + s + e + w) * 0.25;
    avg += (ne + nw + se + sw) * 0.125;
    avg /= 1.5;

    vec3 detail = c - avg;
    vec3 sharpened = c + detail * sharpenStrength;

    vec3 minColor = min(c, min(min(n, s), min(e, w)));
    vec3 maxColor = max(c, max(max(n, s), max(e, w)));
    
    float overshoot = 0.1;
    sharpened = clamp(sharpened, minColor - overshoot, maxColor + overshoot);
    
    return clamp(sharpened, 0.0, 1.0);
}

void main() {
    ivec2 coord = ivec2(gl_GlobalInvocationID.xy);
    
    if (coord.x >= int(pc.size.x) || coord.y >= int(pc.size.y)) {
        return;
    }
    
    vec2 uv = (vec2(coord) + 0.5) * pc.sizeInv;

    vec3 color = RCAS_Robust(uv);
    
    imageStore(dstImage, coord, vec4(color, 1.0));
}
