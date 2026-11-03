#version 450

layout(local_size_x = 16, local_size_y = 16) in;

layout(binding = 0, rgba16f) uniform readonly image2D inputTexture;
layout(binding = 1, rgba16f) uniform writeonly image2D outputTexture;

layout(push_constant) uniform PushConstants {
    vec2 inputSize;
    vec2 outputSize;
    float sharpness;
} pc;

float computeEdgeWeight(vec4 center, vec4 neighbor) {
    float diff = length(center.rgb - neighbor.rgb);
    return exp(-diff * 10.0);
}

vec4 easuUpsample(ivec2 outCoord) {
    vec2 uv = vec2(outCoord) / pc.outputSize;
    vec2 inputUV = uv * pc.inputSize;
    
    ivec2 baseCoord = ivec2(floor(inputUV));
    vec2 f = fract(inputUV);
    
    vec4 colors[16];
    for (int y = 0; y < 4; y++) {
        for (int x = 0; x < 4; x++) {
            ivec2 coord = baseCoord + ivec2(x - 1, y - 1);
            coord = clamp(coord, ivec2(0), ivec2(pc.inputSize) - 1);
            colors[y * 4 + x] = imageLoad(inputTexture, coord);
        }
    }
    
    vec4 center = colors[5];
    
    float wL = computeEdgeWeight(center, colors[4]);
    float wR = computeEdgeWeight(center, colors[6]);
    float wT = computeEdgeWeight(center, colors[1]);
    float wB = computeEdgeWeight(center, colors[9]);
    
    float wTL = (1.0 - f.x) * (1.0 - f.y) * wL * wT;
    float wTR = f.x * (1.0 - f.y) * wR * wT;
    float wBL = (1.0 - f.x) * f.y * wL * wB;
    float wBR = f.x * f.y * wR * wB;
    
    float totalWeight = wTL + wTR + wBL + wBR;
    
    if (totalWeight < 1e-5) {
        return center;
    }
    
    vec4 result = (wTL * colors[0] + wTR * colors[2] + 
                   wBL * colors[8] + wBR * colors[10]) / totalWeight;
    
    return result;
}

void main() {
    ivec2 coord = ivec2(gl_GlobalInvocationID.xy);
    
    if (coord.x >= int(pc.outputSize.x) || coord.y >= int(pc.outputSize.y)) {
        return;
    }
    
    vec4 color = easuUpsample(coord);
    memoryBarrierImage();
    imageStore(outputTexture, coord, color);
}
