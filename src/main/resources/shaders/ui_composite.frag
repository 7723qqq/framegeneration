#version 450

/**
 * UI 
 * 
 * Alpha  UI 
 */

layout(location = 0) in vec2 inTexCoord;
layout(location = 0) out vec4 outColor;

// （FSR3 ）
layout(binding = 0) uniform sampler2D sceneTexture;

// UI 
layout(binding = 1) uniform sampler2D uiTexture;

void main() {

    vec4 sceneColor = texture(sceneTexture, inTexCoord);
    
    //  UI 
    vec4 uiColor = texture(uiTexture, inTexCoord);
    
    // Alpha 
    // ：output.rgb = scene.rgb * (1.0 - ui.a) + ui.rgb * ui.a
    //       output.a = max(scene.a, ui.a)
    vec3 blendedRGB = sceneColor.rgb * (1.0 - uiColor.a) + uiColor.rgb * uiColor.a;
    float blendedAlpha = max(sceneColor.a, uiColor.a);
    
    outColor = vec4(blendedRGB, blendedAlpha);
}
