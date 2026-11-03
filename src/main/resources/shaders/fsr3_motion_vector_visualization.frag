#version 450 core

/**
 * FSR3 
 * 
 * ：
 * ，
 * 
 * ：
 * - motionX ->  (-1~1  0~1)
 * - motionY ->  (-1~1  0~1)
 * -  (0.5, 0.5, 0.5)
 * 
 * ：
 * - vMotionVector: （）
 * - uMotionScale: （）
 * 
 * ：
 * - （RGBA）
 */

layout(location = 0) in vec2 vMotionVector;

// Uniform 
layout(std140, binding = 1) uniform FSR3_Visualization_Uniforms {
    vec2 uMotionScale;  // 
    vec3 uStaticColor;  // （）
    int uVisualizationMode; // ：0=，1=
};

layout(location = 0) out vec4 fragColor;

/**
 * 
 * 
 * @param motion （）
 * @param scale 
 * @return 
 */
vec3 motionToColor(vec2 motion, vec2 scale) {

    vec2 normalizedMotion = motion / max(scale, vec2(0.001));
    
    //  [-1, 1]
    normalizedMotion = clamp(normalizedMotion, -1.0, 1.0);
    
    //  [0, 1] 
    vec2 colorRG = normalizedMotion * 0.5 + 0.5;
    
    //  0
    return vec3(colorRG.r, colorRG.g, 0.0);
}

/**
 * 
 */
void main() {
    // ，
    if (uVisualizationMode == 0) {
        discard;
    }

    vec3 motionColor = motionToColor(vMotionVector, uMotionScale);
    
    // （），
    float motionLength = length(vMotionVector);
    if (motionLength < 0.1) {
        motionColor = uStaticColor;
    }
    
    // （alpha = 1.0）
    fragColor = vec4(motionColor, 1.0);
}

/**
 * ：
 * 
 * 1. ：
 *    - （）
 *    - （）
 *    - （）
 *    - 
 * 
 * 2. ：
 *    - ：uMotionScale = vec2(100.0, 100.0)
 *    - ：uMotionScale = vec2(50.0, 50.0)
 *    - ：uMotionScale = vec2(20.0, 20.0)
 * 
 * 3. ：
 *    -  F7 
 *    - 
 *    - 
 *    - 
 * 
 * 4. ：
 *    - ，
 *    - 
 *    - 
 *    - 
 */
