#version 450 core

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D uInput;
layout(binding = 1, rgba16f) writeonly uniform image2D uOutput;

uniform float uSharpness;

void main() {
    ivec2 pos = ivec2(gl_GlobalInvocationID.xy);
    ivec2 size = textureSize(uInput, 0);
    if (pos.x >= size.x || pos.y >= size.y) return;

    vec3 c = texelFetch(uInput, pos, 0).rgb;
    vec3 b = texelFetch(uInput, pos + ivec2(0, -1), 0).rgb;
    vec3 d = texelFetch(uInput, pos + ivec2(-1, 0), 0).rgb;
    vec3 f = texelFetch(uInput, pos + ivec2(1, 0), 0).rgb;
    vec3 h = texelFetch(uInput, pos + ivec2(0, 1), 0).rgb;

    vec3 laplacian = (b + d + f + h) * 0.25 - c;
    float sharpness = clamp(uSharpness, 0.0, 1.0);
    vec3 sharpened = c + laplacian * sharpness * 0.5;

    imageStore(uOutput, pos, vec4(sharpened, 1.0));
}
