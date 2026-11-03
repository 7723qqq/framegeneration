#version 330 core

layout (location = 0) out vec4 FragColor;

uniform sampler2D u_CurrentFrame;
uniform sampler2D u_PreviousFrame;
uniform sampler2D u_MotionVectors;
uniform float u_FlowScale;
uniform float u_FlowThreshold;
uniform vec2 u_Resolution;

in vec2 TexCoord;

vec3 rgbToGrayscale(vec3 rgb) {
    return vec3(dot(rgb, vec3(0.299, 0.587, 0.114)));
}

vec2 computeOpticalFlow(vec2 uv) {
    vec2 texelSize = 1.0 / u_Resolution;
    
    vec3 current = texture(u_CurrentFrame, uv).rgb;
    vec3 previous = texture(u_PreviousFrame, uv).rgb;
    
    float currentLum = dot(current, vec3(0.299, 0.587, 0.114));
    float previousLum = dot(previous, vec3(0.299, 0.587, 0.114));
    
    float gradX = 0.0;
    float gradY = 0.0;
    float temporalGrad = 0.0;
    
    for (int i = -1; i <= 1; i++) {
        for (int j = -1; j <= 1; j++) {
            vec2 offset = vec2(i, j) * texelSize;
            
            float currentNeighbor = dot(texture(u_CurrentFrame, uv + offset).rgb, vec3(0.299, 0.587, 0.114));
            float previousNeighbor = dot(texture(u_PreviousFrame, uv + offset).rgb, vec3(0.299, 0.587, 0.114));
            
            if (i != 0) gradX += (currentNeighbor - currentLum) * i;
            if (j != 0) gradY += (currentNeighbor - currentLum) * j;
            temporalGrad += currentNeighbor - previousNeighbor;
        }
    }
    
    float gradMag = gradX * gradX + gradY * gradY;
    
    vec2 flow = vec2(0.0);
    if (gradMag > u_FlowThreshold) {
        flow.x = -gradX * temporalGrad / gradMag;
        flow.y = -gradY * temporalGrad / gradMag;
    }
    
    flow *= u_FlowScale;
    
    vec2 motionVector = texture(u_MotionVectors, uv).xy;
    flow = mix(flow, motionVector, 0.5);
    
    return flow;
}

void main() {
    vec2 uv = TexCoord;
    
    vec2 flow = computeOpticalFlow(uv);
    
    FragColor = vec4(flow, 0.0, 1.0);
}
