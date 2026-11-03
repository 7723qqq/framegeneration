#version 450 core

layout(local_size_x = 16, local_size_y = 16) in;

layout(binding = 0, rgba16f) uniform readonly image2D inputImage;
layout(binding = 1, rgba16f) uniform writeonly image2D outputImage;

layout(push_constant) uniform PushConstants {
    vec2 inputSize;
    vec2 outputSize;
    float sharpness;
} pc;

vec4 sampleBilinear(ivec2 coord) {
    ivec2 inputCoord = ivec2(
        clamp(coord.x, 0, int(pc.inputSize.x) - 1),
        clamp(coord.y, 0, int(pc.inputSize.y) - 1)
    );
    return imageLoad(inputImage, inputCoord);
}

float cubicWeight(float x) {
    float ax = abs(x);
    if (ax < 1.0) {
        return (1.5 * ax - 2.5) * ax * ax + 1.0;
    } else if (ax < 2.0) {
        return ((-0.5 * ax + 2.5) * ax - 4.0) * ax + 2.0;
    }
    return 0.0;
}

vec4 sampleBicubic(vec2 uv) {
    vec2 texel = uv * pc.inputSize - 0.5;
    vec2 f = fract(texel);
    vec2 i = floor(texel);
    
    vec4 result = vec4(0.0);
    float weightSum = 0.0;
    
    for (int y = -1; y <= 2; y++) {
        for (int x = -1; x <= 2; x++) {
            float wx = cubicWeight(float(x) - f.x);
            float wy = cubicWeight(float(y) - f.y);
            float w = wx * wy;
            
            ivec2 sampleCoord = ivec2(i) + ivec2(x, y);
            sampleCoord = clamp(sampleCoord, ivec2(0), ivec2(pc.inputSize) - 1);
            
            result += imageLoad(inputImage, sampleCoord) * w;
            weightSum += w;
        }
    }
    
    return result / max(weightSum, 0.0001);
}

float detectEdge(ivec2 coord) {
    vec4 center = imageLoad(inputImage, coord);
    
    float edgeX = 0.0;
    float edgeY = 0.0;
    
    if (coord.x > 0 && coord.x < int(pc.inputSize.x) - 1) {
        vec4 left = imageLoad(inputImage, coord + ivec2(-1, 0));
        vec4 right = imageLoad(inputImage, coord + ivec2(1, 0));
        edgeX = length(right.rgb - left.rgb);
    }
    
    if (coord.y > 0 && coord.y < int(pc.inputSize.y) - 1) {
        vec4 up = imageLoad(inputImage, coord + ivec2(0, -1));
        vec4 down = imageLoad(inputImage, coord + ivec2(0, 1));
        edgeY = length(down.rgb - up.rgb);
    }
    
    return max(edgeX, edgeY);
}

vec4 easuUpsample(vec2 outputCoord) {
    vec2 inputCoord = outputCoord * (pc.inputSize / max(pc.outputSize, vec2(0.001)));
    
    vec2 uv = (inputCoord + 0.5) / pc.inputSize;
    vec4 color = sampleBicubic(uv);
    
    ivec2 baseCoord = ivec2(inputCoord);
    float edgeStrength = detectEdge(baseCoord);
    
    if (edgeStrength > 0.1) {
        vec4 edgeColor = vec4(0.0);
        float weightSum = 0.0;
        
        for (int y = -1; y <= 1; y++) {
            for (int x = -1; x <= 1; x++) {
                ivec2 sampleCoord = baseCoord + ivec2(x, y);
                sampleCoord = clamp(sampleCoord, ivec2(0), ivec2(pc.inputSize) - 1);
                
                vec4 sampleColor = imageLoad(inputImage, sampleCoord);
                float weight = 1.0 / (1.0 + length(vec2(x, y)));
                
                edgeColor += sampleColor * weight;
                weightSum += weight;
            }
        }
        
        edgeColor /= weightSum;
        
        float edgeBlend = smoothstep(0.1, 0.3, edgeStrength);
        color = mix(color, edgeColor, edgeBlend * 0.5);
    }
    
    return color;
}

vec3 toneMap(vec3 color) {
    return color / (1.0 + color);
}

vec3 inverseToneMap(vec3 color) {
    return color / max(1.0 - color, 0.0001);
}

void main() {
    ivec2 outputCoord = ivec2(gl_GlobalInvocationID.xy);
    
    if (outputCoord.x >= int(pc.outputSize.x) || outputCoord.y >= int(pc.outputSize.y)) {
        return;
    }
    
    vec4 color = easuUpsample(vec2(outputCoord));
    
    color.rgb = toneMap(color.rgb);
    
    memoryBarrierImage();
    imageStore(outputImage, outputCoord, color);
}
