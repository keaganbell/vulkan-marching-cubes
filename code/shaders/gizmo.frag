#version 450

layout(location = 0) flat in vec3  frag_color;
layout(location = 1) in vec2  uv;
layout(location = 2) flat in float shape;

layout(location = 0) out vec4 final_color;

void main() {
    float radius = 1.0;
    float half_width = 0.5;

    vec2 p = uv*2.0 - 1.0;
    float d_square = max(abs(p.x), abs(p.y)) - radius;
    float d_circle = length(p) - radius;

    vec2 q = p;
    q.x = abs(q.x) - half_width;
    q.y = abs(q.y);
    float d_capsule = length(max(q, 0.0)) - radius;

    float d;
    d = mix(d_square, d_circle, step(0.5, shape));
    d = mix(d, d_capsule, step(1.5, shape));
    d = max(d, -1e-4);

    final_color = vec4(frag_color, step(d, 0.0));
}
