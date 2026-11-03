#version 450

layout(local_size_x = 16, local_size_y = 16) in;

layout(binding = 0, rgba16f) uniform readonly image2D inputTexture;
layout(binding = 1, rgba16f) uniform writeonly image2D outputTexture;

layout(push_constant) uniform PushConstants {
    vec2 inputSize;
    float sharpness;
    float minSharpening;
    float maxSharpening;
} pc;

vec4 rcasSharpen(ivec2 coord) {
    vec4 center = imageLoad(inputTexture, coord);
    
    ivec2 offsets[4] = ivec2[](
        ivec2(-1, 0),
        ivec2(1, 0),
        ivec2(0, -1),
        ivec2(0, 1)
    );
    
    vec4 neighbors[4];
    for (int i = 0; i < 4; i++) {
        ivec2 neighborCoord = coord + offsets[i];
        neighborCoord = clamp(neighborCoord, ivec2(0), ivec2(pc.inputSize) - 1);
        neighbors[i] = imageLoad(inputTexture, neighborCoord);
    }
    
    float minNeighbor = min(min(min(neighbors[0].g, neighbors[1].g), neighbors[2].g), neighbors[3].g);
    float maxNeighbor = max(max(max(neighbors[0].g, neighbors[1].g), neighbors[2].g), neighbors[3].g);
    
    float contrast = maxNeighbor - minNeighbor;
    
    float sharpeningWeight = pc.sharpness;
    
    if (contrast < pc.minSharpening) {
        sharpeningWeight *= 0.5;
    } else if (contrast > pc.maxSharpening) {
        sharpeningWeight *= 1.5;
    }
    
    vec4 neighborAvg = (neighbors[0] + neighbors[1] + neighbors[2] + neighbors[3]) * 0.25;
    
    vec4 sharpened = center + sharpeningWeight * (center - neighborAvg);
    
    sharpened = clamp(sharpened, vec4(minNeighbor), vec4(maxNeighbor));
    
    return sharpened;
}

void main() {
    ivec2 coord = ivec2(gl_GlobalInvocationID.xy);
    
    if (coord.x >= int(pc.inputSize.x) || coord.y >= int(pc.inputSize.y)) {
        return;
    }
    
    vec4 color = rcasSharpen(coord);
    memoryBarrierImage();
    imageStore(outputTexture, coord, color);
}
