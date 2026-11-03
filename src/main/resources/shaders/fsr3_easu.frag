#version 450

// FSR3 EASU (Edge Adaptive Spatial Upsampling) 

layout(location = 0) in vec2 inTexCoord;
layout(location = 1) in vec4 inPos;

layout(binding = 0) uniform sampler2D u_colorTexture;
layout(binding = 1) uniform sampler2D u_depthTexture;

layout(location = 0) out vec4 outColor;

// FSR3 EASU 
layout(push_constant) uniform PushConstants {
    vec2 renderSize;
    vec2 displaySize;
    vec2 jitter;
} constants;

// FSR3 EASU (Edge Adaptive Spatial Upsampling) 
//  AMD FidelityFX FSR3 
void main() {
    vec2 uv = inTexCoord;

    vec2 scale = constants.renderSize / max(constants.displaySize, vec2(0.001));

    vec2 texelSize = 1.0 / max(constants.renderSize, vec2(0.001));
    
    vec4 c00 = texture(u_colorTexture, uv + texelSize * vec2(-1, -1));
    vec4 c10 = texture(u_colorTexture, uv + texelSize * vec2(0, -1));
    vec4 c20 = texture(u_colorTexture, uv + texelSize * vec2(1, -1));
    vec4 c01 = texture(u_colorTexture, uv + texelSize * vec2(-1, 0));
    vec4 c11 = texture(u_colorTexture, uv);
    vec4 c21 = texture(u_colorTexture, uv + texelSize * vec2(1, 0));
    vec4 c02 = texture(u_colorTexture, uv + texelSize * vec2(-1, 1));
    vec4 c12 = texture(u_colorTexture, uv + texelSize * vec2(0, 1));
    vec4 c22 = texture(u_colorTexture, uv + texelSize * vec2(1, 1));

    vec3 dx = c21.rgb + c22.rgb + c20.rgb - c01.rgb - c02.rgb - c00.rgb;
    vec3 dy = c02.rgb + c12.rgb + c22.rgb - c00.rgb - c10.rgb - c20.rgb;
    
    float edgeX = dot(dx, dx);
    float edgeY = dot(dy, dy);

    bool horizontalEdge = edgeX > edgeY;

    vec3 filteredColor;
    if (horizontalEdge) {
        // ：
        vec3 top = c01.rgb + 2.0 * c11.rgb + c21.rgb;
        vec3 bottom = c02.rgb + 2.0 * c12.rgb + c22.rgb;
        filteredColor = (top + bottom) * 0.125;
    } else {
        // ：
        vec3 left = c10.rgb + 2.0 * c11.rgb + c12.rgb;
        vec3 right = c20.rgb + 2.0 * c21.rgb + c22.rgb;
        filteredColor = (left + right) * 0.125;
    }

    float edgeStrength = max(edgeX, edgeY);
    float smoothFactor = 1.0 - clamp(edgeStrength * 0.1, 0.0, 1.0);

    vec3 finalColor = mix(filteredColor, c11.rgb, smoothFactor);
    
    outColor = vec4(finalColor, c11.a);
}
