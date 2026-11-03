#version 450

/**
 * FSR3 
 * 
 * ：
 * -  2：，R16G16_SFLOAT
 * -  2：、
 * 
 * ：
 * - RG：（）
 */

layout(location = 0) in vec2 v_texCoord;
layout(location = 1) in vec2 v_motionVector;
layout(location = 2) in float v_depth;

layout(location = 0) out vec4 fragMotionVector;

void main() {
    fragMotionVector = vec4(v_motionVector, 0.0, 1.0);
}
