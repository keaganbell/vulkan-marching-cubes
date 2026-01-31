#version 450

layout(binding = 0) uniform sampler2D albedo_sampler;

layout(location = 0) in vec2 texcoord;

layout(location = 0) out vec4 final_color;

void main() {
    final_color = texture(albedo_sampler, texcoord);
}
