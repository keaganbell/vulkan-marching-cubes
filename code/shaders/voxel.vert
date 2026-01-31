#version 450

layout(binding = 0) uniform Uniform_Buffer_Object {
    mat4 model;
    mat4 view;
    mat4 proj;
} ubo;

layout(location = 0) in vec3 position;
layout(location = 1) in vec3 color;
layout(location = 2) in vec3 normal;

layout(location = 0) out vec3 frag_pos;
layout(location = 1) flat out vec3 frag_norm;

void main() {
    frag_norm = (ubo.model*vec4(normal, 1.0)).xyz;
    vec4 world_pos = ubo.model*vec4(position, 1.0);
    frag_pos = world_pos.xyz;
    gl_Position = ubo.proj*ubo.view*world_pos;
}