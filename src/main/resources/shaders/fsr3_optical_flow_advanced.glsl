#version 450

layout(local_size_x = 16, local_size_y = 16) in;

layout(binding = 0, rgba16f) uniform readonly image2D currentFrame;
layout(binding = 1, rgba16f) uniform readonly image2D previousFrame;
layout(binding = 2, rg16f) uniform readonly image2D motionVectors;
layout(binding = 3, r32f) uniform readonly image2D depthBuffer;
layout(binding = 4, r8) uniform readonly image2D reactiveMask;

layout(binding = 5, rgba16f) uniform writeonly image2D opticalFlow;
layout(binding = 6, rgba16f) uniform writeonly image2D interpolatedFrame;

layout(push_constant) uniform PushConstants {
    vec2 renderSize;
    float interpolationFactor;
    float motionScale;
    float depthScale;
    uint frameIndex;
} pc;

float getLuminance(vec3 color) {
    return dot(color, vec3(0.299, 0.587, 0.114));
}

vec4 sampleBilinearCurrent(vec2 uv) {
    vec2 coord = uv * pc.renderSize - 0.5;
    ivec2 i = ivec2(floor(coord));
    vec2 f = fract(coord);
    
    vec4 s00 = imageLoad(currentFrame, clamp(i + ivec2(0, 0), ivec2(0), ivec2(pc.renderSize) - 1));
    vec4 s10 = imageLoad(currentFrame, clamp(i + ivec2(1, 0), ivec2(0), ivec2(pc.renderSize) - 1));
    vec4 s01 = imageLoad(currentFrame, clamp(i + ivec2(0, 1), ivec2(0), ivec2(pc.renderSize) - 1));
    vec4 s11 = imageLoad(currentFrame, clamp(i + ivec2(1, 1), ivec2(0), ivec2(pc.renderSize) - 1));
    
    vec4 s0 = mix(s00, s10, f.x);
    vec4 s1 = mix(s01, s11, f.x);
    return mix(s0, s1, f.y);
}

vec4 sampleBilinearPrevious(vec2 uv) {
    vec2 coord = uv * pc.renderSize - 0.5;
    ivec2 i = ivec2(floor(coord));
    vec2 f = fract(coord);
    
    vec4 s00 = imageLoad(previousFrame, clamp(i + ivec2(0, 0), ivec2(0), ivec2(pc.renderSize) - 1));
    vec4 s10 = imageLoad(previousFrame, clamp(i + ivec2(1, 0), ivec2(0), ivec2(pc.renderSize) - 1));
    vec4 s01 = imageLoad(previousFrame, clamp(i + ivec2(0, 1), ivec2(0), ivec2(pc.renderSize) - 1));
    vec4 s11 = imageLoad(previousFrame, clamp(i + ivec2(1, 1), ivec2(0), ivec2(pc.renderSize) - 1));
    
    vec4 s0 = mix(s00, s10, f.x);
    vec4 s1 = mix(s01, s11, f.x);
    return mix(s0, s1, f.y);
}

vec2 computeGradientCurrent(ivec2 coord) {
    float center = getLuminance(imageLoad(currentFrame, coord).rgb);
    
    float left = (coord.x > 0) ? 
        getLuminance(imageLoad(currentFrame, coord + ivec2(-1, 0)).rgb) : center;
    float right = (coord.x < int(pc.renderSize.x) - 1) ? 
        getLuminance(imageLoad(currentFrame, coord + ivec2(1, 0)).rgb) : center;
    float up = (coord.y > 0) ? 
        getLuminance(imageLoad(currentFrame, coord + ivec2(0, -1)).rgb) : center;
    float down = (coord.y < int(pc.renderSize.y) - 1) ? 
        getLuminance(imageLoad(currentFrame, coord + ivec2(0, 1)).rgb) : center;
    
    vec2 gradient;
    gradient.x = (right - left) * 0.5;
    gradient.y = (down - up) * 0.5;
    
    return gradient;
}

vec2 refineOpticalFlowLK(ivec2 coord, vec2 initialFlow) {
    vec2 gradI = computeGradientCurrent(coord);
    
    float Ixx = 0.0, Iyy = 0.0, Ixy = 0.0;
    float Ixt = 0.0, Iyt = 0.0;
    
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            ivec2 sampleCoord = coord + ivec2(x, y);
            sampleCoord = clamp(sampleCoord, ivec2(0), ivec2(pc.renderSize) - 1);
            
            vec3 current = imageLoad(currentFrame, sampleCoord).rgb;
            vec2 flowCoord = vec2(sampleCoord) - initialFlow;
            vec4 prevSample = sampleBilinearPrevious((flowCoord + 0.5) / max(pc.renderSize, vec2(0.001)));
            vec3 previous = prevSample.rgb;
            
            float I1 = getLuminance(current);
            float I2 = getLuminance(previous);
            
            float Ix = gradI.x;
            float Iy = gradI.y;
            float It_local = I2 - I1;
            
            Ixx += Ix * Ix;
            Iyy += Iy * Iy;
            Ixy += Ix * Iy;
            Ixt += Ix * It_local;
            Iyt += Iy * It_local;
        }
    }
    
    float det = Ixx * Iyy - Ixy * Ixy;
    if (abs(det) < 1e-6) {
        return initialFlow;
    }
    
    vec2 deltaFlow;
    deltaFlow.x = (Iyy * (-Ixt) - Ixy * (-Iyt)) / det;
    deltaFlow.y = (Ixx * (-Iyt) - Ixy * (-Ixt)) / det;
    
    return initialFlow + deltaFlow;
}

