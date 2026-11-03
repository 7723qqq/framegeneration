#version 450 core

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

layout(set = 0, binding = 0) uniform sampler2D srcImage;

layout(set = 0, binding = 1, rgba8) uniform writeonly image2D dstImage;

layout(push_constant) uniform PushConstants {
    vec2 srcResolution;
    vec2 dstResolution;
    vec2 srcResolutionInv;
    vec2 dstResolutionInv;
} params;

const float EASU_FLT_MIN = 1.0 / 32768.0;
const float EASU_FLT_MAX = 1.0 - 1.0 / 256.0;

vec3 SRGBToLinear(vec3 srgb) {
    return mix(srgb / 12.92, pow((srgb + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), srgb));
}

vec3 LinearToSRGB(vec3 linear) {
    return mix(linear * 12.92, pow(linear, vec3(1.0 / 2.4)) * 1.055 - 0.055, step(vec3(0.0031308), linear));
}

float Luma(vec3 color) {
    return dot(color, vec3(0.299, 0.587, 0.114));
}

vec4 EASU(vec2 pos, vec4 con0, vec4 con1, vec4 con2, vec4 con3) {
    vec2 pp = pos * params.srcResolutionInv;
    
    vec3 c0 = texture(srcImage, pp + vec2(-1.0, -1.0) * params.srcResolutionInv).rgb;
    vec3 c1 = texture(srcImage, pp + vec2( 0.0, -1.0) * params.srcResolutionInv).rgb;
    vec3 c2 = texture(srcImage, pp + vec2( 1.0, -1.0) * params.srcResolutionInv).rgb;
    vec3 c3 = texture(srcImage, pp + vec2(-1.0,  0.0) * params.srcResolutionInv).rgb;
    vec3 c4 = texture(srcImage, pp + vec2( 0.0,  0.0) * params.srcResolutionInv).rgb;
    vec3 c5 = texture(srcImage, pp + vec2( 1.0,  0.0) * params.srcResolutionInv).rgb;
    vec3 c6 = texture(srcImage, pp + vec2(-1.0,  1.0) * params.srcResolutionInv).rgb;
    vec3 c7 = texture(srcImage, pp + vec2( 0.0,  1.0) * params.srcResolutionInv).rgb;
    vec3 c8 = texture(srcImage, pp + vec2( 1.0,  1.0) * params.srcResolutionInv).rgb;
    
    c0 = SRGBToLinear(c0);
    c1 = SRGBToLinear(c1);
    c2 = SRGBToLinear(c2);
    c3 = SRGBToLinear(c3);
    c4 = SRGBToLinear(c4);
    c5 = SRGBToLinear(c5);
    c6 = SRGBToLinear(c6);
    c7 = SRGBToLinear(c7);
    c8 = SRGBToLinear(c8);
    
    float l0 = Luma(c0);
    float l1 = Luma(c1);
    float l2 = Luma(c2);
    float l3 = Luma(c3);
    float l4 = Luma(c4);
    float l5 = Luma(c5);
    float l6 = Luma(c6);
    float l7 = Luma(c7);
    float l8 = Luma(c8);
    
    float g0 = abs(l0 - l8);
    float g1 = abs(l1 - l7);
    float g2 = abs(l2 - l6);
    float g3 = abs(l3 - l5);
    
    float edgeHorz = g0 + g1 + g2;
    float edgeVert = g0 + g3 + g2;
    
    float w0 = 1.0 / (1.0 + g0 * 16.0);
    float w1 = 1.0 / (1.0 + g1 * 16.0);
    float w2 = 1.0 / (1.0 + g2 * 16.0);
    float w3 = 1.0 / (1.0 + g3 * 16.0);
    
    float wSum = w0 + w1 + w2 + w3 + 0.0001;
    
    vec3 result = (c0 * w0 + c1 * w1 + c2 * w2 + c3 * w3 + c4 * 0.1) / (wSum + 0.1);
    
    float edgeStrength = abs(edgeHorz - edgeVert) * 0.5;
    result = mix(result, c4, clamp(edgeStrength, 0.0, 0.3));
    
    result = LinearToSRGB(result);
    
    return vec4(clamp(result, 0.0, 1.0), 1.0);
}

void main() {
    ivec2 dstCoord = ivec2(gl_GlobalInvocationID.xy);
    
    if (dstCoord.x >= int(params.dstResolution.x) || dstCoord.y >= int(params.dstResolution.y)) {
        return;
    }
    
    vec2 srcPos = vec2(dstCoord) * params.srcResolution / params.dstResolution;
    
    vec4 con0 = vec4(params.srcResolutionInv, params.srcResolution);
    vec4 con1 = vec4(params.dstResolutionInv, params.dstResolution);
    vec4 con2 = vec4(0.0);
    vec4 con3 = vec4(0.0);
    
    vec4 color = EASU(srcPos, con0, con1, con2, con3);
    
    imageStore(dstImage, dstCoord, color);
}
