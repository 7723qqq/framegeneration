#version 450 core

layout(local_size_x = 16, local_size_y = 16) in;

layout(binding = 0, rgba16f) uniform readonly image2D inputImage;
layout(binding = 1, rgba16f) uniform writeonly image2D outputImage;

layout(push_constant) uniform PushConstants {
    vec2 imageSize;
    float sharpness;
} pc;

float getLuminance(vec3 color) {
    return dot(color, vec3(0.299, 0.587, 0.114));
}

vec3 rcasSharpen(ivec2 coord) {
    vec3 e = imageLoad(inputImage, coord).rgb;
    
    ivec2 size = ivec2(pc.imageSize);
    
    vec3 a = (coord.y > 0) ? imageLoad(inputImage, coord + ivec2(0, -1)).rgb : e;
    vec3 b = (coord.x > 0) ? imageLoad(inputImage, coord + ivec2(-1, 0)).rgb : e;
    vec3 c = (coord.x < size.x - 1) ? imageLoad(inputImage, coord + ivec2(1, 0)).rgb : e;
    vec3 d = (coord.y < size.y - 1) ? imageLoad(inputImage, coord + ivec2(0, 1)).rgb : e;
    
    float minR = min(min(a.r, b.r), min(c.r, d.r));
    float minG = min(min(a.g, b.g), min(c.g, d.g));
    float minB = min(min(a.b, b.b), min(c.b, d.b));
    
    float maxR = max(max(a.r, b.r), max(c.r, d.r));
    float maxG = max(max(a.g, b.g), max(c.g, d.g));
    float maxB = max(max(a.b, b.b), max(c.b, d.b));
    
    float minL = min(minR, min(minG, minB));
    float maxL = max(maxR, max(maxG, maxB));
    
    float ampL = clamp(min(minL, 2.0 - maxL) / max(maxL, 0.0001), 0.0, 1.0);
    
    float sharpness = pc.sharpness;
    float denominator = ampL * sharpness - 1.0;
    float peak = (abs(denominator) < 0.0001) ? 1.0 : -1.0 / denominator;
    
    vec3 weight = vec3(peak);
    
    vec3 filtered = (a + b + c + d) * 0.25;
    vec3 sharpened = filtered * weight + e * (1.0 - weight);
    
    return clamp(sharpened, 0.0, 1.0);
}

vec3 rcasSharpenAdvanced(ivec2 coord) {
    vec3 e = imageLoad(inputImage, coord).rgb;
    
    ivec2 size = ivec2(pc.imageSize);
    
    vec3 n = (coord.y > 0) ? imageLoad(inputImage, coord + ivec2(0, -1)).rgb : e;
    vec3 w = (coord.x > 0) ? imageLoad(inputImage, coord + ivec2(-1, 0)).rgb : e;
    vec3 s = (coord.y < size.y - 1) ? imageLoad(inputImage, coord + ivec2(0, 1)).rgb : e;
    vec3 e_dir = (coord.x < size.x - 1) ? imageLoad(inputImage, coord + ivec2(1, 0)).rgb : e;
    
    vec3 nw = (coord.x > 0 && coord.y > 0) ? imageLoad(inputImage, coord + ivec2(-1, -1)).rgb : e;
    vec3 ne = (coord.x < size.x - 1 && coord.y > 0) ? imageLoad(inputImage, coord + ivec2(1, -1)).rgb : e;
    vec3 sw = (coord.x > 0 && coord.y < size.y - 1) ? imageLoad(inputImage, coord + ivec2(-1, 1)).rgb : e;
    vec3 se = (coord.x < size.x - 1 && coord.y < size.y - 1) ? imageLoad(inputImage, coord + ivec2(1, 1)).rgb : e;
    
    float minR = min(min(min(n.r, w.r), min(s.r, e_dir.r)), min(min(nw.r, ne.r), min(sw.r, se.r)));
    float minG = min(min(min(n.g, w.g), min(s.g, e_dir.g)), min(min(nw.g, ne.g), min(sw.g, se.g)));
    float minB = min(min(min(n.b, w.b), min(s.b, e_dir.b)), min(min(nw.b, ne.b), min(sw.b, se.b)));
    
    float maxR = max(max(max(n.r, w.r), max(s.r, e_dir.r)), max(max(nw.r, ne.r), max(sw.r, se.r)));
    float maxG = max(max(max(n.g, w.g), max(s.g, e_dir.g)), max(max(nw.g, ne.g), max(sw.g, se.g)));
    float maxB = max(max(max(n.b, w.b), max(s.b, e_dir.b)), max(max(nw.b, ne.b), max(sw.b, se.b)));
    
    float minL = min(minR, min(minG, minB));
    float maxL = max(maxR, max(maxG, maxB));
    
    float ampL = clamp(min(minL, 2.0 - maxL) / max(maxL, 0.0001), 0.0, 1.0);
    float sharpness = pc.sharpness;
    float denominator = ampL * sharpness - 1.0;
    float peak = (abs(denominator) < 0.0001) ? 1.0 : -1.0 / denominator;
    
    vec3 directNeighbors = (n + w + s + e_dir) * 0.25;
    vec3 diagonalNeighbors = (nw + ne + sw + se) * 0.25;
    vec3 filtered = directNeighbors * 0.7 + diagonalNeighbors * 0.3;
    
    vec3 weight = vec3(peak);
    vec3 sharpened = filtered * weight + e * (1.0 - weight);
    
    return clamp(sharpened, 0.0, 1.0);
}

