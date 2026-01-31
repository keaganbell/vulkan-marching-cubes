#version 450

layout(location = 0) out vec2 texcoord;

void main() {
    vec2 pos = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2);
    vec2 ndc = pos*2.0 - 1.0;
    texcoord = ndc*0.5 + 0.5;
    gl_Position = vec4(ndc, 1.0, 1.0);
}