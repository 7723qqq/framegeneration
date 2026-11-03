#version 450 core

layout(local_size_x = 64, local_size_y = 1, local_size_z = 1) in;

layout(set = 0, binding = 0) uniform sampler2D srcImage;

layout(set = 0, binding = 1, rgba8) uniform writeonly image2D dstImage;

layout(push_constant) uniform PushConstants {
    vec2 resolution;
    vec2 resolutionInv;
    float sharpness;
    float pad;
} params;

const float RCAS_FLT_MIN = 1.0 / 32768.0;
const float RCAS_FLT_MAX = 1.0 - 1.0 / 256.0;

vec3 SRGBToLinear(vec3 srgb) {
    return mix(srgb / 12.92, pow((srgb + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), srgb));
}

vec3 LinearToSRGB(vec3 linear) {
    return mix(linear * 12.92, pow(linear, vec3(1.0 / 2.4)) * 1.055 - 0.055, step(vec3(0.0031308), linear));
}

float Luma(vec3 color) {
    return dot(color, vec3(0.299, 0.587, 0.114));
}

vec4 RCAS(vec2 pos) {
    vec2 pp = pos * params.resolutionInv;
    
    vec3 c = texture(srcImage, pp).rgb;
    vec3 l = texture(srcImage, pp + vec2(-1.0, 0.0) * params.resolutionInv).rgb;
    vec3 r = texture(srcImage, pp + vec2( 1.0, 0.0) * params.resolutionInv).rgb;
    vec3 u = texture(srcImage, pp + vec2(0.0, -1.0) * params.resolutionInv).rgb;
    vec3 d = texture(srcImage, pp + vec2(0.0,  1.0) * params.resolutionInv).rgb;
    
    c = SRGBToLinear(c);
    l = SRGBToLinear(l);
    r = SRGBToLinear(r);
    u = SRGBToLinear(u);
    d = SRGBToLinear(d);
    
    float lC = Luma(c);
    float lL = Luma(l);
    float lR = Luma(r);
    float lU = Luma(u);
    float lD = Luma(d);
    
    float minL = min(min(min(lL, lR), lU), lD);
    float maxL = max(max(max(lL, lR), lU), lD);
    float localContrast = maxL - minL;
    
    float sharpness = params.sharpness * 2.0;
    
    float adaptFactor = 1.0 / (1.0 + localContrast * 4.0);
    float weight = sharpness * adaptFactor;
    
    vec3 laplacian = (l + r + u + d) * 0.25 - c;
    
    vec3 sharpened = c + laplacian * weight;
    
    vec3 minColor = min(min(min(l, r), u), d);
    vec3 maxColor = max(max(max(l, r), u), d);
    
    vec3 softMin = minColor - (maxColor - minColor) * 0.5;
    vec3 softMax = maxColor + (maxColor - minColor) * 0.5;
    
    sharpened = max(sharpened, softMin);
    sharpened = min(sharpened, softMax);
    
    sharpened = LinearToSRGB(sharpened);
    
    return vec4(clamp(sharpened, 0.0, 1.0), 1.0);
}

vec4 RCAS_Conservative(vec2 pos) {
    vec2 pp = pos * params.resolutionInv;
    
    vec3 c0 = texture(srcImage, pp + vec2(-1.0, -1.0) * params.resolutionInv).rgb;
    vec3 c1 = texture(srcImage, pp + vec2( 0.0, -1.0) * params.resolutionInv).rgb;
    vec3 c2 = texture(srcImage, pp + vec2( 1.0, -1.0) * params.resolutionInv).rgb;
    vec3 c3 = texture(srcImage, pp + vec2(-1.0,  0.0) * params.resolutionInv).rgb;
    vec3 c4 = texture(srcImage, pp + vec2( 0.0,  0.0) * params.resolutionInv).rgb;
    vec3 c5 = texture(srcImage, pp + vec2( 1.0,  0.0) * params.resolutionInv).rgb;
    vec3 c6 = texture(srcImage, pp + vec2(-1.0,  1.0) * params.resolutionInv).rgb;
    vec3 c7 = texture(srcImage, pp + vec2( 0.0,  1.0) * params.resolutionInv).rgb;
    vec3 c8 = texture(srcImage, pp + vec2( 1.0,  1.0) * params.resolutionInv).rgb;
    
    c0 = SRGBToLinear(c0);
    c1 = SRGBToLinear(c1);
    c2 = SRGBToLinear(c2);
    c3 = SRGBToLinear(c3);
    c4 = SRGBToLinear(c4);
    c5 = SRGBToLinear(c5);
    c6 = SRGBToLinear(c6);
    c7 = SRGBToLinear(c7);
    c8 = SRGBToLinear(c8);
    
    vec3 diff = abs(c4 - (c0 + c1 + c2 + c3 + c5 + c6 + c7 + c8) / 8.0);
    float diffLuma = Luma(diff);
    
    float adaptiveSharpness = params.sharpness * (1.0 - diffLuma * 2.0);
    adaptiveSharpness = clamp(adaptiveSharpness, 0.0, 1.0);
    
    vec3 highPass = c4 * 9.0 - (c0 + c1 + c2 + c3 + c5 + c6 + c7 + c8);
    highPass /= 9.0;
    
    vec3 result = c4 + highPass * adaptiveSharpness * 0.5;
    
    result = LinearToSRGB(result);
    
    return vec4(clamp(result, 0.0, 1.0), 1.0);
}

void main() {
    ivec2 coord = ivec2(gl_GlobalInvocationID.xy);
    
    if (coord.x >= int(params.resolution.x) || coord.y >= int(params.resolution.y)) {
        return;
    }
    
    vec4 color;
    if (params.sharpness > 0.5) {
        color = RCAS_Conservative(vec2(coord));
    } else {
        color = RCAS(vec2(coord));
    }
    
    imageStore(dstImage, coord, color);
}
