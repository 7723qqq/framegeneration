#version 450

// FSR3 
//  R16G16_SFLOAT 

layout(location = 0) in vec2 vTexCoord;
layout(location = 1) in vec2 vMotionVector;
layout(location = 2) in float vDepth;

layout(location = 0) out vec2 oMotionVector;
layout(location = 1) out float oDepth;
layout(location = 2) out float oReactiveMask;

layout(binding = 0) uniform sampler2D uColorTexture;

layout(push_constant) uniform PushConstants {
    float uMotionScale;
    float uMaxMotion;
    uint uEnableReactiveMask;
    float uReactiveThreshold;
} push;

float computeReactiveMask(vec2 texCoord) {
    if (push.uEnableReactiveMask == 0u) {
        return 0.0;
    }
    
    vec4 color = texture(uColorTexture, texCoord);
    
    float alpha = color.a;
    
    if (alpha < push.uReactiveThreshold) {
        return 1.0 - alpha;
    }
    
    float luminance = dot(color.rgb, vec3(0.299, 0.587, 0.114));
    if (luminance > 0.9) {
        return 0.5;
    }
    
    return 0.0;
}

vec2 quantizeMotion(vec2 motion, float maxMotion) {
    float magnitude = length(motion);
    if (magnitude > maxMotion) {
        float len = length(motion);
        vec2 normMotion = (len > 0.0001) ? (motion / len) : vec2(0.0);
        motion = normMotion * maxMotion;
    }
    
    return motion;
}

void main() {
    vec2 motion = quantizeMotion(vMotionVector * push.uMotionScale, push.uMaxMotion);
    
    oMotionVector = motion;
    
    oDepth = vDepth;
    
    oReactiveMask = computeReactiveMask(vTexCoord);
}
