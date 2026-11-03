#version 330 core

layout (location = 0) out vec4 FragColor;

uniform mat4 u_CurrentProjection;
uniform mat4 u_PreviousProjection;
uniform mat4 u_CurrentView;
uniform mat4 u_PreviousView;
uniform vec2 u_Resolution;

uniform sampler2D u_CurrentDepth;
uniform sampler2D u_PreviousDepth;

in vec2 TexCoord;

vec3 reconstructWorldPosition(vec2 uv, float depth, mat4 invProjection, mat4 invView) {
    vec4 ndc = vec4(uv * 2.0 - 1.0, depth * 2.0 - 1.0, 1.0);
    vec4 viewPos = invProjection * ndc;
    viewPos /= viewPos.w;
    vec4 worldPos = invView * viewPos;
    return worldPos.xyz;
}

void main() {
    vec2 uv = TexCoord;
    
    float currentDepth = texture(u_CurrentDepth, uv).r;
    float previousDepth = texture(u_PreviousDepth, uv).r;
    
    if (currentDepth == 1.0 || previousDepth == 1.0) {
        FragColor = vec4(0.0, 0.0, 0.0, 1.0);
        return;
    }
    
    mat4 invCurrentProjection = inverse(u_CurrentProjection);
    mat4 invCurrentView = inverse(u_CurrentView);
    mat4 invPreviousProjection = inverse(u_PreviousProjection);
    mat4 invPreviousView = inverse(u_PreviousView);
    
    vec3 worldPos = reconstructWorldPosition(uv, currentDepth, invCurrentProjection, invCurrentView);
    
    vec4 prevViewPos = u_PreviousView * vec4(worldPos, 1.0);
    vec4 prevNdc = u_PreviousProjection * prevViewPos;
    prevNdc /= prevNdc.w;
    
    vec2 prevUV = prevNdc.xy * 0.5 + 0.5;
    
    vec2 motionVector = uv - prevUV;
    
    motionVector = clamp(motionVector, vec2(-1.0), vec2(1.0));
    
    FragColor = vec4(motionVector, 0.0, 1.0);
}
