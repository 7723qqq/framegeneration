#version 450

// FSR3 

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;

layout(location = 0) out vec2 vTexCoord;
layout(location = 1) out vec2 vMotionVector;
layout(location = 2) out float vDepth;

layout(std140, binding = 0) uniform UniformData {
    mat4 uCurrentViewProj;
    mat4 uPreviousViewProj;
    mat4 uModel;
    vec2 uJitter;
    vec2 uPreviousJitter;
    vec2 uRenderSize;
    vec2 padding;
} u;

vec4 computeScreenPosition(mat4 viewProj, vec3 worldPos, vec2 jitter) {
    vec4 clipPos = viewProj * vec4(worldPos, 1.0);
    
    clipPos.xy += jitter * clipPos.w;
    
    return clipPos;
}

vec2 computeMotionVector(vec4 currentClip, vec4 previousClip) {
    vec3 currentNDC = currentClip.xyz / max(currentClip.w, 0.0001);
    vec3 previousNDC = previousClip.xyz / max(previousClip.w, 0.0001);
    
    vec2 currentScreen = currentNDC.xy * 0.5 + 0.5;
    vec2 previousScreen = previousNDC.xy * 0.5 + 0.5;
    
    vec2 motion = (currentScreen - previousScreen) * u.uRenderSize;
    
    return motion;
}

void main() {
    vec4 worldPos = u.uModel * vec4(aPosition, 1.0);
    
    vec4 currentClip = computeScreenPosition(u.uCurrentViewProj, worldPos.xyz, u.uJitter);
    vec4 previousClip = computeScreenPosition(u.uPreviousViewProj, worldPos.xyz, u.uPreviousJitter);
    
    gl_Position = currentClip;
    
    vTexCoord = aTexCoord;
    
    vMotionVector = computeMotionVector(currentClip, previousClip);
    
    vDepth = currentClip.w;
}
