#version 450

/**
 * FSR3 
 * 
 * ：
 * -  2：，
 * -  2：，R16G16_SFLOAT
 * -  2：、
 * 
 * ：
 * 1. 
 * 2. NDC
 * 3. 
 */

layout(location = 0) in vec3 a_position;
layout(location = 1) in vec2 a_texCoord;
layout(location = 2) in vec3 a_normal;

layout(std140, binding = 0) uniform Matrices {
    mat4 u_currentModel;
    mat4 u_currentView;
    mat4 u_currentProjection;
    mat4 u_previousModel;
    mat4 u_previousView;
    mat4 u_previousProjection;
    vec2 u_resolution;
    vec2 u_jitterOffset;
    vec2 u_previousJitterOffset;
    float u_nearPlane;
    float u_farPlane;
    int u_depthInverted;
    int u_depthInfinite;
};

layout(location = 0) out vec2 v_texCoord;
layout(location = 1) out vec2 v_motionVector;
layout(location = 2) out float v_depth;

void main() {
    vec4 worldPos = u_currentModel * vec4(a_position, 1.0);
    
    vec4 currentViewPos = u_currentView * worldPos;
    vec4 currentClipPos = u_currentProjection * currentViewPos;
    
    vec4 previousWorldPos = u_previousModel * vec4(a_position, 1.0);
    vec4 previousViewPos = u_previousView * previousWorldPos;
    vec4 previousClipPos = u_previousProjection * previousViewPos;
    
    vec3 currentNDC = currentClipPos.xyz / max(currentClipPos.w, 0.0001);
    vec3 previousNDC = previousClipPos.xyz / max(previousClipPos.w, 0.0001);
    
    vec2 jitterCorrectedNDC = currentNDC.xy - u_jitterOffset * 2.0;
    vec2 prevJitterCorrectedNDC = previousNDC.xy - u_previousJitterOffset * 2.0;
    
    vec2 ndcMotion = jitterCorrectedNDC - prevJitterCorrectedNDC;
    
    v_motionVector = ndcMotion * u_resolution * 0.5;
    
    v_texCoord = a_texCoord;
    
    if (u_depthInverted != 0) {
        v_depth = currentClipPos.z / max(currentClipPos.w, 0.0001);
    } else {
        v_depth = (currentClipPos.z / max(currentClipPos.w, 0.0001)) * 0.5 + 0.5;
    }
    
    gl_Position = currentClipPos;
}
