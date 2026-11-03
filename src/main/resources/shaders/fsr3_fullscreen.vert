#version 450

// FSR3 
layout(location = 0) out vec2 outTexCoord;

void main() {

    // vertexIndex 
    
    const vec2 positions[6] = vec2[](
        vec2(-1.0, -1.0),
        vec2( 1.0, -1.0),
        vec2( 1.0,  1.0),
        vec2(-1.0, -1.0),
        vec2( 1.0,  1.0),
        vec2(-1.0,  1.0)
    );
    
    const vec2 texCoords[6] = vec2[](
        vec2(0.0, 1.0),
        vec2(1.0, 1.0),
        vec2(1.0, 0.0),
        vec2(0.0, 1.0),
        vec2(1.0, 0.0),
        vec2(0.0, 0.0)
    );
    
    //  gl_VertexIndex
    uint index = gl_VertexIndex;
    
    gl_Position = vec4(positions[index], 0.0, 1.0);
    outTexCoord = texCoords[index];
}
