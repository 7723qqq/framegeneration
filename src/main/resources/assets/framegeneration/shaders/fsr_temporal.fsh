#version 330 core

layout (location = 0) out vec4 FragColor;

uniform sampler2D u_CurrentColor;
uniform sampler2D u_CurrentDepth;
uniform sampler2D u_HistoryColor;
uniform sampler2D u_HistoryDepth;
uniform sampler2D u_MotionVectors;
uniform float u_TemporalAlpha;
uniform vec2 u_Resolution;

in vec2 TexCoord;

vec3 rgbToYCoCg(vec3 rgb) {
    float y = rgb.r * 0.25 + rgb.g * 0.5 + rgb.b * 0.25;
    float co = rgb.r * 0.5 - rgb.b * 0.5;
    float cg = rgb.r * -0.25 + rgb.g * 0.5 + rgb.b * -0.25;
    return vec3(y, co, cg);
}

vec3 yCoCgToRgb(vec3 ycocg) {
    float y = ycocg.x;
    float co = ycocg.y;
    float cg = ycocg.z;
    float r = y + co - cg;
    float g = y + cg;
    float b = y - co - cg;
    return vec3(r, g, b);
}

float luminance(vec3 color) {
    return dot(color, vec3(0.299, 0.587, 0.114));
}

vec3 clampHistory(vec3 history, vec3 current, vec2 uv) {
    vec3 minColor = current;
    vec3 maxColor = current;
    
    vec2 texelSize = 1.0 / u_Resolution;
    
    for (int x = -1; x <= 1; x++) {
        for (int y = -1; y <= 1; y++) {
            vec3 neighbor = texture(u_CurrentColor, uv + vec2(x, y) * texelSize).rgb;
            minColor = min(minColor, neighbor);
            maxColor = max(maxColor, neighbor);
        }
    }
    
    return clamp(history, minColor, maxColor);
}

void main() {
    vec2 uv = TexCoord;
    
    vec3 currentColor = texture(u_CurrentColor, uv).rgb;
    vec2 motionVector = texture(u_MotionVectors, uv).xy;
    
    vec2 prevUV = uv - motionVector;
    
    vec3 historyColor = vec3(0.0);
    float historyWeight = 0.0;
    
    if (prevUV.x >= 0.0 && prevUV.x <= 1.0 && prevUV.y >= 0.0 && prevUV.y <= 1.0) {
        historyColor = texture(u_HistoryColor, prevUV).rgb;
        historyColor = clampHistory(historyColor, currentColor, uv);
        historyWeight = 1.0;
    }
    
    vec3 currentYCoCg = rgbToYCoCg(currentColor);
    vec3 historyYCoCg = rgbToYCoCg(historyColor);
    
    float currentLum = currentYCoCg.x;
    float historyLum = historyYCoCg.x;
    
    float lumDiff = abs(currentLum - historyLum) / max(currentLum, historyLum);
    float adaptiveAlpha = mix(u_TemporalAlpha, 0.5, lumDiff);
    
    vec3 blendedYCoCg = mix(historyYCoCg, currentYCoCg, adaptiveAlpha);
    vec3 blendedColor = yCoCgToRgb(blendedYCoCg);
    
    blendedColor = max(blendedColor, vec3(0.0));
    
    FragColor = vec4(blendedColor, 1.0);
}
