#version 450

layout(local_size_x = 16, local_size_y = 16) in;

layout(binding = 0, rgba16f) uniform readonly image2D previousFrame;
layout(binding = 1, rgba16f) uniform readonly image2D currentFrame;
layout(binding = 2, rg16f) uniform readonly image2D motionVectors;
layout(binding = 3, r16f) uniform readonly image2D confidence;
layout(binding = 4, r32f) uniform readonly image2D depthBuffer;

layout(binding = 5, rgba16f) uniform writeonly image2D generatedFrame;

layout(push_constant) uniform PushConstants {
    vec2 renderSize;
    float t;
    float motionVectorScale;
    float edgeThreshold;
} pc;

bool isValidCoord(ivec2 coord) {
    return coord.x >= 0 && coord.x < int(max(pc.renderSize.x, 1.0)) &&
           coord.y >= 0 && coord.y < int(max(pc.renderSize.y, 1.0));
}

bool isValidCoordVec2(vec2 coord) {
    return coord.x >= 0.0 && coord.x < max(pc.renderSize.x, 1.0) &&
           coord.y >= 0.0 && coord.y < max(pc.renderSize.y, 1.0);
}

float detectOcclusion(ivec2 coord, vec2 motion) {
    ivec2 prevCoord = ivec2(coord) - ivec2(motion);
    
    if (!isValidCoord(prevCoord)) {
        return 0.0;
    }
    
    float currentDepth = imageLoad(depthBuffer, coord).r;
    float prevDepth = imageLoad(depthBuffer, prevCoord).r;
    
    float depthDiff = abs(currentDepth - prevDepth);
    
    if (depthDiff > 0.1) {
        return 0.0;
    }
    
    return 1.0;
}

vec4 bilinearSamplePrevious(vec2 pos) {
    ivec2 baseCoord = ivec2(floor(pos));
    vec2 fracPart = fract(pos);
    
    baseCoord = clamp(baseCoord, ivec2(0), ivec2(pc.renderSize) - 1);
    
    vec4 c00 = imageLoad(previousFrame, baseCoord);
    vec4 c10 = imageLoad(previousFrame, clamp(baseCoord + ivec2(1, 0), ivec2(0), ivec2(pc.renderSize) - 1));
    vec4 c01 = imageLoad(previousFrame, clamp(baseCoord + ivec2(0, 1), ivec2(0), ivec2(pc.renderSize) - 1));
    vec4 c11 = imageLoad(previousFrame, clamp(baseCoord + ivec2(1, 1), ivec2(0), ivec2(pc.renderSize) - 1));
    
    vec4 c0 = mix(c00, c10, fracPart.x);
    vec4 c1 = mix(c01, c11, fracPart.x);
    
    return mix(c0, c1, fracPart.y);
}

vec4 bilinearSampleCurrent(vec2 pos) {
    ivec2 baseCoord = ivec2(floor(pos));
    vec2 fracPart = fract(pos);
    
    baseCoord = clamp(baseCoord, ivec2(0), ivec2(pc.renderSize) - 1);
    
    vec4 c00 = imageLoad(currentFrame, baseCoord);
    vec4 c10 = imageLoad(currentFrame, clamp(baseCoord + ivec2(1, 0), ivec2(0), ivec2(pc.renderSize) - 1));
    vec4 c01 = imageLoad(currentFrame, clamp(baseCoord + ivec2(0, 1), ivec2(0), ivec2(pc.renderSize) - 1));
    vec4 c11 = imageLoad(currentFrame, clamp(baseCoord + ivec2(1, 1), ivec2(0), ivec2(pc.renderSize) - 1));
    
    vec4 c0 = mix(c00, c10, fracPart.x);
    vec4 c1 = mix(c01, c11, fracPart.x);
    
    return mix(c0, c1, fracPart.y);
}

vec4 interpolateFrame(ivec2 coord, vec2 motion) {
    vec2 prevPos = vec2(coord) - motion * pc.t;
    vec2 nextPos = vec2(coord) + motion * (1.0 - pc.t);
    
    if (!isValidCoordVec2(prevPos) || !isValidCoordVec2(nextPos)) {
        return imageLoad(currentFrame, coord);
    }
    
    vec4 prevColor = bilinearSamplePrevious(prevPos);
    vec4 nextColor = bilinearSampleCurrent(nextPos);
    
    float motionLength = length(motion);
    float motionWeight = smoothstep(0.0, 50.0, motionLength);
    
    return mix(prevColor, nextColor, pc.t * (1.0 - motionWeight * 0.3));
}

float computeEdgeWeight(ivec2 coord) {
    vec4 center = imageLoad(currentFrame, coord);
    
    float edgeX = 0.0;
    float edgeY = 0.0;
    
    if (isValidCoord(coord + ivec2(1, 0))) {
        vec4 right = imageLoad(currentFrame, coord + ivec2(1, 0));
        edgeX = length(right.rgb - center.rgb);
    }
    
    if (isValidCoord(coord + ivec2(0, 1))) {
        vec4 up = imageLoad(currentFrame, coord + ivec2(0, 1));
        edgeY = length(up.rgb - center.rgb);
    }
    
    float edgeStrength = max(edgeX, edgeY);
    
    return smoothstep(pc.edgeThreshold, pc.edgeThreshold * 2.0, edgeStrength);
}

void main() {
    ivec2 coord = ivec2(gl_GlobalInvocationID.xy);
    
    if (coord.x >= int(pc.renderSize.x) || coord.y >= int(pc.renderSize.y)) {
        return;
    }
    
    vec4 motionData = imageLoad(motionVectors, coord);
    vec2 motion = motionData.xy * pc.motionVectorScale;
    
    float conf = imageLoad(confidence, coord).r;
    
    float occlusion = detectOcclusion(coord, motion);
    
    float edgeWeight = computeEdgeWeight(coord);
    
    vec4 interpolatedColor = interpolateFrame(coord, motion);
    
    float blendWeight = conf * occlusion * (1.0 - edgeWeight * 0.5);
    
    vec4 currentColor = imageLoad(currentFrame, coord);
    vec4 finalColor = mix(currentColor, interpolatedColor, blendWeight);
    
    imageStore(generatedFrame, coord, finalColor);
    memoryBarrierImage();
}
