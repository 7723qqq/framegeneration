#version 330 core

layout (location = 0) out vec4 FragColor;

uniform sampler2D u_CurrentFrame;
uniform sampler2D u_PreviousFrame;
uniform sampler2D u_OpticalFlow;
uniform float u_InterpolationFactor;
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

vec3 getInterpolatedColor(vec2 uv, float factor) {
    vec2 flow = texture(u_OpticalFlow, uv).xy;
    
    vec2 prevUV = uv + flow * factor;
    vec2 nextUV = uv - flow * (1.0 - factor);
    
    vec3 prevColor = vec3(0.0);
    vec3 nextColor = vec3(0.0);
    float prevWeight = 0.0;
    float nextWeight = 0.0;
    
    if (prevUV.x >= 0.0 && prevUV.x <= 1.0 && prevUV.y >= 0.0 && prevUV.y <= 1.0) {
        prevColor = texture(u_PreviousFrame, prevUV).rgb;
        prevWeight = 1.0;
    }
    
    if (nextUV.x >= 0.0 && nextUV.x <= 1.0 && nextUV.y >= 0.0 && nextUV.y <= 1.0) {
        nextColor = texture(u_CurrentFrame, nextUV).rgb;
        nextWeight = 1.0;
    }
    
    if (prevWeight + nextWeight == 0.0) {
        return texture(u_CurrentFrame, uv).rgb;
    }
    
    vec3 prevYCoCg = rgbToYCoCg(prevColor);
    vec3 nextYCoCg = rgbToYCoCg(nextColor);
    
    vec3 interpolatedYCoCg = mix(prevYCoCg, nextYCoCg, factor);
    
    return yCoCgToRgb(interpolatedYCoCg);
}

void main() {
    vec2 uv = TexCoord;
    
    vec3 interpolatedColor = getInterpolatedColor(uv, u_InterpolationFactor);
    
    interpolatedColor = max(interpolatedColor, vec3(0.0));
    
    FragColor = vec4(interpolatedColor, 1.0);
}
