#version 450
#extension GL_ARB_shader_draw_parameters : require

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

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec2 inTexCoord;
layout(location = 2) in vec3 inNormal;

layout(location = 0) out vec2 outTexCoord;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec3 outWorldPos;
layout(location = 3) out flat uint outFrameId;

layout(push_constant) uniform PushConstants {
    mat4 modelMatrix;
    vec2 jitterOffset;
    vec2 resolution;
    float nearPlane;
    float farPlane;
    uint enableLateLatch;
    uint depthInverted;
} pc;

mat4 getLateLatchViewMatrix() {
    if (pc.enableLateLatch == 0) {
        return lateLatch.viewMatrix;
    }
    
    int attempt = 0;
    uint currentFrameId = lateLatch.frameId;
    mat4 viewMat = lateLatch.viewMatrix;
    
    while (attempt < 100) {
        uint newFrameId = lateLatch.frameId;
        if (newFrameId == currentFrameId) {
            break;
        }
        currentFrameId = newFrameId;
        viewMat = lateLatch.viewMatrix;
        attempt++;
    }
    
    return viewMat;
}

mat4 getLateLatchProjectionMatrix() {
    if (pc.enableLateLatch == 0) {
        return lateLatch.projectionMatrix;
    }
    
    int attempt = 0;
    uint currentFrameId = lateLatch.frameId;
    mat4 projMat = lateLatch.projectionMatrix;
    
    while (attempt < 100) {
        uint newFrameId = lateLatch.frameId;
        if (newFrameId == currentFrameId) {
            break;
        }
        currentFrameId = newFrameId;
        projMat = lateLatch.projectionMatrix;
        attempt++;
    }
    
    return projMat;
}

void main() {
    mat4 lateViewMatrix = getLateLatchViewMatrix();
    mat4 lateProjMatrix = getLateLatchProjectionMatrix();
    
    vec4 worldPos = pc.modelMatrix * vec4(inPosition, 1.0);
    vec4 viewPos = lateViewMatrix * worldPos;
    gl_Position = lateProjMatrix * viewPos;
    
    gl_Position.xy += pc.jitterOffset * gl_Position.w / max(pc.resolution, vec2(0.001));
    
    outTexCoord = inTexCoord;
    outNormal = mat3(pc.modelMatrix) * inNormal;
    outWorldPos = worldPos.xyz;
    outFrameId = lateLatch.frameId;
}
