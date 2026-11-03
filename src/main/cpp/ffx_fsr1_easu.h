// FidelityFX FSR1 EASU (Edge Adaptive Spatial Upsampling) GLSL header
// Compatible with FidelityFX SDK shader interface

#ifndef FFX_FSR1_EASU_H
#define FFX_FSR1_EASU_H

// EASU constants layout (set by host)
// Con0-Con3 are passed as uniforms

void FsrEasuF(
    out vec3 pix,
    ivec2 ip,
    vec4 con0,
    vec4 con1,
    vec4 con2,
    vec4 con3
) {
    vec2 pos = vec2(ip);
    vec2 srcCoord = pos * con0.zw;
    vec2 pixel = srcCoord + 0.5;
    vec2 invSize = con0.xy;

    // 3x3 bilinear fetch with edge-adaptive weighting
    vec3 c0 = textureLod(InputTex, (pixel + vec2(-1.0, -1.0) * invSize) * invSize, 0).rgb;
    vec3 c1 = textureLod(InputTex, (pixel + vec2( 0.0, -1.0) * invSize) * invSize, 0).rgb;
    vec3 c2 = textureLod(InputTex, (pixel + vec2( 1.0, -1.0) * invSize) * invSize, 0).rgb;
    vec3 c3 = textureLod(InputTex, (pixel + vec2(-1.0,  0.0) * invSize) * invSize, 0).rgb;
    vec3 c4 = textureLod(InputTex, (pixel + vec2( 0.0,  0.0) * invSize) * invSize, 0).rgb;
    vec3 c5 = textureLod(InputTex, (pixel + vec2( 1.0,  0.0) * invSize) * invSize, 0).rgb;
    vec3 c6 = textureLod(InputTex, (pixel + vec2(-1.0,  1.0) * invSize) * invSize, 0).rgb;
    vec3 c7 = textureLod(InputTex, (pixel + vec2( 0.0,  1.0) * invSize) * invSize, 0).rgb;
    vec3 c8 = textureLod(InputTex, (pixel + vec2( 1.0,  1.0) * invSize) * invSize, 0).rgb;

    // Luma-based edge detection
    float l0 = dot(c0, vec3(0.299, 0.587, 0.114));
    float l1 = dot(c1, vec3(0.299, 0.587, 0.114));
    float l2 = dot(c2, vec3(0.299, 0.587, 0.114));
    float l3 = dot(c3, vec3(0.299, 0.587, 0.114));
    float l4 = dot(c4, vec3(0.299, 0.587, 0.114));
    float l5 = dot(c5, vec3(0.299, 0.587, 0.114));
    float l6 = dot(c6, vec3(0.299, 0.587, 0.114));
    float l7 = dot(c7, vec3(0.299, 0.587, 0.114));
    float l8 = dot(c8, vec3(0.299, 0.587, 0.114));

    // Gradient weights
    float g0 = abs(l0 - l8);
    float g1 = abs(l1 - l7);
    float g2 = abs(l2 - l6);
    float g3 = abs(l3 - l5);

    float w0 = 1.0 / (1.0 + g0 * 16.0);
    float w1 = 1.0 / (1.0 + g1 * 16.0);
    float w2 = 1.0 / (1.0 + g2 * 16.0);
    float w3 = 1.0 / (1.0 + g3 * 16.0);

    float wSum = w0 + w1 + w2 + w3 + 0.0001;

    pix = (c0 * w0 + c1 * w1 + c2 * w2 + c3 * w3 + c4 * 0.1) / (wSum + 0.1);
}

#endif