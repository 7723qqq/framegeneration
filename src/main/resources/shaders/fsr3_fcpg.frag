#version 450

/**
 * FSR3 
 * 
 * ，：
 * 1. 
 * 2. 
 * 3. 
 * 4. 
 */

layout(location = 0) in vec2 inTexCoord;

layout(binding = 0) uniform sampler2D u_currentFrame;
layout(binding = 1) uniform sampler2D u_previousFrame;
layout(binding = 2) uniform sampler2D u_motionVectors;
layout(binding = 3) uniform sampler2D u_currentDepth;
layout(binding = 4) uniform sampler2D u_previousDepth;
layout(binding = 5) uniform sampler2D u_reactiveMask;

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants {
    float interpolationFactor;  //  (0.0 = , 1.0 = )
    float deltaTime;            // 
    vec2 renderSize;            // 
    vec2 invRenderSize;         // 
    float motionScale;          // 
} constants;

#define PI 3.14159265359

/**
 * 
 */
float computeDepthWeight(float currentDepth, float previousDepth) {
    float depthDiff = abs(currentDepth - previousDepth);
    float threshold = 0.01;
    return 1.0 - smoothstep(0.0, threshold, depthDiff);
}

/**
 * 
 */
float computeMotionLength(vec2 motion) {
    return length(motion * constants.renderSize);
}

/**
 * 
 */
float detectDisocclusion(vec2 uv, vec2 motion, float currentDepth) {

    vec2 prevUV = uv - motion * constants.deltaTime;

    if (prevUV.x < 0.0 || prevUV.x > 1.0 || prevUV.y < 0.0 || prevUV.y > 1.0) {
        return 1.0;
    }
    
    float prevDepth = texture(u_previousDepth, prevUV).r;

    float depthDiff = abs(currentDepth - prevDepth);
    float occlusionWeight = smoothstep(0.005, 0.05, depthDiff);
    
    return occlusionWeight;
}

/**
 * 
 */
float computeEdgeWeight(vec2 uv) {
    vec2 texelSize = constants.invRenderSize;

    float center = texture(u_currentDepth, uv).r;
    float left = texture(u_currentDepth, uv - vec2(texelSize.x, 0.0)).r;
    float right = texture(u_currentDepth, uv + vec2(texelSize.x, 0.0)).r;
    float top = texture(u_currentDepth, uv - vec2(0.0, texelSize.y)).r;
    float bottom = texture(u_currentDepth, uv + vec2(0.0, texelSize.y)).r;

    float gradX = abs(left - center) + abs(right - center);
    float gradY = abs(top - center) + abs(bottom - center);
    float grad = max(gradX, gradY);

    return 1.0 - smoothstep(0.001, 0.02, grad);
}

/**
 * （）
 */
vec4 sampleWithMotionCompensation(sampler2D tex, vec2 uv, vec2 motion, float factor) {
    vec2 offsetUV = uv - motion * factor * constants.deltaTime;

    if (offsetUV.x < 0.0 || offsetUV.x > 1.0 || offsetUV.y < 0.0 || offsetUV.y > 1.0) {
        return texture(tex, uv);
    }
    
    return texture(tex, offsetUV);
}

/**
 * 
 */
void bidirectionalSample(
    vec2 uv,
    vec2 motion,
    out vec4 currentColor,
    out vec4 previousColor,
    out float weight
) {
    float factor = constants.interpolationFactor;
    
    // （）
    vec2 forwardUV = uv - motion * (1.0 - factor) * constants.deltaTime;
    
    // （）
    vec2 backwardUV = uv + motion * factor * constants.deltaTime;

    bool forwardValid = forwardUV.x >= 0.0 && forwardUV.x <= 1.0 && 
                        forwardUV.y >= 0.0 && forwardUV.y <= 1.0;
    bool backwardValid = backwardUV.x >= 0.0 && backwardUV.x <= 1.0 && 
                         backwardUV.y >= 0.0 && backwardUV.y <= 1.0;
    
    currentColor = forwardValid ? texture(u_currentFrame, forwardUV) : texture(u_currentFrame, uv);
    previousColor = backwardValid ? texture(u_previousFrame, backwardUV) : texture(u_previousFrame, uv);

    weight = factor;
    
    if (!forwardValid) weight = 1.0;
    if (!backwardValid) weight = 0.0;
}

/**
 * ：FSR3 
 */
void main() {
    vec2 uv = inTexCoord;

    vec2 motion = texture(u_motionVectors, uv).rg * constants.motionScale;

    float currentDepth = texture(u_currentDepth, uv).r;

    float reactive = texture(u_reactiveMask, uv).r;

    float disocclusion = detectDisocclusion(uv, motion, currentDepth);

    float edgeWeight = computeEdgeWeight(uv);

    vec4 currentColor, previousColor;
    float blendWeight;
    bidirectionalSample(uv, motion, currentColor, previousColor, blendWeight);

    float motionLength = computeMotionLength(motion);

    float motionWeight = smoothstep(0.0, 5.0, motionLength);
    blendWeight = mix(blendWeight, 0.5, motionWeight * 0.3);

    if (disocclusion > 0.5) {
        // ：
        blendWeight = 1.0;
    }

    if (reactive > 0.5) {
        // （、UI）：
        blendWeight = 1.0;
    }

    blendWeight = mix(blendWeight, 0.5, (1.0 - edgeWeight) * 0.5);

    vec4 generatedColor = mix(previousColor, currentColor, blendWeight);

    outColor = generatedColor;
}
