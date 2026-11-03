#version 450

layout(location = 0) in vec2 inTexCoord;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec3 inWorldPos;
layout(location = 3) in flat uint inFrameId;

layout(location = 0) out vec4 outColor;

layout(std430, binding = 0) buffer LateLatchBuffer {
    uint frameId;
    uint padding1;
    uint padding2;
    uint padding3;
    mat4 viewMatrix;
    mat4 projectionMatrix;
    uvec2 inputTimestamp;
    uint dataReady;
    uint padding4[3];
} lateLatch;

layout(push_constant) uniform PushConstants {
    mat4 modelMatrix;
    vec2 jitterOffset;
    vec2 resolution;
    float nearPlane;
    float farPlane;
    uint enableLateLatch;
    uint depthInverted;
} pc;

void main() {
    vec3 normal = normalize(inNormal);
    vec3 lightDir = normalize(vec3(0.5, 1.0, 0.3));
    
    float ambient = 0.2;
    float diffuse = max(dot(normal, lightDir), 0.0) * 0.8;
    float lighting = ambient + diffuse;
    
    vec3 baseColor = vec3(0.7, 0.7, 0.8);
    
    uint frameDelta = lateLatch.frameId - inFrameId;
    if (frameDelta > 0) {
        float warningIntensity = min(float(frameDelta) * 0.2, 1.0);
        baseColor = mix(baseColor, vec3(1.0, 0.3, 0.1), warningIntensity);
    }
    
    outColor = vec4(baseColor * lighting, 1.0);
}
