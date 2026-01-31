#version 450

layout(binding = 1) uniform Uniform_Buffer_Object {
    vec3 camera_position;
} ubo;

layout(location = 0) in vec3 world_pos;

layout(location = 0) out vec4 final_color;

void main() {
    vec3 line_col = vec3(0.4, 0.4, 0.15);
    float line_width = 0.01;
    vec2 grid_scale = vec2(line_width);

    vec2 grid_AA = fwidth(world_pos.xz)*1.5;
    vec2 grid_uv = 1.0 - abs(fract(world_pos.xz)*2.0 - 1.0);
    vec2 grid = smoothstep(grid_scale + grid_AA, grid_scale - grid_AA, grid_uv);

    float alpha = mix(grid.x, 1.0, grid.y);

    final_color = vec4(line_col, alpha);
}
