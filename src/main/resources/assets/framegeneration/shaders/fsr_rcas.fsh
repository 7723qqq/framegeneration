#version 330 core

layout (location = 0) out vec4 FragColor;

uniform sampler2D u_InputTexture;
uniform vec2 u_InputSize;
uniform vec2 u_OutputSize;
uniform float u_Sharpness;

const float FSR_RCAS_LIMIT = 0.25 - (1.0 / 16.0);

float rcp(float x) {
    return 1.0 / x;
}

vec3 rcp(vec3 x) {
    return 1.0 / x;
}

float max3(float a, float b, float c) {
    return max(a, max(b, c));
}

float min3(float a, float b, float c) {
    return min(a, min(b, c));
}

vec3 fsrRcas(ivec2 ip, float sharpness) {
    vec3 b = texelFetch(u_InputTexture, ip + ivec2(0, -1), 0).rgb;
    vec3 d = texelFetch(u_InputTexture, ip + ivec2(-1, 0), 0).rgb;
    vec3 e = texelFetch(u_InputTexture, ip, 0).rgb;
    vec3 f = texelFetch(u_InputTexture, ip + ivec2(1, 0), 0).rgb;
    vec3 h = texelFetch(u_InputTexture, ip + ivec2(0, 1), 0).rgb;
    
    float bL = b.b * 0.5 + (b.r * 0.5 + b.g);
    float dL = d.b * 0.5 + (d.r * 0.5 + d.g);
    float eL = e.b * 0.5 + (e.r * 0.5 + e.g);
    float fL = f.b * 0.5 + (f.r * 0.5 + f.g);
    float hL = h.b * 0.5 + (h.r * 0.5 + h.g);
    
    float nz = 0.25 * bL + 0.25 * dL + 0.25 * fL + 0.25 * hL - eL;
    nz = clamp(abs(nz) * rcp(max3(max3(bL, dL, eL), fL, hL) - min3(min3(bL, dL, eL), fL, hL)), 0.0, 1.0);
    nz = -0.5 * nz + 1.0;
    
    float mn4R = min(min3(b.r, d.r, f.r), h.r);
    float mn4G = min(min3(b.g, d.g, f.g), h.g);
    float mn4B = min(min3(b.b, d.b, f.b), h.b);
    float mx4R = max(max3(b.r, d.r, f.r), h.r);
    float mx4G = max(max3(b.g, d.g, f.g), h.g);
    float mx4B = max(max3(b.b, d.b, f.b), h.b);
    
    vec2 peakC = vec2(1.0, -4.0);
    
    float hitMinR = mn4R * rcp(4.0 * mx4R);
    float hitMinG = mn4G * rcp(4.0 * mx4G);
    float hitMinB = mn4B * rcp(4.0 * mx4B);
    float hitMaxR = (peakC.x - mx4R) * rcp(4.0 * mn4R + peakC.y);
    float hitMaxG = (peakC.x - mx4G) * rcp(4.0 * mn4G + peakC.y);
    float hitMaxB = (peakC.x - mx4B) * rcp(4.0 * mn4B + peakC.y);
    
    float lobeR = max(-hitMinR, hitMaxR);
    float lobeG = max(-hitMinG, hitMaxG);
    float lobeB = max(-hitMinB, hitMaxB);
    float lobe = max(-FSR_RCAS_LIMIT, min(max3(lobeR, lobeG, lobeB), 0.0)) * sharpness;
    
    lobe *= nz;
    
    float rcpL = rcp(4.0 * lobe + 1.0);
    vec3 pix;
    pix.r = (lobe * b.r + lobe * d.r + lobe * h.r + lobe * f.r + e.r) * rcpL;
    pix.g = (lobe * b.g + lobe * d.g + lobe * h.g + lobe * f.g + e.g) * rcpL;
    pix.b = (lobe * b.b + lobe * d.b + lobe * h.b + lobe * f.b + e.b) * rcpL;
    
    return pix;
}

void main() {
    ivec2 ip = ivec2(gl_FragCoord.xy);
    vec3 color = fsrRcas(ip, u_Sharpness);
    FragColor = vec4(color, 1.0);
}