vec3 edgeAwareSharpen(ivec2 coord) {
    vec3 center = imageLoad(inputImage, coord).rgb;
    
    ivec2 size = ivec2(pc.imageSize);
    
    vec3 neighbors[8];
    neighbors[0] = (coord.y > 0) ? imageLoad(inputImage, coord + ivec2(0, -1)).rgb : center;
    neighbors[1] = (coord.x < size.x - 1 && coord.y > 0) ? imageLoad(inputImage, coord + ivec2(1, -1)).rgb : center;
    neighbors[2] = (coord.x < size.x - 1) ? imageLoad(inputImage, coord + ivec2(1, 0)).rgb : center;
    neighbors[3] = (coord.x < size.x - 1 && coord.y < size.y - 1) ? imageLoad(inputImage, coord + ivec2(1, 1)).rgb : center;
    neighbors[4] = (coord.y < size.y - 1) ? imageLoad(inputImage, coord + ivec2(0, 1)).rgb : center;
    neighbors[5] = (coord.x > 0 && coord.y < size.y - 1) ? imageLoad(inputImage, coord + ivec2(-1, 1)).rgb : center;
    neighbors[6] = (coord.x > 0) ? imageLoad(inputImage, coord + ivec2(-1, 0)).rgb : center;
    neighbors[7] = (coord.x > 0 && coord.y > 0) ? imageLoad(inputImage, coord + ivec2(-1, -1)).rgb : center;
    
    vec3 mean = vec3(0.0);
    for (int i = 0; i < 8; i++) {
        mean += neighbors[i];
    }
    mean /= 8.0;
    
    vec3 variance = vec3(0.0);
    for (int i = 0; i < 8; i++) {
        vec3 diff = neighbors[i] - mean;
        variance += diff * diff;
    }
    variance /= 8.0;
    
    float edgeStrength = length(variance);
    
    float adaptiveSharpness = pc.sharpness * (1.0 - smoothstep(0.0, 0.1, edgeStrength));
    
    vec3 sharpened = center + (center - mean) * adaptiveSharpness;
    
    return clamp(sharpened, 0.0, 1.0);
}

void main() {
    ivec2 coord = ivec2(gl_GlobalInvocationID.xy);
    
    if (coord.x >= int(pc.imageSize.x) || coord.y >= int(pc.imageSize.y)) {
        return;
    }
    
    vec3 color;
    if (pc.sharpness > 0.7) {
        color = rcasSharpenAdvanced(coord);
    } else if (pc.sharpness > 0.3) {
        color = rcasSharpen(coord);
    } else {
        color = edgeAwareSharpen(coord);
    }
    
    float alpha = imageLoad(inputImage, coord).a;
    
    imageStore(outputImage, coord, vec4(color, alpha));
    memoryBarrierImage();
}
