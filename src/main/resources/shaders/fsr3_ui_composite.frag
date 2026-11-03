#version 450

// FSR3 UI 
//  UI 

layout(location = 0) in vec2 TexCoord;

layout(location = 0) out vec4 FragColor;

layout(binding = 0) uniform sampler2D uFinalOutputTexture;
layout(binding = 1) uniform sampler2D uUITexture;

layout(push_constant) uniform PushConstants {
    float uUIAlpha;
} push;

void main() {
    vec4 sceneColor = texture(uFinalOutputTexture, TexCoord);
    
    vec4 uiColor = texture(uUITexture, TexCoord);
    
    vec4 finalColor = mix(sceneColor, uiColor, uiColor.a * push.uUIAlpha);
    
    FragColor = finalColor;
}
