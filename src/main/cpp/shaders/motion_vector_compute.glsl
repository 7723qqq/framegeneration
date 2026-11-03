#version 450 core

layout(local_size_x = 16, local_size_y = 16, local_size_z = 1) in;

layout(set = 0, binding = 0) uniform sampler2D depthTexture;
layout(set = 0, binding = 1, rgba16f) uniform writeonly image2D motionVectorTexture;

layout(push_constant) uniform PushConstants {
    mat4 currentViewMatrix;
    mat4 currentProjMatrix;
    mat4 prevViewMatrix;
    mat4 prevProjMatrix;
    vec2 currentJitter;
    vec2 prevJitter;
    vec2 resolution;
    vec2 resolutionInv;
    float nearPlane;
    float farPlane;
    int depthInverted;
    float deltaTimeScale;
    float targetFrameTimeMs;
    float actualFrameTimeMs;
    float _padding[2];
} params;

float LinearizeDepth(float depth) {
    if (params.depthInverted > 0) {
        return params.nearPlane / depth;
    } else {
        float z = depth * 2.0 - 1.0;
        return (2.0 * params.nearPlane * params.farPlane) / 
               (params.farPlane + params.nearPlane - z * (params.farPlane - params.nearPlane));
    }
}

vec3 ReconstructWorldPosition(vec2 screenPos, float depth, mat4 invViewProj) {
    vec4 ndcPos;
    ndcPos.x = screenPos.x * 2.0 - 1.0;
    ndcPos.y = screenPos.y * 2.0 - 1.0;
    ndcPos.z = depth;
    ndcPos.w = 1.0;
    
    vec4 worldPos = invViewProj * ndcPos;
    worldPos.xyz /= max(worldPos.w, 0.0001);
    
    return worldPos.xyz;
}

vec2 ProjectToScreen(vec3 worldPos, mat4 viewProj, vec2 jitter) {
    vec4 clipPos = viewProj * vec4(worldPos, 1.0);
    clipPos.xyz /= max(clipPos.w, 0.0001);
    
    vec2 screenPos;
    screenPos.x = clipPos.x * 0.5 + 0.5;
    screenPos.y = clipPos.y * 0.5 + 0.5;
    
    screenPos += jitter * params.resolutionInv;
    
    return screenPos;
}

vec2 CalculateMotionVector(vec2 currentScreenPos, float depth) {
    mat4 currentInvViewProj = inverse(params.currentProjMatrix * params.currentViewMatrix);
    
    vec3 worldPos = ReconstructWorldPosition(currentScreenPos, depth, currentInvViewProj);
    
    mat4 prevViewProj = params.prevProjMatrix * params.prevViewMatrix;
    vec2 prevScreenPos = ProjectToScreen(worldPos, prevViewProj, params.prevJitter);
    
    vec2 rawMotion = currentScreenPos - prevScreenPos;
    
    float timeScale = clamp(params.deltaTimeScale, 0.5, 2.0);
    vec2 correctedMotion = rawMotion * timeScale;
    
    correctedMotion *= params.resolution;
    
    return correctedMotion;
}

vec2 CalculateMotionVectorFromDepth(vec2 texCoord) {
    float depth = texture(depthTexture, texCoord).r;
    
    if (depth >= 0.9999) {
        return vec2(0.0);
    }
    
    vec2 screenPos = texCoord;
    
    return CalculateMotionVector(screenPos, depth);
}

vec2 CalculateMotionGradient(vec2 texCoord, vec2 pixelOffset) {
    vec2 mvCenter = CalculateMotionVectorFromDepth(texCoord);
    vec2 mvRight = CalculateMotionVectorFromDepth(texCoord + vec2(pixelOffset.x, 0.0));
    vec2 mvUp = CalculateMotionVectorFromDepth(texCoord + vec2(0.0, pixelOffset.y));
    
    vec2 gradient;
    gradient.x = length(mvRight - mvCenter);
    gradient.y = length(mvUp - mvCenter);
    
    return gradient;
}

void main() {
    ivec2 coord = ivec2(gl_GlobalInvocationID.xy);
    
    if (coord.x >= int(params.resolution.x) || coord.y >= int(params.resolution.y)) {
        return;
    }
    
    vec2 texCoord = vec2(coord) * params.resolutionInv;
    
    vec2 motion = CalculateMotionVectorFromDepth(texCoord);
    
    float maxMotion = max(params.resolution.x, params.resolution.y) * 0.5;
    if (length(motion) > maxMotion) {
        motion = vec2(0.0);
    }
    
    vec2 gradient = CalculateMotionGradient(texCoord, params.resolutionInv);
    
    float discontinuity = smoothstep(0.0, 10.0, length(gradient));
    motion *= (1.0 - discontinuity * 0.5);
    
    imageStore(motionVectorTexture, coord, vec4(motion, 0.0, 1.0));
}
