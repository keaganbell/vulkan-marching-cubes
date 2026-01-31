#version 450

layout(binding = 0) uniform Uniform_Buffer_Object {
    mat4 model;
    mat4 view;
    mat4 proj;
} ubo;

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
layout(location = 2) in vec2 texcoord;
layout(location = 3) in float shape;

layout(location = 0) flat out vec3  frag_color;
layout(location = 1) out vec2  frag_texcoord;
layout(location = 2) flat out float frag_shape;

void main() {
    gl_Position = ubo.proj*ubo.view*vec4(position, 1.0);
    frag_color = color;
    frag_texcoord = texcoord;
    frag_shape = shape;
}