vec2 blockMatchingFlow(ivec2 coord) {
    vec3 currentBlock[9];
    int idx = 0;
    
    for (int y = -1; y <= 1; y++) {
        for (int x = -1; x <= 1; x++) {
            ivec2 sampleCoord = coord + ivec2(x, y);
            sampleCoord = clamp(sampleCoord, ivec2(0), ivec2(pc.renderSize) - 1);
            currentBlock[idx++] = imageLoad(currentFrame, sampleCoord).rgb;
        }
    }
    
    const int searchRadius = 4;
    float bestSAD = 1e10;
    vec2 bestFlow = vec2(0.0);
    
    vec2 initialFlow = imageLoad(motionVectors, coord).xy;
    
    for (int y = -searchRadius; y <= searchRadius; y++) {
        for (int x = -searchRadius; x <= searchRadius; x++) {
            vec2 candidateFlow = initialFlow + vec2(float(x), float(y));
            
            float sad = 0.0;
            for (int i = 0; i < 9; i++) {
                int bx = (i % 3) - 1;
                int by = (i / 3) - 1;
                
                ivec2 prevCoord = coord + ivec2(bx, by) - ivec2(candidateFlow);
                prevCoord = clamp(prevCoord, ivec2(0), ivec2(pc.renderSize) - 1);
                
                vec3 prevColor = imageLoad(previousFrame, prevCoord).rgb;
                sad += length(currentBlock[i] - prevColor);
            }
            
            if (sad < bestSAD) {
                bestSAD = sad;
                bestFlow = candidateFlow;
            }
        }
    }
    
    return bestFlow;
}

vec2 depthAwareFlowRefinement(ivec2 coord, vec2 flow) {
    float currentDepth = imageLoad(depthBuffer, coord).r;
    
    float depthFactor = 1.0 / (1.0 + currentDepth * pc.depthScale);
    flow *= depthFactor;
    
    return flow;
}

float computeFlowConfidence(ivec2 coord, vec2 flow) {
    float motionMag = length(flow);
    if (motionMag > 100.0) {
        return 0.0;
    }
    
    float reactive = imageLoad(reactiveMask, coord).r;
    
    return 1.0 - reactive * 0.5;
}

vec4 interpolateFrame(ivec2 coord, vec2 flow, float confidence) {
    float t = pc.interpolationFactor;
    
    vec2 forwardCoord = vec2(coord) + flow * t;
    vec2 backwardCoord = vec2(coord) - flow * (1.0 - t);
    
    forwardCoord = clamp(forwardCoord, vec2(0.0), pc.renderSize - 1.0);
    backwardCoord = clamp(backwardCoord, vec2(0.0), pc.renderSize - 1.0);
    
    vec4 current = sampleBilinearCurrent((forwardCoord + 0.5) / max(pc.renderSize, vec2(0.001)));
    vec4 previous = sampleBilinearPrevious((backwardCoord + 0.5) / max(pc.renderSize, vec2(0.001)));
    
    float blendWeight = mix(0.5, t, confidence);
    vec4 result = mix(previous, current, blendWeight);
    
    float currentDepth = imageLoad(depthBuffer, ivec2(forwardCoord)).r;
    float prevDepth = imageLoad(depthBuffer, ivec2(backwardCoord)).r;
    
    if (abs(currentDepth - prevDepth) > 0.1) {
        result = mix(result, current, 0.7);
    }
    
    return result;
}

vec4 temporalConsistencyCheck(ivec2 coord, vec4 interpolated) {
    vec4 current = imageLoad(currentFrame, coord);
    vec4 previous = imageLoad(previousFrame, coord);
    
    float currentDiff = length(interpolated.rgb - current.rgb);
    float previousDiff = length(interpolated.rgb - previous.rgb);
    
    if (currentDiff > 0.3 && previousDiff > 0.3) {
        if (currentDiff < previousDiff) {
            interpolated = mix(interpolated, current, 0.5);
        } else {
            interpolated = mix(interpolated, previous, 0.5);
        }
    }
    
    return interpolated;
}

void main() {
    ivec2 coord = ivec2(gl_GlobalInvocationID.xy);
    
    if (coord.x >= int(pc.renderSize.x) || coord.y >= int(pc.renderSize.y)) {
        return;
    }
    
    vec2 flow = blockMatchingFlow(coord);
    
    flow = refineOpticalFlowLK(coord, flow);
    
    flow = depthAwareFlowRefinement(coord, flow);
    
    float confidence = computeFlowConfidence(coord, flow);
    
    imageStore(opticalFlow, coord, vec4(flow, confidence, 0.0));
    
    memoryBarrierImage();
    
    vec4 interpolated = interpolateFrame(coord, flow, confidence);
    
    interpolated = temporalConsistencyCheck(coord, interpolated);
    
    imageStore(interpolatedFrame, coord, interpolated);
}
