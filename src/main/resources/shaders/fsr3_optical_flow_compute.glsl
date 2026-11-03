#version 450

layout(local_size_x = 16, local_size_y = 16) in;

layout(binding = 0, rgba16f) uniform readonly image2D previousFrame;
layout(binding = 1, rgba16f) uniform readonly image2D currentFrame;
layout(binding = 2, r32f) uniform readonly image2D depthBuffer;

layout(binding = 3, rg16f) uniform writeonly image2D motionVectors;
layout(binding = 4, r16f) uniform writeonly image2D confidence;

layout(push_constant) uniform PushConstants {
    vec2 renderSize;
    float frameTimeDelta;
    float motionVectorScale;
    float maxMotion;
    float confidenceThreshold;
} pc;

vec2 computeOpticalFlow(ivec2 coord) {
    vec4 I00 = imageLoad(currentFrame, coord);
    vec4 I10 = imageLoad(currentFrame, clamp(coord + ivec2(1, 0), ivec2(0), ivec2(pc.renderSize) - 1));
    vec4 I_10 = imageLoad(currentFrame, clamp(coord + ivec2(-1, 0), ivec2(0), ivec2(pc.renderSize) - 1));
    vec4 I01 = imageLoad(currentFrame, clamp(coord + ivec2(0, 1), ivec2(0), ivec2(pc.renderSize) - 1));
    vec4 I0_1 = imageLoad(currentFrame, clamp(coord + ivec2(0, -1), ivec2(0), ivec2(pc.renderSize) - 1));
    
    vec4 prevI00 = imageLoad(previousFrame, coord);
    
    float Ix = (I10.r - I_10.r) * 0.5;
    float Iy = (I01.r - I0_1.r) * 0.5;
    
    float It = I00.r - prevI00.r;
    
    float A00 = Ix * Ix;
    float A01 = Ix * Iy;
    float A11 = Iy * Iy;
    
    float epsilon = 0.001;
    A00 += epsilon;
    A11 += epsilon;
    
    float det = A00 * A11 - A01 * A01;
    if (abs(det) < 1e-8) {
        return vec2(0.0);
    }
    
    float invDet = 1.0 / det;
    float vx = (A11 * (-Ix * It) - A01 * (-Iy * It)) * invDet;
    float vy = (-A01 * (-Ix * It) + A00 * (-Iy * It)) * invDet;
    
    return vec2(vx, vy);
}

float computeConfidence(ivec2 coord, vec2 motion) {
    float depth = imageLoad(depthBuffer, coord).r;
    if (depth >= 1.0 || depth <= 0.0) {
        return 0.0;
    }
    
    float motionMagnitude = length(motion);
    if (motionMagnitude > pc.maxMotion) {
        return 0.0;
    }
    
    vec4 I00 = imageLoad(currentFrame, coord);
    vec4 I10 = imageLoad(currentFrame, clamp(coord + ivec2(1, 0), ivec2(0), ivec2(pc.renderSize) - 1));
    vec4 I01 = imageLoad(currentFrame, clamp(coord + ivec2(0, 1), ivec2(0), ivec2(pc.renderSize) - 1));
    
    float gradientX = abs(I10.r - I00.r);
    float gradientY = abs(I01.r - I00.r);
    float gradient = gradientX + gradientY;
    
    if (gradient < pc.confidenceThreshold) {
        return 0.1;
    }
    
    float conf = 1.0 - (motionMagnitude / max(pc.maxMotion, 0.0001));
    conf *= smoothstep(0.0, 0.5, gradient);
    
    return clamp(conf, 0.0, 1.0);
}

void main() {
    ivec2 coord = ivec2(gl_GlobalInvocationID.xy);
    
    if (coord.x >= int(pc.renderSize.x) || coord.y >= int(pc.renderSize.y)) {
        return;
    }
    
    vec2 motion = computeOpticalFlow(coord);
    
    motion *= pc.motionVectorScale;
    
    float motionMagnitude = length(motion);
    if (motionMagnitude > pc.maxMotion) {
        motion = normalize(motion) * pc.maxMotion;
    }
    
    float conf = computeConfidence(coord, motion);
    
    imageStore(motionVectors, coord, vec4(motion, 0.0, 1.0));
    imageStore(confidence, coord, vec4(conf, 0.0, 0.0, 1.0));
}
