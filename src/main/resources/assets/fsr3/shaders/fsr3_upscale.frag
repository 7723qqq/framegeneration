#version 450

// FSR3 Upscale Fragment Shader
// AMD FSR3

layout(location = 0) in vec2 in_texcoord;
layout(location = 1) in vec2 in_jitter_offset;

layout(location = 0) out vec4 out_color;

layout(set = 0, binding = 0) uniform sampler2D color_texture;
layout(set = 0, binding = 1) uniform sampler2D depth_texture;
layout(set = 0, binding = 2) uniform sampler2D motion_vectors;
layout(set = 0, binding = 3) uniform sampler2D reactive_mask;

layout(push_constant) uniform PushConstants {
    vec2 jitter_offset;
    float render_scale;
    float sharpness;
    int frame_index;
    vec2 texel_size;
} pc;

// FSR3
const float FSR_RCAS_LIMIT = 0.1875;
const float FSR_EASU_CONST = 2.0;

vec3 fsr_rcas(vec3 color, vec2 uv) {
    vec3 max_color = color;
    vec3 min_color = color;

    vec2 offsets[4] = vec2[](
        vec2(-pc.texel_size.x, 0.0),
        vec2(pc.texel_size.x, 0.0),
        vec2(0.0, -pc.texel_size.y),
        vec2(0.0, pc.texel_size.y)
    );
    
    for (int i = 0; i < 4; i++) {
        vec3 sample = texture(color_texture, uv + offsets[i]).rgb;
        max_color = max(max_color, sample);
        min_color = min(min_color, sample);
    }

    vec3 diff = max_color - min_color;
    float contrast = length(diff);
    float sharpness_factor = mix(1.0, 2.0, pc.sharpness);

    vec3 sharpened = color + (color - (max_color + min_color) * 0.5) * sharpness_factor * contrast;

    vec3 clamped = clamp(sharpened, color - FSR_RCAS_LIMIT, color + FSR_RCAS_LIMIT);
    
    return clamped;
}

vec2 reprojectMotion(vec2 uv) {
    vec2 motion = texture(motion_vectors, uv).rg;

    motion -= in_jitter_offset;

    vec2 reprojected_uv = uv - motion;
    
    return reprojected_uv;
}

float applyReactiveMask(vec2 uv, float alpha) {
    float mask = texture(reactive_mask, uv).r;

    float masked_alpha = alpha * (1.0 - mask * 0.5);
    
    return masked_alpha;
}

void main() {

    vec2 base_uv = in_texcoord;

    vec2 jittered_uv = base_uv + pc.jitter_offset * pc.texel_size;

    vec4 color = texture(color_texture, jittered_uv);

    float depth = texture(depth_texture, jittered_uv).r;

    vec2 reprojected_uv = reprojectMotion(jittered_uv);
    vec4 history_color = texture(color_texture, reprojected_uv);

    float motion_weight = length(texture(motion_vectors, jittered_uv).rg);
    float temporal_weight = mix(0.1, 0.9, clamp(motion_weight * 10.0, 0.0, 1.0));
    vec3 temporal_color = mix(color.rgb, history_color.rgb, temporal_weight);

    vec3 sharpened_color = fsr_rcas(temporal_color, jittered_uv);

    float masked_alpha = applyReactiveMask(jittered_uv, color.a);

    out_color = vec4(sharpened_color, masked_alpha);
}
