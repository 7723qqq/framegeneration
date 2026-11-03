#version 450 core

layout(local_size_x = 16, local_size_y = 16) in;

layout(binding = 0, rgba16f) uniform readonly image2D inputImage;
layout(binding = 1, rg16f) uniform readonly image2D motionVectors;
layout(binding = 2, r32f) uniform readonly image2D depthBuffer;
layout(binding = 3, r8) uniform readonly image2D reactiveMask;

layout(binding = 4, rgba8) uniform writeonly image2D debugOutput;

layout(push_constant) uniform PushConstants {
    vec2 imageSize;
    int debugMode;
    float depthNear;
    float depthFar;
    float motionScale;
} pc;

vec3 motionVectorToColor(vec2 motion) {
    float magnitude = length(motion);
    
    float angle = atan(motion.y, motion.x);
    
    float h = (angle / (2.0 * 3.14159265359) + 0.5) * 360.0;
    float s = 1.0;
    float v = min(magnitude / max(pc.motionScale, 0.0001), 1.0);
    
    float c = v * s;
    float x = c * (1.0 - abs(mod(h / 60.0, 2.0) - 1.0));
    float m = v - c;
    
    vec3 rgb;
    if (h < 60.0) {
        rgb = vec3(c, x, 0.0);
    } else if (h < 120.0) {
        rgb = vec3(x, c, 0.0);
    } else if (h < 180.0) {
        rgb = vec3(0.0, c, x);
    } else if (h < 240.0) {
        rgb = vec3(0.0, x, c);
    } else if (h < 300.0) {
        rgb = vec3(x, 0.0, c);
    } else {
        rgb = vec3(c, 0.0, x);
    }
    
    return rgb + m;
}

float linearizeDepth(float depth) {
    float z = depth;
    
    float near = pc.depthNear;
    float far = pc.depthFar;
    
    float linearDepth = near * far / (far - z * (far - near));
    
    return clamp((linearDepth - near) / (far - near), 0.0, 1.0);
}

vec3 reactiveMaskToColor(float mask) {
    if (mask < 0.33) {
        float t = mask / 0.33;
        return mix(vec3(0.0, 0.0, 1.0), vec3(0.0, 1.0, 1.0), t);
    } else if (mask < 0.66) {
        float t = (mask - 0.33) / 0.33;
        return mix(vec3(0.0, 1.0, 1.0), vec3(1.0, 1.0, 0.0), t);
    } else {
        float t = (mask - 0.66) / 0.34;
        return mix(vec3(1.0, 1.0, 0.0), vec3(1.0, 0.0, 0.0), t);
    }
}

vec4 visualizeMotionVectors(ivec2 coord) {
    vec2 motion = imageLoad(motionVectors, coord).xy;
    vec3 color = motionVectorToColor(motion);
    
    float magnitude = length(motion);
    if (magnitude > pc.motionScale * 0.1) {
        return vec4(color, 1.0);
    } else {
        return vec4(vec3(0.5), 1.0);
    }
}

vec4 visualizeDepth(ivec2 coord) {
    float depth = imageLoad(depthBuffer, coord).r;
    float linearDepth = linearizeDepth(depth);
    
    return vec4(vec3(linearDepth), 1.0);
}

vec4 visualizeReactiveMask(ivec2 coord) {
    float mask = imageLoad(reactiveMask, coord).r;
    vec3 color = reactiveMaskToColor(mask);
    
    return vec4(color, 1.0);
}

vec4 visualizeCombined(ivec2 coord) {
    vec2 size = pc.imageSize;
    vec2 uv = vec2(coord) / size;
    
    bool leftHalf = uv.x < 0.5;
    bool topHalf = uv.y < 0.5;
    
    ivec2 quadrantCoord;
    if (leftHalf && topHalf) {
        quadrantCoord = ivec2(uv * 2.0 * size);
        quadrantCoord = clamp(quadrantCoord, ivec2(0), ivec2(size) - 1);
        return imageLoad(inputImage, quadrantCoord);
    } else if (!leftHalf && topHalf) {
        quadrantCoord = ivec2((uv - vec2(0.5, 0.0)) * 2.0 * size);
        quadrantCoord = clamp(quadrantCoord, ivec2(0), ivec2(size) - 1);
        return visualizeMotionVectors(quadrantCoord);
    } else if (leftHalf && !topHalf) {
        quadrantCoord = ivec2((uv - vec2(0.0, 0.5)) * 2.0 * size);
        quadrantCoord = clamp(quadrantCoord, ivec2(0), ivec2(size) - 1);
        return visualizeDepth(quadrantCoord);
    } else {
        quadrantCoord = ivec2((uv - vec2(0.5, 0.5)) * 2.0 * size);
        quadrantCoord = clamp(quadrantCoord, ivec2(0), ivec2(size) - 1);
        return visualizeReactiveMask(quadrantCoord);
    }
}

vec4 addBorder(vec4 color, ivec2 coord, vec2 size, int borderWidth) {
    bool isBorder = coord.x < borderWidth || coord.x >= int(size.x) - borderWidth ||
                    coord.y < borderWidth || coord.y >= int(size.y) - borderWidth;
    
    if (isBorder) {
        return vec4(1.0, 1.0, 0.0, 1.0);
    }
    
    return color;
}

vec4 addGridLines(vec4 color, ivec2 coord, vec2 size) {
    int centerX = int(size.x) / 2;
    int centerY = int(size.y) / 2;
    
    bool isCenterLine = abs(coord.x - centerX) < 2 || abs(coord.y - centerY) < 2;
    
    if (isCenterLine) {
        return vec4(1.0, 1.0, 1.0, 1.0);
    }
    
    return color;
}

void main() {
    ivec2 coord = ivec2(gl_GlobalInvocationID.xy);
    
    if (coord.x >= int(pc.imageSize.x) || coord.y >= int(pc.imageSize.y)) {
        return;
    }
    
    vec4 outputColor;
    
    switch (pc.debugMode) {
        case 0:
            outputColor = imageLoad(inputImage, coord);
            break;
            
        case 1:
            outputColor = visualizeMotionVectors(coord);
            break;
            
        case 2:
            outputColor = visualizeDepth(coord);
            break;
            
        case 3:
            outputColor = visualizeReactiveMask(coord);
            break;
            
        case 4:
            outputColor = visualizeCombined(coord);
            outputColor = addGridLines(outputColor, coord, pc.imageSize);
            break;
            
        default:
            outputColor = imageLoad(inputImage, coord);
            break;
    }
    
    outputColor = addBorder(outputColor, coord, pc.imageSize, 2);
    
    imageStore(debugOutput, coord, outputColor);
}
