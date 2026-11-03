#version 450

// FSR3 Upscale Vertex Shader
// FSR3

layout(location = 0) in vec2 in_position;
layout(location = 1) in vec2 in_texcoord;

layout(location = 0) out vec2 out_texcoord;
layout(location = 1) out vec2 out_jitter_offset;

layout(push_constant) uniform PushConstants {
    vec2 jitter_offset;
    float render_scale;
    int frame_index;
} pc;

void main() {

    out_texcoord = in_texcoord;

    out_jitter_offset = pc.jitter_offset;

    gl_Position = vec4(in_position, 0.0, 1.0);
}
