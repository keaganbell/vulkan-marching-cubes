#version 450

layout(binding = 1) uniform Uniform_Buffer_Object {
    vec3 camera_position;
} ubo;

layout(location = 0) in vec3 frag_pos;
layout(location = 1) flat in vec3 frag_norm;

layout(location = 0) out vec4 final_color;

void main() {

    vec3 light_color = vec3(0.23, 0.06, 0.01);
    vec3 light_pos = vec3(120.0, 100.0, -80.0);
    vec3 light_dir = normalize(light_pos);

    vec3 norm = normalize(frag_norm);

    float ambient = 0.13;

    float diffuse_strength = 0.7;
    float diffuse = max(dot(norm, light_dir), 0.0)*diffuse_strength;

    float specular_strength = 0.1;
    float specular_power = 6.0;
    vec3 camera_dir = normalize(ubo.camera_position - frag_pos);
    float specular = pow(max(dot(reflect(-light_dir, norm), camera_dir), 0.0), specular_power)*specular_strength;

    float light_intensity = ambient + diffuse + specular;

    final_color = vec4(light_color*light_intensity, 1.0);
}
