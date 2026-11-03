#version 450

// FSR3 

layout(location = 0) in vec4 aPosition;

layout(location = 0) out vec2 TexCoord;

void main() {
    gl_Position = vec4(aPosition.xy, 0.0, 1.0);
    
    TexCoord = aPosition.zw;
}
