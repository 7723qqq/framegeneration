#version 450

// FSR3 

layout(location = 0) in vec2 TexCoord;

layout(location = 0) out vec4 ReactiveMask;

layout(push_constant) uniform PushConstants {
    float uReactiveValue;
    uint uIsTransparent;
    uint uIsParticle;
    uint uIsUI;
} push;

void main() {
    float maskValue = 0.0;
    
    if (push.uIsTransparent != 0u) {
        maskValue = 1.0;
    } else if (push.uIsParticle != 0u) {
        maskValue = 1.0;
    } else if (push.uIsUI != 0u) {
        maskValue = 1.0;
    }
    
    maskValue = max(maskValue, push.uReactiveValue);
    
    ReactiveMask = vec4(maskValue, 0.0, 0.0, 1.0);
}
