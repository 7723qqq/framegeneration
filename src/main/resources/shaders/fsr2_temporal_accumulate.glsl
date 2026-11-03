#version 450

layout(local_size_x = 16, local_size_y = 16) in;

layout(binding = 0, rgba16f) uniform readonly image2D currentColor;
layout(binding = 1, rgba16f) uniform readonly image2D historyColor;
layout(binding = 2, rg16f) uniform readonly image2D motionVectors;
layout(binding = 3, r32f) uniform readonly image2D depthBuffer;
layout(binding = 4, r8) uniform readonly image2D reactiveMask;

layout(binding = 5, rgba16f) uniform writeonly image2D outputColor;
layout(binding = 6, rgba16f) uniform writeonly image2D newHistory;

layout(push_constant) uniform PushConstants {
    vec2 renderSize;
    vec2 displaySize;
    float frameTimeDelta;
    float resetHistory;
    float exposure;
    float minLuminance;
    float maxLuminance;
} pc;

float getLuminance(vec3 color) {
    return dot(color, vec3(0.299, 0.587, 0.114));
}

vec3 linearToYCoCg(vec3 linear) {
    float Y = dot(linear, vec3(0.25, 0.5, 0.25));
    float Co = dot(linear, vec3(0.5, 0.0, -0.5));
    float Cg = dot(linear, vec3(-0.25, 0.5, -0.25));
    return vec3(Y, Co, Cg);
}

vec3 YCoCgToLinear(vec3 ycocg) {
    float Y = ycocg.x;
    float Co = ycocg.y;
    float Cg = ycocg.z;
    float r = Y + Co - Cg;
    float g = Y + Cg;
    float b = Y - Co - Cg;
    return vec3(r, g, b);
}

vec4 sampleBilinearHistory(vec2 uv) {
    vec2 coord = uv * pc.renderSize - 0.5;
    ivec2 i = ivec2(floor(coord));
    vec2 f = fract(coord);
    
    vec4 s00 = imageLoad(historyColor, clamp(i + ivec2(0, 0), ivec2(0), ivec2(pc.renderSize) - 1));
    vec4 s10 = imageLoad(historyColor, clamp(i + ivec2(1, 0), ivec2(0), ivec2(pc.renderSize) - 1));
    vec4 s01 = imageLoad(historyColor, clamp(i + ivec2(0, 1), ivec2(0), ivec2(pc.renderSize) - 1));
    vec4 s11 = imageLoad(historyColor, clamp(i + ivec2(1, 1), ivec2(0), ivec2(pc.renderSize) - 1));
    
    vec4 s0 = mix(s00, s10, f.x);
    vec4 s1 = mix(s01, s11, f.x);
    return mix(s0, s1, f.y);
}

void computeColorClipBox(ivec2 coord, out vec3 boxMin, out vec3 boxMax) {
    vec3 colors[9];
    int idx = 0;
    
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            ivec2 sampleCoord = coord + ivec2(x, y);
            sampleCoord = clamp(sampleCoord, ivec2(0), ivec2(pc.renderSize) - 1);
            colors[idx++] = imageLoad(currentColor, sampleCoord).rgb;
        }
    }
    
    boxMin = colors[0];
    boxMax = colors[0];
    for (int i = 1; i < 9; i++) {
        boxMin = min(boxMin, colors[i]);
        boxMax = max(boxMax, colors[i]);
    }
    
    vec3 boxCenter = (boxMin + boxMax) * 0.5;
    vec3 boxExtent = (boxMax - boxMin) * 0.5;
    boxExtent *= 1.5;
    boxMin = boxCenter - boxExtent;
    boxMax = boxCenter + boxExtent;
}

vec3 clipHistory(vec3 history, vec3 boxMin, vec3 boxMax) {
    return clamp(history, boxMin, boxMax);
}

float computeHistoryValidity(ivec2 coord, vec2 motion) {
    if (length(motion) > 100.0) {
        return 0.0;
    }
    
    vec2 historyCoord = vec2(coord) - motion;
    
    if (historyCoord.x < 0.0 || historyCoord.x >= pc.renderSize.x ||
        historyCoord.y < 0.0 || historyCoord.y >= pc.renderSize.y) {
        return 0.0;
    }
    
    float currentDepth = imageLoad(depthBuffer, coord).r;
    ivec2 historyCoordI = ivec2(historyCoord);
    historyCoordI = clamp(historyCoordI, ivec2(0), ivec2(pc.renderSize) - 1);
    float historyDepth = imageLoad(depthBuffer, historyCoordI).r;
    
    float depthDiff = abs(currentDepth - historyDepth);
    if (depthDiff > 0.1) {
        return 0.0;
    }
    
    return 1.0;
}

vec4 temporalAccumulate(ivec2 coord) {
    vec4 current = imageLoad(currentColor, coord);
    
    vec2 motion = imageLoad(motionVectors, coord).xy;
    
    float historyValidity = computeHistoryValidity(coord, motion);
    
    if (historyValidity < 0.5 || pc.resetHistory > 0.5) {
        imageStore(newHistory, coord, current);
        return current;
    }
    
    vec2 historyCoord = vec2(coord) - motion;
    
    vec2 historyUV = (historyCoord + 0.5) / pc.renderSize;
    vec4 history = sampleBilinearHistory(historyUV);
    
    vec3 boxMin, boxMax;
    computeColorClipBox(coord, boxMin, boxMax);
    
    history.rgb = clipHistory(history.rgb, boxMin, boxMax);
    
    float reactive = imageLoad(reactiveMask, coord).r;
    
    float blendWeight = 0.9;
    
    blendWeight *= (1.0 - reactive * 0.5);
    
    float motionMag = length(motion);
    blendWeight *= exp(-motionMag * 0.01);
    
    vec4 result = mix(current, history, blendWeight);
    
    imageStore(newHistory, coord, result);
    
    return result;
}

vec3 toneMap(vec3 color) {
    color *= 0.6;
    float a = 2.51;
    float b = 0.03;
    float c = 2.43;
    float d = 0.59;
    float e = 0.14;
    return clamp((color * (a * color + b)) / (color * (c * color + d) + e), 0.0, 1.0);
}

void main() {
    ivec2 coord = ivec2(gl_GlobalInvocationID.xy);
    
    if (coord.x >= int(pc.renderSize.x) || coord.y >= int(pc.renderSize.y)) {
        return;
    }
    
    vec4 color = temporalAccumulate(coord);
    
    color.rgb = toneMap(color.rgb);
    
    imageStore(outputColor, coord, color);
}
