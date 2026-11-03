#version 450

layout(local_size_x = 16, local_size_y = 16) in;

layout(binding = 0, rgba16f) uniform readonly image2D currentColor;
layout(binding = 1, r32f) uniform readonly image2D currentDepth;
layout(binding = 2, rg16f) uniform readonly image2D motionVectors;
layout(binding = 3, rgba16f) uniform readonly image2D historyColor;
layout(binding = 4, r16f) uniform readonly image2D historyWeight;

layout(binding = 5, rgba16f) uniform writeonly image2D accumulatedColor;
layout(binding = 6, r16f) uniform writeonly image2D accumulatedWeight;

layout(push_constant) uniform PushConstants {
    vec2 renderSize;
    float frameTimeDelta;
    float motionVectorScale;
    float historyWeight;
    float depthThreshold;
} pc;

vec2 reproject(ivec2 coord, vec2 motion) {
    vec2 uv = (vec2(coord) + 0.5) / max(pc.renderSize, vec2(0.001));
    vec2 prevUV = uv - motion / max(pc.renderSize, vec2(0.001)) * pc.motionVectorScale;
    return prevUV * pc.renderSize - 0.5;
}

bool isDepthValid(float currentDepth, float historyDepth) {
    if (currentDepth >= 1.0 || historyDepth >= 1.0) {
        return false;
    }
    
    float depthDiff = abs(currentDepth - historyDepth);
    return depthDiff < pc.depthThreshold;
}

vec4 bilinearSampleHistoryColor(vec2 pos) {
    ivec2 baseCoord = ivec2(floor(pos));
    vec2 fracPart = fract(pos);
    
    baseCoord = clamp(baseCoord, ivec2(0), ivec2(pc.renderSize) - 1);
    
    vec4 c00 = imageLoad(historyColor, baseCoord);
    vec4 c10 = imageLoad(historyColor, clamp(baseCoord + ivec2(1, 0), ivec2(0), ivec2(pc.renderSize) - 1));
    vec4 c01 = imageLoad(historyColor, clamp(baseCoord + ivec2(0, 1), ivec2(0), ivec2(pc.renderSize) - 1));
    vec4 c11 = imageLoad(historyColor, clamp(baseCoord + ivec2(1, 1), ivec2(0), ivec2(pc.renderSize) - 1));
    
    vec4 c0 = mix(c00, c10, fracPart.x);
    vec4 c1 = mix(c01, c11, fracPart.x);
    
    return mix(c0, c1, fracPart.y);
}

float bilinearSampleHistoryWeight(vec2 pos) {
    ivec2 baseCoord = ivec2(floor(pos));
    vec2 fracPart = fract(pos);
    
    baseCoord = clamp(baseCoord, ivec2(0), ivec2(pc.renderSize) - 1);
    
    float c00 = imageLoad(historyWeight, baseCoord).r;
    float c10 = imageLoad(historyWeight, clamp(baseCoord + ivec2(1, 0), ivec2(0), ivec2(pc.renderSize) - 1)).r;
    float c01 = imageLoad(historyWeight, clamp(baseCoord + ivec2(0, 1), ivec2(0), ivec2(pc.renderSize) - 1)).r;
    float c11 = imageLoad(historyWeight, clamp(baseCoord + ivec2(1, 1), ivec2(0), ivec2(pc.renderSize) - 1)).r;
    
    float c0 = mix(c00, c10, fracPart.x);
    float c1 = mix(c01, c11, fracPart.x);
    
    return mix(c0, c1, fracPart.y);
}

float bilinearSampleHistoryDepth(vec2 pos) {
    ivec2 baseCoord = ivec2(floor(pos));
    vec2 fracPart = fract(pos);
    
    baseCoord = clamp(baseCoord, ivec2(0), ivec2(pc.renderSize) - 1);
    
    float c00 = imageLoad(currentDepth, baseCoord).r;
    float c10 = imageLoad(currentDepth, clamp(baseCoord + ivec2(1, 0), ivec2(0), ivec2(pc.renderSize) - 1)).r;
    float c01 = imageLoad(currentDepth, clamp(baseCoord + ivec2(0, 1), ivec2(0), ivec2(pc.renderSize) - 1)).r;
    float c11 = imageLoad(currentDepth, clamp(baseCoord + ivec2(1, 1), ivec2(0), ivec2(pc.renderSize) - 1)).r;
    
    float c0 = mix(c00, c10, fracPart.x);
    float c1 = mix(c01, c11, fracPart.x);
    
    return mix(c0, c1, fracPart.y);
}

void main() {
    ivec2 coord = ivec2(gl_GlobalInvocationID.xy);
    
    if (coord.x >= int(pc.renderSize.x) || coord.y >= int(pc.renderSize.y)) {
        return;
    }
    
    vec4 curColor = imageLoad(currentColor, coord);
    float curDepth = imageLoad(currentDepth, coord).r;
    vec2 motion = imageLoad(motionVectors, coord).xy;
    
    vec2 prevPos = reproject(coord, motion);
    
    if (prevPos.x < 0.0 || prevPos.x >= pc.renderSize.x ||
        prevPos.y < 0.0 || prevPos.y >= pc.renderSize.y) {
        imageStore(accumulatedColor, coord, curColor);
        imageStore(accumulatedWeight, coord, vec4(1.0, 0.0, 0.0, 1.0));
        return;
    }
    
    vec4 histColor = bilinearSampleHistoryColor(prevPos);
    float histWeight = bilinearSampleHistoryWeight(prevPos);
    float histDepth = bilinearSampleHistoryDepth(prevPos);
    
    if (!isDepthValid(curDepth, histDepth)) {
        imageStore(accumulatedColor, coord, curColor);
        imageStore(accumulatedWeight, coord, vec4(1.0, 0.0, 0.0, 1.0));
        return;
    }
    
    float newWeight = histWeight + pc.historyWeight;
    vec4 accumulated = (histColor * histWeight + curColor * pc.historyWeight) / max(newWeight, 0.0001);
    
    imageStore(accumulatedColor, coord, accumulated);
    imageStore(accumulatedWeight, coord, vec4(newWeight, 0.0, 0.0, 1.0));
}
