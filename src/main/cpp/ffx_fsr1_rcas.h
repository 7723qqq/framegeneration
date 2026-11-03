// FidelityFX FSR1 RCAS (Robust Contrast Adaptive Sharpening) GLSL header
// Compatible with FidelityFX SDK shader interface

#ifndef FFX_FSR1_RCAS_H
#define FFX_FSR1_RCAS_H

void FsrRcasF(
    out vec3 pix,
    vec4 rcasConfig,
    ivec2 ip
) {
    float sharpness = rcasConfig.x;

    vec2 pos = vec2(ip);
    vec2 invSize = 1.0 / vec2(textureSize(InputTex, 0));

    vec3 c = texelFetch(InputTex, ip, 0).rgb;
    vec3 l = texelFetch(InputTex, ip + ivec2(-1, 0), 0).rgb;
    vec3 r = texelFetch(InputTex, ip + ivec2( 1, 0), 0).rgb;
    vec3 u = texelFetch(InputTex, ip + ivec2(0, -1), 0).rgb;
    vec3 d = texelFetch(InputTex, ip + ivec2(0,  1), 0).rgb;

    // Local contrast
    float lC = dot(c, vec3(0.299, 0.587, 0.114));
    float lL = dot(l, vec3(0.299, 0.587, 0.114));
    float lR = dot(r, vec3(0.299, 0.587, 0.114));
    float lU = dot(u, vec3(0.299, 0.587, 0.114));
    float lD = dot(d, vec3(0.299, 0.587, 0.114));

    float minL = min(min(min(lL, lR), lU), lD);
    float maxL = max(max(max(lL, lR), lU), lD);
    float localContrast = maxL - minL;

    // Adaptive sharpening
    float adaptFactor = 1.0 / (1.0 + localContrast * 4.0);
    float weight = sharpness * 2.0 * adaptFactor;

    vec3 laplacian = (l + r + u + d) * 0.25 - c;
    vec3 sharpened = c + laplacian * weight;

    // Clamping
    vec3 minColor = min(min(min(l, r), u), d);
    vec3 maxColor = max(max(max(l, r), u), d);
    vec3 softMin = minColor - (maxColor - minColor) * 0.5;
    vec3 softMax = maxColor + (maxColor - minColor) * 0.5;

    pix = clamp(sharpened, softMin, softMax);
}

#endif