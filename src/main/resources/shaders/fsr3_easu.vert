#version 450

// FSR3 EASU (Edge Adaptive Spatial Upsampling) 

layout(location = 0) out vec2 outTexCoord;
layout(location = 1) out vec4 outPos;

void main() {

    uint index = gl_VertexIndex;

    const vec2 positions[3] = vec2[](
        vec2(-1.0, -1.0),
        vec2( 3.0, -1.0),
        vec2(-1.0,  3.0)
    );
    
    const vec2 texCoords[3] = vec2[](
        vec2(0.0, 1.0),
        vec2(2.0, 1.0),
        vec2(0.0, -1.0)
    );
    
    gl_Position = vec4(positions[index], 0.0, 1.0);
    outTexCoord = texCoords[index];
    outPos = gl_Position;
}
