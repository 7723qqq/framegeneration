#version 450 core

/**
 * FSR3 
 * 
 * ：
 * 1. 
 * 2. 
 * 3.  NDC 
 * 4. 
 * 
 * ：
 * - aPosition: （）
 * - aNormal: 
 * - aTexCoord: 
 * - uModelMatrix: 
 * - uLastModelMatrix: 
 * - uViewMatrix: 
 * - uLastViewMatrix: 
 * - uProjectionMatrix: 
 * - uLastProjectionMatrix: 
 * - uScreenSize:  [width, height]
 * 
 * ：
 * - vMotionVector: （）
 */

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;

// Uniform 
layout(std140, binding = 0) uniform FSR3_Uniforms {
    mat4 uModelMatrix;
    mat4 uLastModelMatrix;
    mat4 uViewMatrix;
    mat4 uLastViewMatrix;
    mat4 uProjectionMatrix;
    mat4 uLastProjectionMatrix;
    vec2 uScreenSize;
    int uUseMotion; // （ 0）
};

layout(location = 0) out vec2 vMotionVector;

out gl_PerVertex {
    vec4 gl_Position;
};

/**
 * 
 */
void main() {
    // 1. 
    vec4 worldPos = uModelMatrix * vec4(aPosition, 1.0);
    vec4 currentClipPos = uProjectionMatrix * uViewMatrix * worldPos;
    
    // 2. 
    vec4 lastWorldPos = uLastModelMatrix * vec4(aPosition, 1.0);
    vec4 lastClipPos = uLastProjectionMatrix * uLastViewMatrix * lastWorldPos;
    
    // 3. （ NDC）
    vec3 currentNDC = currentClipPos.xyz / max(currentClipPos.w, 0.0001);
    vec3 lastNDC = lastClipPos.xyz / max(lastClipPos.w, 0.0001);
    
    // 4.  NDC 
    vec2 motionNDC = currentNDC.xy - lastNDC.xy;
    
    // 5. 
    // NDC  [-1, 1] ->  [0, width]  [0, height]
    vec2 motionPixels = motionNDC * 0.5 * uScreenSize;
    
    // 6. （uUseMotion = 0），
    if (uUseMotion == 0) {
        motionPixels = vec2(0.0, 0.0);
    }
    
    // 7. 
    vMotionVector = motionPixels;
    
    // 8. （）
    gl_Position = currentClipPos;
}

/**
 * ：
 * 
 * 1. （）：
 *    - uUseMotion = 0
 *    - uModelMatrix = uLastModelMatrix
 *    -  = (0, 0)
 * 
 * 2. （）：
 *    - uUseMotion = 1
 *    - uModelMatrix = 
 *    - uLastModelMatrix = 
 *    - 
 * 
 * 3. ：
 *    - uUseMotion = 1
 *    - （）
 * 
 * 4. ：
 *    - R16G16_SFLOAT
 *    - ：[-width, width], [-height, height]
 *    - ：
 */
