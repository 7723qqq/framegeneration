#version 450

/**
 * UI 
 * 
 *  UI  FSR3 
 *  alpha ：output = scene * (1 - ui.a) + ui * ui.a
 * 
 * ：
 * -  2：UI  FSR3 
 * -  8.5：UI ，
 */

layout(location = 0) out vec2 outTexCoord;

void main() {

    vec2 positions[3] = vec2[](
        vec2(-1.0, -1.0),
        vec2(3.0, -1.0),
        vec2(-1.0, 3.0)
    );

    vec2 texCoords[3] = vec2[](
        vec2(0.0, 0.0),
        vec2(2.0, 0.0),
        vec2(0.0, 2.0)
    );
    
    gl_Position = vec4(positions[gl_VertexIndex], 0.0, 1.0);
    outTexCoord = texCoords[gl_VertexIndex];
}
