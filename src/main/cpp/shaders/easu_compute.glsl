#version 450 core

layout(local_size_x = 8, local_size_y = 8) in;

layout(binding = 0) uniform sampler2D uColor;
layout(binding = 1, rgba16f) writeonly uniform image2D uOutput;

uniform vec2 uRenderSize;
uniform vec2 uDisplaySize;
uniform float uSharpness;

void main() {
    ivec2 outPos = ivec2(gl_GlobalInvocationID.xy);
    if (outPos.x >= int(uDisplaySize.x) || outPos.y >= int(uDisplaySize.y)) return;

    vec2 uv = (vec2(outPos) + 0.5) / uDisplaySize;
    vec2 scale = uRenderSize / uDisplaySize;
    vec2 srcUV = uv * scale;
    vec2 texelSize = 1.0 / uRenderSize;

    vec3 c00 = texture(uColor, srcUV + vec2(-texelSize.x, -texelSize.y)).rgb;
    vec3 c10 = texture(uColor, srcUV + vec2(0.0, -texelSize.y)).rgb;
    vec3 c20 = texture(uColor, srcUV + vec2(texelSize.x, -texelSize.y)).rgb;

    vec3 c01 = texture(uColor, srcUV + vec2(-texelSize.x, 0.0)).rgb;
    vec3 c11 = texture(uColor, srcUV).rgb;
    vec3 c21 = texture(uColor, srcUV + vec2(texelSize.x, 0.0)).rgb;

    vec3 c02 = texture(uColor, srcUV + vec2(-texelSize.x, texelSize.y)).rgb;
    vec3 c12 = texture(uColor, srcUV + vec2(0.0, texelSize.y)).rgb;
    vec3 c22 = texture(uColor, srcUV + vec2(texelSize.x, texelSize.y)).rgb;

    vec2 f = fract(srcUV * uRenderSize - 1.5);
    vec3 h0 = mix(mix(c00, c10, f.x), mix(c10, c20, f.x), f.x);
    vec3 h1 = mix(mix(c01, c11, f.x), mix(c11, c21, f.x), f.x);
    vec3 h2 = mix(mix(c02, c12, f.x), mix(c12, c22, f.x), f.x);
    vec3 color = mix(mix(h0, h1, f.y), mix(h1, h2, f.y), f.y);

    color = mix(color, c11, uSharpness * 0.1);

    imageStore(uOutput, outPos, vec4(color, 1.0));
}
