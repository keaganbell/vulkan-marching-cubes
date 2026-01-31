#version 450

layout(binding = 0) uniform Uniform_Buffer_Object {
    mat4 model;
    mat4 view;
    mat4 proj;
} ubo;

layout(location = 0) out vec3 frag_pos;

void main() {
    vec3 pos = vec3((gl_VertexIndex << 1) & 2, 0.0, gl_VertexIndex & 2);
    float world_scale = 300.0;
    vec3 world_pos = (pos - 0.5)*world_scale;
    world_pos.z = -world_pos.z;
    world_pos.y = 0.0;
    frag_pos = world_pos;
    gl_Position = ubo.proj*ubo.view*vec4(world_pos, 1.0);
}